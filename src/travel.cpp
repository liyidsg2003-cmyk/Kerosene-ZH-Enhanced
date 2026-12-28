// Vehicle entry uses game handles and the same seat numbering as the spawner.
#include "kerosene.h"
#include "travel_rules.h"
namespace travel {
namespace {
std::vector<Vehicle> owned;
bool autoFlip = false, autoClaim = false;
void claim(Vehicle v, bool spawned) {
    if (!game::exists(v)) return util::notify("No available vehicle found.");
    if (!game::nativeOk(0x12C6863A44A5C057ull)) return util::notify("Vehicle ownership flags unavailable.");
    if(!game::exists(game::me()) || !mport::registerCar(game::me(),v))return util::notify("Vehicle ownership flags unavailable.");
    owned.erase(std::remove_if(owned.begin(),owned.end(),[](Vehicle e){return !game::exists(e);}),owned.end());
    if(std::find(owned.begin(),owned.end(),v)==owned.end())owned.push_back(v);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(v, TRUE);
    if (game::nativeOk(0x200DA36593CD037Eull)) VEHICLE::SET_VEHICLE_IS_STOLEN(v, FALSE);
    if (game::nativeOk(0xAF1B44ADE11A2AB3ull)) VEHICLE::SET_VEHICLE_ALARM(v,FALSE);
    vnokey::unlock(v);
    if (!spawned || !vtrackers::enabled()) vtrackers::watch(v,true);
    if (!spawned) util::notify("Ownership requested for this vehicle. Save a preset to keep a copy.");
}
double rolledSince = -1;
Vehicle rolled;
enum class Target { Car, Train, Camper };
bool train(uint64_t key) {
    if (game::nativeOk(0x3E120E8B03F73707ull) && (vh::invoke<uint64_t>(0x3E120E8B03F73707ull, key) & 255)) return true;
    static const auto metro = util::modelKey("metrotrain2"), freight = util::modelKey("freight");
    return key == metro || key == freight;
}
bool suitable(Vehicle v, Target kind) {
    if (!game::exists(v) || !ENTITY::IS_ENTITY_A_VEHICLE(v) || ENTITY::IS_ENTITY_DEAD(v)) return false;
    const auto key = game::modelOf(v);
    if (kind == Target::Train) return train(key);
    if (kind == Target::Camper) {
        static const auto rv = util::modelKey("journey"), camper = util::modelKey("camper");
        return key == rv || key == camper;
    }
    return !train(key) && (!game::nativeOk(0xF09D8C864792D64Eull) || VEHICLE::IS_VEHICLE_DRIVEABLE(v, FALSE, FALSE));
}
bool protectedDriver(Ped p) {
    return game::exists(p) && (p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p));
}
Vehicle closest(Target kind) {
    const auto p = game::me();
    if (!game::exists(p)) return {};
    const auto pos = game::coords(p);
    Vehicle best{};
    float radius = kind == Target::Train ? 800.f : kind == Target::Camper ? 25.f : 220.f;
    for (const auto& v : game::nearbyVehicles(radius, 96)) {
        if (!suitable(v, kind) || v == game::vehicle()) continue;
        if (kind != Target::Camper && protectedDriver(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1))) continue;
        if (travel_rules::nearer(game::dist(pos,game::coords(v)),radius)) best = v;
    }
    return best;
}
bool ready() {
    if (teleport::busy()) {util::notify("Still teleporting");return false;}
    if (noclip::active() || freecam::active()) {util::notify("Leave freecam and noclip before entering a vehicle.");return false;}
    return true;
}
void camper() {
    if (!ready()) return;
    if (game::exists(game::vehicle())) return util::notify("Leave your vehicle before walking into the cabin.");
    const auto v = closest(Target::Camper);
    if (!game::exists(v)) return util::notify("No nearby camper found.");
    if (ENTITY::GET_ENTITY_SPEED(v) > .5f) return util::notify("Wait until the camper stops.");
    const int id = INTERIOR::GET_INTERIOR_FROM_ENTITY(v);
    if (id && !INTERIOR::IS_INTERIOR_READY(id)) return util::notify("The cabin is still loading.");
    if (spooner::active()) spooner::off();
    bookmarks::rememberSpot();
    game::teleport(game::me(),game::offset(v,0.f,-1.4f,.65f));
    util::notify("Cabin position requested. Undo Last Teleport returns you outside.");
}
}
bool claimed(Vehicle v){return std::find(owned.begin(),owned.end(),v)!=owned.end();}
void enter(Vehicle v) {
    if (!game::exists(v) || !ENTITY::IS_ENTITY_A_VEHICLE(v) || ENTITY::IS_ENTITY_DEAD(v))
        return util::notify("No available vehicle found.");
    if (!ready()) return;
    const auto p = game::me();
    if (!game::exists(p)) return;
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1)==p) return util::notify("Already driving this vehicle.");
    if (protectedDriver(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1))) return util::notify("Have protected occupants leave the vehicle first.");
    const auto key = game::modelOf(v);
    if (spooner::active()) spooner::off();
    jobs::post(i18n::tr("Enter Driver Seat").c_str(), [v,p,key] {
        for (int frame=0;frame<35;++frame) {
            if (!game::exists(p) || p!=game::me() || !game::exists(v) || game::modelOf(v)!=key ||
                teleport::busy() || spooner::active()) break;
            const Ped driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1);
            if (driver == p && game::vehicle() == v) return util::notify("You are in the driver seat.");
            if (driver != p && protectedDriver(driver)) break;
            if (frame==0) vnokey::unlock(v);
            if (game::exists(driver) && driver!=p) {
                if (!frame) TASK::CLEAR_PED_TASKS_IMMEDIATELY(driver,FALSE,FALSE);
            } else if (frame<30 && frame%3==0 && driver!=p) PED::SET_PED_INTO_VEHICLE(p,v,-1);
            WAIT(0);
        }
        util::notify("Could not confirm entry into the driver seat.");
    });
}
void ownership(ui::Menu& m) {
    m.action("Claim Current Vehicle", "Mark as owned, remove the theft flag, silence the alarm and request tracker removal. No garage save.", []{claim(game::vehicle(),false);})
     .toggle("Claim Vehicles on Spawn", &autoClaim, "Mark vehicles created by the Vehicle Spawner as owned. No garage save.").noSave();
}
void rows(ui::Menu& m) {
    m.action("Into Nearest Car", "Enter the closest available vehicle within 220 m. An NPC driver may be displaced.", []{enter(closest(Target::Car));})
     .action("Return to Last Spawned Vehicle", "Enter the original vehicle without creating a copy.", []{enter(vehicles::lastSpawned());})
     .action("Board Nearest Train", "Search loaded rail vehicles within 800 m for a driver seat.", []{enter(closest(Target::Train));})
     .action("Enter Camper Cabin", "On foot, move into the back of a stopped camper within 25 m.", camper);
}
void spawned(Vehicle v) { if (autoClaim) claim(v,true); }
void options(ui::Menu& m) {
    m.toggle("Automatic Upright Recovery", &autoFlip, "Right a stationary overturned road vehicle after it settles.");
}
void tick(double now, bool road) {
    if (!autoFlip || !road) {rolledSince=-1;return;}
    const auto v=game::vehicle();
    if (!game::exists(v) || !game::driverSeat() || ENTITY::IS_ENTITY_IN_AIR(v) ||
        !ENTITY::IS_ENTITY_UPSIDEDOWN(v) || ENTITY::GET_ENTITY_SPEED(v)>2.f || game::modelIsBoat(game::modelOf(v)) || train(game::modelOf(v))) {
        rolledSince=-1;return;
    }
    if (v!=rolled || rolledSince<0) {rolled=v;rolledSince=now;return;}
    if (now-rolledSince<1.) return;
    const auto r=ENTITY::GET_ENTITY_ROTATION(v,2);
    ENTITY::SET_ENTITY_ROTATION(v,game::vec(0,0,r.z),2,TRUE);
    rolledSince=-1;
}
void reset(){owned.clear();autoClaim=false;autoFlip=false;rolledSince=-1;rolled={};}
}
