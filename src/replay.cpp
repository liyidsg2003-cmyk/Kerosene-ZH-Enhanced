// Progress app deep links and replay events, Menyoo DX12 v4.3.2 (MIT, docs/Menyoo-LICENSE.txt).
// Leave the game's own confirmation open. Never force a thread or write mission state.
#include "kerosene.h"
#include "workshop.h"
#include "version.h"
#include <cstring>
namespace replay {
namespace {
struct Mission{std::string name,chapter,id;uint32_t hash=0;int number=0;};
std::vector<Mission> list;
std::vector<size_t> matches;
int chapter=0,index=1;
std::string query;
uint32_t pending=0;
double start=0;
Ped owner{};
void filter(){
    matches.clear();index=1;
    for(size_t i=0;i<list.size();++i){
        const auto& r=list[i];
        if(chapter && r.number!=chapter)continue;
        if(!query.empty() && util::lower(r.name+" "+r.id+" "+r.chapter).find(query)==std::string::npos)continue;
        matches.push_back(i);
    }
}
void catalog(){
    list.clear();matches.clear();
#if defined(_WIN32)
    auto path=util::moduleDir()+L"menyooStuff\\names.json";
    if(util::fileExists(util::dataDir()+L"missions.json"))path=util::dataDir()+L"missions.json";
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&attr) || attr.nFileSizeHigh ||
       attr.nFileSizeLow>16*1024*1024 || (attr.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))return;
    std::string data;
    for(auto& line:util::readLines(path))data+=line+"\n";
    json::Value doc;
    if(!json::parse(data,&doc))return;
    for(auto& x:doc.list("missions")){
        auto id=x.s("mission_id"),name=x.s("name"),ch=x.s("chapter");
        if(id.empty() || id.size()>64 || name.empty() || name.size()>256 || ch.size()>128 ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos)continue;
        int n=6;
        for(char c:ch)if(c>='1' && c<='5'){n=c-'0';break;}
        list.push_back({name,ch,id,util::joaat(util::lower(id).c_str()),n});
        if(list.size()>=512)break;
    }
    filter();
#endif
}
const Mission* selected(){
    return index>0 && size_t(index)<=matches.size()?&list[matches[index-1]]:nullptr;
}
int send(uint32_t hash,int number){
#if defined(_WIN32) && defined(_MSC_VER)
    __try{
        using A=uintptr_t;using U=uint32_t;
        auto b=A(getGameBase());
        if(!b || getGameVersion()!=KEROSENE_GAME_BUILD ||
           memcmp((void*)(b+0x2319000),"\x41\x56\x56\x57\x53\x48\x83\xec",8) ||
           memcmp((void*)(b+0x1b96760),"\x41\x57\x41\x56\x41\x55\x41\x54",8))return -1;
        if(number){
            constexpr U categories[]={0,0xcc8210c6,0x3bbfef40,0xf0edd99d,0xde33b429,0x97baa754,0};
            U link[]={0x40f57733,0xde034d2f,categories[number],hash,0,~0u};
            auto rc=reinterpret_cast<U(*)(U,const U*)>(b+0x2319000)(link[0],link);
            return rc==~0u?-1:1;
        }
        auto mgr=*reinterpret_cast<A*>(b+0x74fc240);
        if(mgr<65536)return 0;
        auto n=*reinterpret_cast<U*>(mgr+0x38);
        A groups=*reinterpret_cast<A*>(mgr+0x40);
        if(!n || n>1024 || groups<65536)return 0;
        for(U i=0;i<n;i++){
            A group=groups+i*0xd0;
            for(int j=0;j<16;j++){
                if(*reinterpret_cast<uint8_t*>(group+j)&128)continue;
                auto slot=reinterpret_cast<U*>(group+16+j*12);
                if(slot[0]!=0x14b6ffaa || !slot[2])continue;
                U event[]={0xb841988c,0,hash,0,0,0};
                return reinterpret_cast<uint8_t(*)(A,U,const U*)>(b+0x1b96760)(mgr,slot[0],event)?1:-1;
            }
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){return -1;}
#endif
    return 0;
}
void play(){
    if(pending || teleport::busy() || spooner::active() || freecam::active() || !game::exists(game::me()))return util::notify("Finish the current action first.");
    auto m=selected();
    if(!m)return util::notify("No mission selected.");
    if(send(m->hash,m->number)!=1)return util::notify("Mission replay unavailable.");
    pending=m->hash;start=util::now();owner=game::me();
}
}
void reset(){pending=0;}
void tick(double now){
    if(!pending || now-start<.6)return;
    if(owner!=game::me() || !game::exists(owner) || now-start>6){
        reset();return util::notify("Mission replay unavailable.");
    }
    int rc=send(pending,0);
    if(!rc)return;
    reset();
    if(rc>0)util::notify("Replay requested. Confirm in the game.");
    else util::notify("Mission replay unavailable.");
}
int menu(){
    int id=ui::create("Story Mission Replay","mission_replay");
    ui::get(id)
        .action("Load Mission Catalog","Read missions.json or the local Menyoo names.json.",[]{
            catalog();util::notify("Missions loaded: %d",int(list.size()));
        })
        .list("Chapter",&chapter,{"All Chapters","Chapter 1","Chapter 2","Chapter 3","Chapter 4","Chapter 5","Other"},"Filter the mission catalog.",filter).noSave()
        .action("Search Missions","Filter by name or mission code.",[]{
            ui::textInput(i18n::tr("Search Missions"),query,[](const std::string& s){query=util::lower(s);filter();});
        }).val([]{return query;})
        .integer("Mission Number",&index,1,512,1,"%d","Choose from the matches below.").noSave()
        .info("Selected Mission","Choose from the matches below.",[]{
            auto m=selected();return m?m->chapter+" / "+m->name+" / "+m->id:util::fmt("— / %d",int(matches.size()));
        })
        .action("Pick Random Mission","Choose from the matches below.",[]{
            if(matches.empty())return util::notify("No mission selected.");
            index=1+int(uint64_t(util::now()*1000)%matches.size());
        })
        .action("Start Mission Replay","Request replay via Progress. Confirm in the game. Save first.",play)
        .action("Cancel Replay Request","Cancel a pending request before the game accepts it.",reset);
    return id;
}
}
