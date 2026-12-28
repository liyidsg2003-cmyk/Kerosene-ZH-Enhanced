// Ped flags from Menyoo DX12 v4.3.2, held only while enabled, with per-ped restoration.
namespace field {
Ped walker{};
uint32_t originalGait=0,copiedGait=0;
double gaitAt=0;
bool restoreGait(){
    if(game::exists(walker) && originalGait){
        uint32_t live=0;
        if(!mport::gait(walker,&live,0))return false;
        if(live==copiedGait && !mport::gait(walker,nullptr,originalGait))return false;
    }
    walker={};originalGait=copiedGait=0;
    return true;
}
void copyGait(){
    Ped me=game::me();
    if(!game::exists(me) || !PED::IS_PED_HUMAN(me) || game::vehicle().valid() || !restoreGait())return util::notify("Walk style unavailable.");
    uint32_t hash=0;
    float best=35.f;
    for(Ped p:game::nearbyPeds(best,32)){
        if(!game::exists(p) || p==me || ENTITY::IS_ENTITY_DEAD(p) || !PED::IS_PED_HUMAN(p) ||
            PED::IS_PED_IN_ANY_VEHICLE(p,FALSE,FALSE,FALSE))continue;
        float d=game::dist(game::coords(p),game::coords(me));
        uint32_t h=0;
        if(d<best && mport::gait(p,&h,0)){best=d;hash=h;}
    }
    if(!hash || !mport::gait(me,&originalGait,0))return util::notify("Walk style unavailable.");
    walker=me;copiedGait=hash;
    if(!mport::gait(me,nullptr,hash)){restoreGait();return util::notify("Walk style unavailable.");}
    util::notify("Copied nearby walk style.");
}
bool shield=false,scuba=false,hook=false;
struct Flag {Ped p;int key;bool old,set;bool active;};
std::vector<Flag> flags;
double next=0;
void hold(Ped p,int key,bool value){
    for(auto& f:flags) if(f.p==p && f.key==key) {
        f.active=true;
        if((PED::GET_PED_CONFIG_FLAG(p,key)!=FALSE)!=value)PED::SET_PED_CONFIG_FLAG(p,key,value);
        return;
    }
    const bool old=PED::GET_PED_CONFIG_FLAG(p,key)!=FALSE;
    flags.push_back({p,key,old,value,true});
    if(old!=value) PED::SET_PED_CONFIG_FLAG(p,key,value);
}
void restore(){
    flags.erase(std::remove_if(flags.begin(),flags.end(),[](const Flag& f){
        if(f.active) return false;
        if(game::exists(f.p) && (PED::GET_PED_CONFIG_FLAG(f.p,f.key)!=FALSE)==f.set && f.old!=f.set)
            PED::SET_PED_CONFIG_FLAG(f.p,f.key,f.old);
        return true;
    }),flags.end());
}
void reset(){
    restoreGait();
    scuba=shield=hook=false;next=0;
    for(auto& f:flags)f.active=false;
    restore();
}
void tick(Ped p,double now) {
    if(copiedGait && now>=gaitAt){
        gaitAt=now+.3;
        if(p!=walker || !game::exists(p) || ENTITY::IS_ENTITY_DEAD(p))restoreGait();
        else if(!game::vehicle().valid() && !mport::gait(p,nullptr,copiedGait))restoreGait();
    }
    if(!hook && !shield && !scuba && flags.empty()) return;
    const bool alive=game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p);
    if(now>=next || !alive || (!shield&&!scuba)){
        next=now+.3;
        for(auto& f:flags) f.active=false;
        if(alive && shield){
            hold(p,220,false);hold(p,7,true);hold(p,97,true);hold(p,193,true);
            for(auto other:game::nearbyPeds(45.f,24))
                if(game::exists(other) && other!=p && !PED::IS_PED_A_PLAYER(other) && !wardrobe::isStoryCharacter(other)) hold(other,113,true);
        }
        if(alive && scuba){hold(p,206,true);hold(p,211,false);hold(p,213,false);}
        restore();
    }
    if(!alive || input::keyboardCaptured() || ui::pickingRow() || ui::isOpen() || ui::textInputActive() || ui::capturingKey() || noclip::active() ||
       freecam::active() || spooner::active() || teleport::busy()) return;
    const bool swim=scuba && ui::keyDown('W') && PED::IS_PED_SWIMMING_UNDER_WATER(p);
    const bool pull=hook && ui::keyDown('8') && !ui::hotkeyUsesKey('8') && !ui::reservedKey('8',nullptr) &&
        !keybinds::keyUsed('8',-1,nullptr) && !input::keyUsed('8',-1,nullptr) && ui::keyMods('8')==0;
    if(!swim && !pull) return;
    const Vector3 dir=game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    const float speed=swim?11.f:24.f;
    ENTITY::SET_ENTITY_VELOCITY(swim?p:game::mover(),game::vec(dir.x*speed,dir.y*speed,swim?9.f*dir.z:dir.z*speed+4.f));
}
void rows(ui::Menu& m) {
    static const bool registered=util::onPluginUnload(&reset);
    (void)registered;
    m.action("Copy Nearest Walk Style","Copy the gait of a pedestrian on foot within 35 m.",copyGait)
     .action("Restore Walk Style","Return to your original gait.",[]{if(!restoreGait())util::notify("Walk style unavailable.");})
     .toggle("CCTV Stealth Shield",&shield,"Reduce recognition and suppress witnesses within 45 m. Restores their previous flags on exit.",[]{next=0;}).noSave()
     .toggle("Deep Dive",&scuba,"Prevent drowning. Swim forward underwater with W for camera-directed propulsion.",[]{next=0;}).noSave()
     .toggle("Grapple Pull",&hook,"Hold 8 to pull yourself or your vehicle along the camera direction. Releases control in menus.",[]{
        if(hook && (keybinds::keyUsed('8',-1,nullptr) || input::keyUsed('8',-1,nullptr) || ui::hotkeyUsesKey('8') || ui::reservedKey('8',nullptr))){hook=false;util::notify("Key 8 is already assigned.");}
     }).noSave();
}
}
