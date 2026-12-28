namespace shuffleWorld {
bool cars=false,police=false,people=false,clothes=false,sky=false,busy=false;
int seconds=30;
unsigned generation=0;
double next=0;
uint32_t randomIndex(uint32_t n){
    static uint32_t seed=0x134aa9;
    seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
    return seed%n;
}
bool ambient(Entity e,bool car){
    if(!game::exists(e) || game::spawnedByKerosene(e) || vehicles::protectedTarget(e) ||
       ENTITY::IS_ENTITY_DEAD(e) || !game::exists(game::me()))return false;
    if(!game::streetEntity(e) || spooner::tracks(e) || spooner::active() || (car && travel::claimed(e)) || game::dist(game::coords(e),game::coords(game::me()))<12)return false;
    if(!car)return game::isPed(e) && PED::IS_PED_HUMAN(e) && !PED::IS_PED_IN_ANY_VEHICLE(e,FALSE,FALSE,FALSE);
    if(!ENTITY::IS_ENTITY_A_VEHICLE(e) || e==PLAYER::GET_PLAYERS_LAST_VEHICLE() || ENTITY::GET_ENTITY_SPEED(e)>.3f)return false;
    int n=VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(e);
    if(n<1 || n>8)return false;
    for(int i=-1;i<n;i++)if(game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(e,i)))return false;
    return true;
}
struct Model {const char* name;uint32_t preset;};
constexpr Model fleet[]={{"buffalo6",0x845C4327},{"buffalo",0x1FD2CC6C},{"granger",0xF6263CCA},{"stanierg2",0x8BDE041C}};
constexpr Model street[]={{"futo",0},{"sultan",0},{"gauntlet4",0},{"baller2",0},{"banshee",0},{"comet7",0}};
bool cruiser(Vehicle v){
    if(VEHICLE::IS_VEHICLE_SIREN_ON(v))return true;
    auto possible=vpresets::possible(v);
    for(const auto& m:fleet)if(game::modelOf(v)==util::modelKey(m.name) &&
        std::find(possible.begin(),possible.end(),m.preset)!=possible.end())return true;
    return false;
}
bool replace(Entity target,bool car,uint64_t key,uint32_t preset,unsigned epoch,const bool* enabled){
    if((enabled && !*enabled) || !key || !ambient(target,car) || game::modelOf(target)==key ||
       !(car?game::modelIsVehicle(key):game::modelIsPed(key)) || !game::loadModel(key,3500))return false;
    if(epoch!=generation || !ambient(target,car)){game::releaseModel(key);return false;}
    auto pos=game::coords(target);
    float angle=game::heading(target);
    auto temp=pos;temp.z+=20;
    Entity fresh{};
    bool ok=car?game::createVehicle(key,temp,angle,&fresh):game::createPed(key,temp,angle,&fresh);
    game::releaseModel(key);
    if(!ok || !game::exists(fresh))return false;
    ENTITY::FREEZE_ENTITY_POSITION(fresh,TRUE);
    if(preset)ok=vpresets::applyKeepingBody(fresh,preset);
    if(!ok || (enabled && !*enabled) || epoch!=generation || !game::exists(fresh) || !ambient(target,car) ||
       game::dist(pos,game::coords(target))>2 || vehicles::protectedTarget(fresh) || !game::deleteEntity(target)){
        if(game::exists(fresh)){
            ENTITY::FREEZE_ENTITY_POSITION(fresh,FALSE);
            if(!vehicles::protectedTarget(fresh))game::deleteEntity(fresh);
        }
        return false;
    }
    game::teleport(fresh,pos);
    ENTITY::FREEZE_ENTITY_POSITION(fresh,FALSE);
    if(!car)TASK::TASK_WANDER_STANDARD(fresh,10.f,0);
    Entity ref=fresh;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
    return true;
}
void run(bool traffic,bool cops,bool peds,bool variants,bool color,bool manual){
    if(busy)return;
    if(manual && color)picture::preset(randomIndex(151)*.01f,randomIndex(151)*.01f,randomIndex(151)*.01f);
    if(!(traffic||cops||peds||variants))return;
    const unsigned epoch=generation;
    busy=jobs::post(i18n::tr("World Shuffle").c_str(),[=]{
        struct Done{~Done(){busy=false;}}done;
        int changed=0;
        if(traffic||cops)for(auto v:game::nearbyVehicles(100,48)){
            if(epoch!=generation)return;
            if(!ambient(v,true) || !vehicles::drivetrainSupported(game::modelOf(v)))continue;
            bool cop=cruiser(v);
            if(!(cop?cops:traffic))continue;
            auto m=cop?fleet[randomIndex(4)]:street[randomIndex(6)];
            if(replace(v,true,util::modelKey(m.name),m.preset,epoch,manual?nullptr:(cop?&police:&cars))){changed++;break;}
        }
        if(peds||variants)for(auto p:game::nearbyPeds(75,32)){
            if(epoch!=generation)return;
            if(!ambient(p,false))continue;
            uint64_t key=0;
            bool variant=variants && (!peds || randomIndex(2));
            if(variant){
                std::string name;
                if(!peds::outfitVariant(game::modelOf(p),randomIndex(2)?1:-1,&key,&name))continue;
            }else{
                constexpr const char* models[]={"a_m_m_aa_touristhigh_mixed_mixed_high_00","a_f_o_aa_tourist_mixed_mixed_high_00","a_m_o_ca_touristsnowbird_mixed_mixed_mid_00"};
                key=util::modelKey(models[randomIndex(3)]);
            }
            if(replace(p,false,key,0,epoch,manual?nullptr:(variant?&clothes:&people))){changed++;break;}
        }
        if(manual && epoch==generation)util::notify("Ambient replacements: %d",changed);
    });
}
void tick(double now){
    if(!(cars||police||people||clothes||sky)){next=0;return;}
    if(now<next || busy)return;
    next=now+seconds;
    run(cars,police,people,clothes,sky,false);
}
void clear(){
    generation++;cars=police=people=clothes=sky=false;next=0;
}
int menu(){
    int id=ui::create("World Shuffle","world_shuffle");
    ui::get(id)
        .integer("Shuffle Interval",&seconds,10,300,5,"%d s","Change one eligible ambient vehicle and pedestrian per cycle.")
        .toggle("Shuffle Street Cars",&cars,"Only stationary empty road vehicles away from you.").noSave()
        .toggle("Shuffle Police Cars",&police,"Only stationary empty road vehicles away from you.").noSave()
        .toggle("Shuffle Pedestrians",&people,"Replace ambient pedestrians on foot.").noSave()
        .toggle("Shuffle Outfits",&clothes,"Use a variant of the same pedestrian model.").noSave()
        .toggle("Shuffle Sky",&sky,"Tint daylight, night sky and moon.").noSave()
        .action("Replace Street Car Now","Only stationary empty road vehicles away from you.",[]{run(true,false,false,false,false,true);})
        .action("Replace Police Car Now","Only stationary empty road vehicles away from you.",[]{run(false,true,false,false,false,true);})
        .action("Stop World Shuffle","Stop future changes. Existing replacements remain.",clear);
    return id;
}
}
