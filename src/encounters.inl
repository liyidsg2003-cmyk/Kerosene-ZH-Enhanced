// NPC Inspector extensions, with lifetime tied to Reset / Turn Everything Off.
namespace encounters {
Ped shoulder, captive, escortDriver;
Vehicle escortCar;
std::vector<Ped> squad;
int wave=0, radius=12;
unsigned generation=0;
bool spawning=false, survival=false;
double pulse=0;
bool live(Ped p){return game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p);}
bool civilian(Ped p){
    return live(p) && p!=game::me() && p!=game::basePed() && !PED::IS_PED_A_PLAYER(p) &&
        PED::IS_PED_HUMAN(p) && !wardrobe::isStoryCharacter(p) && !bodyguards::isBodyguard(p) &&
        p!=escortDriver && std::find(squad.begin(),squad.end(),p)==squad.end();
}
Ped nearest(){
    Ped pick{};
    float best=10.f;
    for(auto p:game::nearbyPeds(best,32)) {
        if(!civilian(p)||PED::IS_PED_IN_ANY_VEHICLE(p,FALSE,FALSE,FALSE)) continue;
        const float d=game::dist(game::coords(p),game::coords(game::me()));
        if(d<best) {pick=p;best=d;}
    }
    if(!pick.valid()) util::notify("No nearby pedestrian on foot.");
    return pick;
}
void release() {
    if(civilian(captive)){
        PED::SET_ENABLE_HANDCUFFS(captive,FALSE,FALSE);
        TASK::CLEAR_PED_TASKS(captive,FALSE,FALSE);
    }
    captive={};
}
void restrain() {
    const auto p=nearest();
    if(!p.valid()) return;
    if(!game::nativeOk(0x2A9ABD0520E5074Aull)) return util::notify("Restraint unavailable.");
    release();
    captive=p;
    PED::SET_ENABLE_HANDCUFFS(p,TRUE,FALSE);
    TASK::TASK_HANDS_UP(p,-1,game::me(),-1,0);
}
void drop() {
    if(game::exists(shoulder) && shoulder!=game::me() && ENTITY::IS_ENTITY_ATTACHED(shoulder))
        ENTITY::DETACH_ENTITY(shoulder,TRUE,TRUE);
    shoulder={};
}
void carry() {
    if(game::exists(shoulder)) return drop();
    if(game::exists(game::vehicle())) return util::notify("You're in it: get out first");
    const auto p=nearest();
    if(!p.valid() || ENTITY::IS_ENTITY_ATTACHED(p)) return;
    ENTITY::ATTACH_ENTITY_TO_ENTITY(p,game::me(),0,game::vec(.16f,-.18f,.6f),game::vec(0,game::rotIsDegrees()?90.f:1.570796f,0),FALSE,FALSE,FALSE,TRUE,2);
    if(ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(p,game::me())) shoulder=p;
    else util::notify("Could not pick up this ped.");
}
void batch(bool remove){
    const auto player=game::me();
    if(!live(player)) return;
    const uint32_t gun=weapons::inHand(player);
    if(!remove && (!gun || gun==util::joaat("WEAPON_UNARMED"))) return util::notify("Hold a weapon first.");
    const int range=radius;
    const auto epoch=generation;
    jobs::post(i18n::tr("Nearby Weapons").c_str(),[=]{
        int count=0;
        for(auto p:game::nearbyPeds(float(range),32)){
            if(epoch!=generation || player!=game::me()) return;
            if(!civilian(p) || p==shoulder) continue;
            if(remove){
                const auto carried=weapons::carriedList(p);
                for(auto w:carried) {
                    if(epoch!=generation || !civilian(p)) break;
                    weapons::takeAway(p,w);
                }
                if(!carried.empty() && game::exists(p) && weapons::carriedList(p).empty()) ++count;
            } else if(weapons::giveTo(p,gun)) ++count;
        }
        util::notify("Weapon changes confirmed for %d nearby peds.",count);
    });
}
void cleanGroup(){
    for(auto p:squad) if(game::exists(p)&&!vehicles::protectedTarget(p)) game::deleteEntity(p);
    squad.clear();
}
void stop(){
    ++generation;spawning=survival=false;wave=0;cleanGroup();
}
void clearEscort(){
    if(game::exists(escortDriver) && !vehicles::protectedTarget(escortDriver))
        game::deleteEntity(escortDriver);
    escortDriver={};
    if(game::exists(escortCar) && !vehicles::protectedTarget(escortCar)) game::deleteEntity(escortCar);
    escortCar={};
}
void reset(){stop();release();drop();clearEscort();}
bool make(uint64_t model, Vector3 pos, Ped& p) {
    if(!game::createPed(model,pos,0,&p)||!game::exists(p)) return false;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p,TRUE,TRUE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p,TRUE);
    game::giveWeaponSet(p,g_weaponSet);
    return true;
}
void start(bool arena) {
    if(spawning || !live(game::me())) return;
    const int targetWave=arena ? wave+1 : 0;
    const unsigned epoch=generation;
    const Ped me=game::me();
    spawning=jobs::post(i18n::tr("Combat Encounter").c_str(),[=]{
        const int count=arena?std::min(12,targetWave+2):6;
        const auto left=util::modelKey("g_m_m_penthouse_security_00");
        const auto right=util::modelKey("s_m_m_dirtycops_00");
        std::vector<Ped> made;
        for(int i=0;i<count && generation==epoch && live(me) && game::me()==me;++i){
            const auto model=i<count/2?left:right;
            const float x=arena?18.f*std::sin(6.283185f*i/count):float(i<3?-8:8);
            const float y=arena?18.f*std::cos(6.283185f*i/count):float(10+3*(i%3));
            Ped p{};
            const bool loaded=game::loadModel(model,4000);
            const bool ok=loaded && epoch==generation && live(me) && make(model,game::offset(me,x,y,0),p);
            game::releaseModel(model);
            if(!ok)break;
            made.push_back(p);
        }
        if(epoch!=generation || int(made.size())!=count || me!=game::me() || !live(me)) {
            for(auto p:made) if(game::exists(p) && !vehicles::protectedTarget(p)) game::deleteEntity(p);
            if(epoch==generation){stop();util::notify("Could not start the encounter.");}
            return;
        }
        cleanGroup();squad=std::move(made);spawning=false;survival=arena;wave=targetWave;
        if(arena) util::notify("Survival wave %d",wave);
        pulse=0;
    });
}
bool escortPending=false;
void escort() {
    if(escortPending || !live(game::me())) return;
    clearEscort();
    const unsigned epoch=generation;
    const Ped me=game::me();
    escortPending=jobs::post(i18n::tr("Escort Vehicle").c_str(),[=] {
        struct End {~End(){escortPending=false;}} end;
        const auto car=util::modelKey("granger"), guard=util::modelKey("g_m_m_penthouse_security_00");
        Vehicle v{};Ped p{};
        bool ok=game::loadModel(car,5000) && game::loadModel(guard,5000) && epoch==generation && me==game::me() && live(me);
        if(ok)ok=game::createVehicle(car,game::offset(me,0,-10,1),game::heading(me),&v) && game::exists(v);
        if(ok)ok=epoch==generation && me==game::me() && live(me) && make(guard,game::offset(v,-2,0,0),p);
        game::releaseModel(guard);game::releaseModel(car);
        if(ok && epoch==generation && me==game::me() && live(me) && live(p) && game::exists(v) && !vehicles::protectedTarget(v)){
            vnokey::unlock(v);
            PED::SET_PED_INTO_VEHICLE(p,v,-1);
            for(int i=0;i<20 && epoch==generation && me==game::me() && live(p)&&game::exists(v)&&VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1)!=p;++i)WAIT(0);
        }
        if(!ok || generation!=epoch || me!=game::me() || !live(me) || !live(p) || !game::exists(v) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1)!=p){
            if(game::exists(p) && !vehicles::protectedTarget(p))game::deleteEntity(p);
            if(game::exists(v) && !vehicles::protectedTarget(v))game::deleteEntity(v);
            return util::notify("Could not prepare the escort.");
        }
        escortDriver=p;escortCar=v;pulse=0;
    });
}
void tick(double now) {
    if(shoulder.valid() && (!live(shoulder) || game::exists(game::vehicle()) ||
        !ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(shoulder,game::me()))) drop();
    if(now<pulse)return;
    pulse=now+2.;
    const Ped me=game::me();
    if(!live(me)){if(!squad.empty()||escortCar.valid()||captive.valid()) reset();return;}
    if(escortDriver.valid() && (!game::exists(escortCar) || !live(escortDriver))) clearEscort();
    if(live(escortDriver)&&game::exists(escortCar)&&game::vehicle()!=escortCar &&
       VEHICLE::GET_PED_IN_VEHICLE_SEAT(escortCar,-1)==escortDriver)
        TASK::TASK_VEHICLE_FOLLOW(escortDriver,escortCar,game::mover(),25.f,786603,8,TRUE);
    if(spawning || squad.empty())return;
    bool group[2]={};
    for(size_t i=0;i<squad.size();++i) {
        auto p=squad[i];
        if(!live(p)||p==me||PED::IS_PED_A_PLAYER(p))continue;
        group[i<3?0:1]=true;
        Ped target=survival?me:Ped{};
        if(!survival) for(size_t j=0;j<squad.size();++j) {
            if((j<3)!=(i<3) && live(squad[j]) && squad[j]!=me){target=squad[j];break;}
        }
        if(target.valid() && !PED::IS_PED_IN_COMBAT(p,target))TASK::TASK_COMBAT_PED(p,target,0,0,0,0);
    }
    if(survival && !group[0]&&!group[1]) start(true);
}
int menu(){
    int id=ui::create("Nearby Actions & Encounters","npc_encounters");
    ui::get(id).remember=false;
    ui::get(id)
        .action("Restrain Nearest Ped","Restrain the nearest pedestrian within 10 m.",restrain)
        .action("Release Restrained Ped","Release the last person you restrained.",release)
        .action("Carry or Drop Ped","Carry the nearest pedestrian on your shoulder. Use again to put them down.",carry)
        .integer("Weapon Radius",&radius,2,50,1,"%d m","Only nearby human NPCs are affected.")
        .action("Share Held Weapon","Give nearby pedestrians a copy of your held weapon.",[]{batch(false);})
        .action("Disarm Nearby Peds","Remove carried weapons from nearby pedestrians.",[]{batch(true);})
        .action("Escort Vehicle","Spawn an armed driver in a vehicle behind you. Use on an open road.",escort)
        .action("Dismiss Escort Vehicle","Remove the escort and driver. A car you occupy stays.",clearEscort)
        .action("Start 3 vs 3","Create two armed groups facing each other in front of you.",[]{stop();start(false);})
        .action("Start Wave Survival","Spawns hostile waves around you, up to 12 opponents at a time.",[]{stop();start(true);})
        .action("Next Survival Wave","Remove the current wave and start the next one.",[]{if(survival&&!spawning)start(true);})
        .action("End Combat Encounter","Clear only the combatants created here.",stop)
        .val([]{return std::to_string(wave);});
    return id;
}
} // namespace encounters
