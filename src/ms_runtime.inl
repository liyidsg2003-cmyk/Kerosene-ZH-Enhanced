namespace macros {
struct File{std::wstring path;std::string label;};
std::vector<File> files;
std::vector<ms::Step> steps;
size_t pc=0;
double due=0;
unsigned generation=0;
bool worker=false;
Ped owner{};
int index=1;
void scan(){
    files.clear();index=1;
#if defined(_WIN32)
    for(int i=0;i<2;++i){
        auto dir=i?util::moduleDir()+L"menyooStuff\\scripts\\":util::dataDir()+L"scripts\\";
        WIN32_FIND_DATAW fd{};
        HANDLE h=FindFirstFileW((dir+L"*.ms").c_str(),&fd);
        if(h==INVALID_HANDLE_VALUE)continue;
        do {
            if(fd.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT) ||
               fd.nFileSizeHigh || fd.nFileSizeLow>131072)continue;
            files.push_back({dir+fd.cFileName,(i?"M / ":"K / ")+util::toUtf8(fd.cFileName)});
        }while(files.size()<256 && FindNextFileW(h,&fd));
        FindClose(h);
        if(files.size()>=256)break;
    }
    std::sort(files.begin(),files.end(),[](const File& a,const File& b){return a.label<b.label;});
#endif
}
void stop(){
    ++generation;
    owner={};steps.clear();due=0;pc=0;worker=false;
}
void start(){
    if(worker || !steps.empty())return util::notify("Stop the active macro first.");
    if(index<1 || size_t(index)>files.size())return util::notify("Choose an existing macro.");
#if defined(_WIN32)
    owner=game::me();
    if(!game::exists(owner))return;
    const auto& f=files[index-1];
    auto h=CreateFileW(f.path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h==INVALID_HANDLE_VALUE)return util::notify("Macro file unavailable.");
    BY_HANDLE_FILE_INFORMATION info{};
    bool ok=GetFileInformationByHandle(h,&info) && !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
        !info.nFileSizeHigh && info.nFileSizeLow<=131072;
    std::string text(ok?info.nFileSizeLow:0,0);DWORD count=0;
    ok=ok && ReadFile(h,text.data(),DWORD(text.size()),&count,nullptr) && count==text.size();
    CloseHandle(h);
    if(!ok)return util::notify("Macro file unavailable.");
    int line=0;
    if(!ms::compile(text,steps,line))return util::notify("Invalid macro near line %d",line);
    util::notify("Running macro: %s",f.label.c_str());
#endif
}
bool work(const ms::Step& q,Ped p,unsigned epoch){
    if(epoch!=generation || !game::exists(p) || p!=game::me())return false;
    if(q.name=="give_item"){
        uint32_t items[99];std::fill_n(items,int(q.arg),uint32_t(q.key));
        int kept=0,refused=0;
        return wallet::addItems(p,items,int(q.arg),&kept,&refused)==0 && kept==q.arg;
    }
    if(q.name=="equip_item"){
        wardrobe::Contents c;std::string why;
        metaped::PieceKey piece{};
        if(metaped::pieceKey(p,uint32_t(q.key),&piece,&why,uint32_t(q.arg))){
            const auto model=game::modelOf(p);
            for(int frame=0;frame<180;++frame){
                if(epoch!=generation || !game::exists(p) || game::me()!=p || game::modelOf(p)!=model)return false;
                const int resident=metaped::pieceLoaded(piece);
                if(resident<0)return false;
                if(resident){
                    if(!metaped::wearPiece(p,piece))return false;
                    for(int i=0;i<30;i++){
                        WAIT(0);
                        if(epoch!=generation || !game::exists(p) || game::me()!=p || game::modelOf(p)!=model)return false;
                        std::vector<metaped::Worn> worn;
                        if(metaped::worn(p,&worn))for(const auto& item:worn)
                            if(item.item==q.key && (!q.arg || (item.keyAt>=0 && item.key.lo==piece.lo && item.key.hi==piece.hi)))return true;
                    }
                    return false;
                }
                if(frame%10==0)metaped::requestPiece(piece);
                WAIT(0);
            }
            return false;
        }
        if(q.arg || !wardrobe::load(p,&c,&why))return false;
        for(const auto& it:c.items)if(it.item==q.key){
            if(it.worn)return true;
            if(epoch!=generation || game::me()!=p)return false;
            wardrobe::equip(c.inv,it.guid,true);
            for(int i=0;i<10;++i){
                WAIT(0);
                if(epoch!=generation || game::me()!=p)return false;
                wardrobe::Contents after;
                if(wardrobe::load(p,&after,&why))for(const auto& now:after.items)
                    if(now.item==q.key && now.worn)return true;
            }
            return false;
        }
        return false;
    }
    bool car=q.name=="spawn_vehicle";
    if(!(car?game::modelIsVehicle(q.key):game::modelIsPed(q.key)) || !game::loadModel(q.key,4000))return false;
    Entity e{};
    bool ok=epoch==generation && game::exists(p) && p==game::me();
    if(ok){
        auto pos=game::offset(p,0,car?6.f:3.f,.4f);
        ok=car?game::createVehicle(q.key,pos,game::heading(p),&e):game::createPed(q.key,pos,game::heading(p),&e);
    }
    game::releaseModel(q.key);
    if(!ok || !game::exists(e))return false;
    if(epoch!=generation || p!=game::me() || !game::exists(p)){
        if(!vehicles::protectedTarget(e))game::deleteEntity(e);
        return false;
    }
    if(car){
        vnokey::unlock(e);travel::spawned(e);
        if(q.arg){
            for(int i=0;i<35;++i){
                if(epoch!=generation || p!=game::me() || !game::exists(p) || !game::exists(e) ||
                   teleport::busy() || spooner::active() || freecam::active() || noclip::active())return false;
                auto driver=VEHICLE::GET_PED_IN_VEHICLE_SEAT(e,-1);
                if(driver==p && game::vehicle()==e)return true;
                if(driver!=p && game::exists(driver))return false;
                if(driver!=p && i%3==0)PED::SET_PED_INTO_VEHICLE(p,e,-1);
                WAIT(0);
            }
            return false;
        }
    }else if(q.arg==2)TASK::TASK_COMBAT_PED(e,p,0,0,0,0);
    else if(q.arg==1){
        auto group=PED::GET_PED_GROUP_INDEX(p);
        if(group.valid())PED::SET_PED_AS_GROUP_MEMBER(e,group);
        else TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(e,p,game::vec(1,-2,0),3,-1,2,TRUE,FALSE,FALSE,FALSE,FALSE);
    }else TASK::TASK_WANDER_STANDARD(e,10,0);
    return true;
}
void failed(){
    util::notify("Macro stopped at step %d",int(pc));
    stop();
}
void tick(double now){
    if(steps.empty())return;
    if(owner!=game::me() || !game::exists(owner) || ENTITY::IS_ENTITY_DEAD(owner)){failed();return;}
    if(worker || now<due)return;
    if(pc>=steps.size()){stop();return;}
    auto p=game::me();if(!game::exists(p)){stop();return;}
    auto q=steps[pc++];const auto& op=q.name;
    if(op=="notify")util::notify("%s",q.message.c_str());
    else if(op=="wait" || op=="sleep")due=now+q.key*.001;
    else if(op=="tp" || op=="teleport"){
        auto mover=game::mover();
        if(!game::exists(mover) || teleport::busy() || spooner::active() || freecam::active() || noclip::active())return failed();
        bookmarks::rememberSpot();
        game::teleport(mover,game::vec(q.x,q.y,q.z));
    }
    else if(op=="set_time"){
        g_hour=int(q.x);g_minute=int(q.y);CLOCK::SET_CLOCK_TIME(g_hour,g_minute,int(q.z),FALSE);
    }else if(op=="time_scale" || op=="set_time_scale")g_speed=q.x;
    else if(op=="god_mode" || op=="never_wanted"){
        auto before=player::state();
        auto& s=player::state();
        (op=="god_mode"?s.god:s.neverWanted)=q.arg!=0;
        player::applyOffs(before);
    }else if(op=="set_weather")weather::macroWeather(q.key==UINT64_MAX?-1:int(q.key),q.arg!=0);
    else if(op=="rainbomizer_traffic")shuffleWorld::cars=q.arg!=0;
    else if(op=="rainbomizer_peds")shuffleWorld::people=q.arg!=0;
    else {
        unsigned epoch=generation;
        worker=jobs::post(i18n::tr("Run Macro").c_str(),[=]{
            bool ok=work(q,p,epoch);
            if(!ms::finishWorker(epoch,generation,worker))return;
            if(!ok)failed();
        });
        if(!worker)failed();
    }
}
int menu(){
    scan();
    int id=ui::create("Scripts & Macros","ms_macros");
    ui::get(id)
        .action("Rescan Macros","Read .ms files from Kerosene/scripts and menyooStuff/scripts.",scan)
        .integer("Macro Number",&index,1,256,1,"%d","Select a file by number.").noSave()
        .info("Selected Macro","Select a file by number.",[]{return index>=1 && size_t(index)<=files.size()?files[index-1].label:util::fmt("— / %d",int(files.size()));})
        .action("Run Macro","Use trusted files only. Commands may change inventory and player settings.",start)
        .action("Stop Macro","Cancel remaining commands. Completed changes remain.",stop);
    return id;
}
}
