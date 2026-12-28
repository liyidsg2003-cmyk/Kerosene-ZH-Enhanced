// Story-mode stat table layout from Menyoo DX12 v4.3.2 (MIT, docs/Menyoo-LICENSE.txt).
// Selection is by full ID. The scanner never accepts addresses or writes table memory.
#include "kerosene.h"
#include "version.h"
#include <cstring>
#include <cstdlib>
#include <ctime>
namespace liveStats {
namespace {
struct Id {
    uint32_t base=0,perm=0,prefix=0,index=~0u;
    bool operator==(const Id& b)const{return base==b.base && perm==b.perm && prefix==b.prefix;}
};
struct Row{Id id;int type=0;char name[129]{};double value=0;};
std::vector<Row> all,results;
std::string query;
int selection=1,mode=0;
double needle=0;
Ped owner{};
unsigned revision=0;
bool allowed(uint32_t prefix){
    return prefix==0x25350e5c || prefix==0xb3634b85 || prefix==0x5b5eeffe;
}
#if defined(_WIN32) && defined(_MSC_VER)
using A=uintptr_t;
template<class T>T get(A a){return *reinterpret_cast<const T*>(a);}
bool valid(A p){return p>65536 && p<0x7fffffff0000ull;}
bool snapshot(Row* out,size_t cap,size_t* used){
    __try {
        A b=A(getGameBase());
        if(!b || getGameVersion()!=KEROSENE_GAME_BUILD || memcmp((void*)(b+0x12d0610),"\x56\x48\x83\xec\x20\x48\x89\xce",8))return false;
        A iface=get<A>(b+0xa922f98);
        if(!valid(iface))return false;
        A map=iface+8;
        uint32_t n=get<uint32_t>(map+16),size=get<uint32_t>(map+20);
        A ptr=get<A>(map+24);
        if(get<uint8_t>(map+0x7d) || !valid(ptr) || !size || !n || n>65536 || size>16*n)return false;
        for(uint32_t i=0;i<n;i++){
            A group=ptr+i*0x190;
            for(int slot=0;slot<16;slot++){
                if(get<uint8_t>(group+slot)&128)continue;
                A cell=group+16+24*slot;
                Id id{get<uint32_t>(cell),get<uint32_t>(cell+4),get<uint32_t>(cell+8)};
                A obj=get<A>(cell+16);
                if(!id.base || !valid(obj))continue;
                A vt=get<A>(obj);
                if(vt<b+0x6000000 || vt>=b+0x7800000)continue;
                A fn=get<A>(vt+0xd8);
                if(fn<b+4096 || fn>=b+0x6400000)continue;
                int kind=reinterpret_cast<uint8_t(*)(A)>(fn)(obj);
                if(kind!=1 && kind!=2 && kind!=4 && kind!=5 && kind!=6 && kind!=7)continue;
                A read=get<A>(vt+(kind==2?0x78:kind==4?0x80:0x68));
                if(read<b+4096 || read>=b+0x6400000)continue;
                double value=kind==2?double(reinterpret_cast<float(*)(A)>(read)(obj)):
                    kind==4?double(reinterpret_cast<uint8_t(*)(A)>(read)(obj)!=0):double(reinterpret_cast<int(*)(A)>(read)(obj));
                if(!std::isfinite(value))continue;
                if(*used>=cap)return false;
                auto& r=out[(*used)++];
                r.id=id;r.type=kind;r.value=value;
                A namefn=get<A>(vt+0xa8);
                if(namefn>=b+4096 && namefn<b+0x6400000){
                    A name=reinterpret_cast<A(*)(A)>(namefn)(obj);
                    if(valid(name))for(int j=0;j<128;j++){
                        char c=get<char>(name+j);
                        if(c<32 || c>126)break;
                        r.name[j]=c;
                    }
                }
            }
        }
        return *used && ptr==get<A>(map+24) && size==get<uint32_t>(map+20);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#else
bool snapshot(Row*,size_t,size_t*){return false;}
#endif
std::string title(const Row& r){
    return util::fmt("%s %08X/%08X/%08X",r.name,r.id.base,r.id.perm,r.id.prefix);
}
bool read(Row& r){
    alignas(16) Id id=r.id;
    Any key=reinterpret_cast<Any>(&id);
    if(!allowed(id.prefix) || !STATS::STAT_ID_IS_VALID(key))return false;
    alignas(16) int64_t v=0;
    Any out=reinterpret_cast<Any>(&v);
    if(r.type==2){
        if(!STATS::STAT_ID_GET_FLOAT(key,out))return false;
        float f;memcpy(&f,&v,4);r.value=f;
    }else if(r.type==4){
        if(!STATS::STAT_ID_GET_BOOL(key,out))return false;
        r.value=int(v)!=0;
    }else if(r.type==1){
        if(!STATS::STAT_ID_GET_INT(key,out))return false;
        r.value=int(v);
    }else return false;
    return std::isfinite(r.value);
}
void clear(){++revision;owner={};all.clear();results.clear();selection=1;}
Row* current(){return selection>=1 && size_t(selection)<=results.size()?&results[selection-1]:nullptr;}
bool matches(double v,double old,bool refine){
    switch(mode){
    case 1:return std::fabs(v-needle)<.00001;
    case 2:return v>needle;
    case 3:return v<needle;
    case 4:return refine && v!=old;
    case 5:return refine && v==old;
    case 6:return refine && v>old;
    case 7:return refine && v<old;
    default:return true;
    }
}
void scan(bool refine){
    if(refine && (results.empty() || game::me()!=owner))return util::notify("Start a new stat scan first.");
    if(!refine && mode>=4)return util::notify("Use a comparison with the previous value only when refining.");
    std::vector<Row> fresh(65536);
    size_t n=0;
    if(!snapshot(fresh.data(),fresh.size(),&n))return util::notify("Live stat table unavailable.");
    fresh.resize(n);
    auto less=[](const Row& a,const Row& b){
        if(a.id.base!=b.id.base)return a.id.base<b.id.base;
        if(a.id.perm!=b.id.perm)return a.id.perm<b.id.perm;
        return a.id.prefix<b.id.prefix;
    };
    std::sort(fresh.begin(),fresh.end(),less);
    std::vector<Row> found;
    for(auto& r:fresh){
        double old=r.value;
        if(refine){
            auto it=std::lower_bound(results.begin(),results.end(),r,less);
            if(it==results.end() || !(it->id==r.id) || it->type!=r.type)continue;
            old=it->value;
        }
        if(matches(r.value,old,refine) && (query.empty() || util::lower(title(r)).find(query)!=std::string::npos))
            found.push_back(r);
    }
    ++revision;owner=game::me();
    all.swap(fresh);results.swap(found);selection=1;
    util::notify("Matching stats: %d of %d",int(results.size()),int(all.size()));
}
bool exportRows(const std::vector<Row>& rows){
    if(rows.empty())return false;
    std::string t="name\tbase\tperm\tprefix\ttype\tvalue\n";
    for(auto& r:rows)t+=util::fmt("'%s\t%08X\t%08X\t%08X\t%d\t%.9g\n",r.name,r.id.base,r.id.perm,r.id.prefix,r.type,r.value);
    auto file=util::dataDir()+L"live_stats_"+std::to_wstring(std::time(nullptr));
    for(int i=0;i<100;i++){
        auto path=file+L"_"+std::to_wstring(i)+L".tsv";
        if(!util::fileExists(path))return util::writeFile(path,t);
    }
    return false;
}
bool number(const std::string& text,double& value){
    char* end=nullptr;
    value=std::strtod(text.c_str(),&end);
    return end!=text.c_str() && end==text.data()+text.size() && std::isfinite(value) && std::fabs(value)<=2147483647.;
}
void change(){
    auto r=current();
    if(!r || game::me()!=owner || !game::exists(owner))return util::notify("Start a new stat scan first.");
    auto before=*r;
    if(!read(before) || before.value!=r->value)return util::notify("Stat changed or read-only. Scan again.");
    auto rev=revision;
    ui::textInput(i18n::tr("New stat value"),util::fmt("%.9g",before.value),[before,rev](const std::string& text){
        double v;
        if(!number(text,v) || (before.type!=2 && trunc(v)!=v) || (before.type==4 && v!=0 && v!=1))return util::notify("Invalid stat value.");
        auto live=before;
        auto row=current();
        if(!row || revision!=rev || !(row->id==before.id) || owner!=game::me() || !game::exists(owner) ||
           !read(live) || live.value!=before.value)return util::notify("Stat changed or read-only. Scan again.");
        if(v==before.value)return;
        if(!exportRows({before}))return util::notify("Stat backup failed. No change made.");
        alignas(16) Id id=before.id;
        Any key=reinterpret_cast<Any>(&id);
        if(live.type==2)STATS::STAT_ID_SET_FLOAT(key,float(v));
        else if(live.type==1)STATS::STAT_ID_SET_INT(key,int(v));
        else vh::invoke<BOOL>(0xCD98285EC4AEF8CAull,key,BOOL(v!=0));
        if(!read(live) || live.value!=(live.type==2?double(float(v)):v))return util::notify("Stat write not confirmed. Scan again.");
        *row=live;
        for(auto& a:all)if(a.id==live.id)a.value=live.value;
        util::notify("Stat updated and verified.");
    });
}
}
void unloadHook(){clear();}
void reset(){clear();}
int menu(){
    static const bool registered=util::onPluginUnload(&unloadHook);
    (void)registered;
    int id=ui::create("Live Stats & Value Scan","live_stats");
    ui::get(id)
        .action("Stat Name Filter","Search by name or hexadecimal ID. Leave blank to clear.",[]{
            ui::textInput(i18n::tr("Stat Name Filter"),query,[](const std::string& s){query=util::lower(s);});
        }).val([]{return query;})
        .list("Value Comparison",&mode,{"Any Value","Equal","Greater Than","Less Than","Changed","Unchanged","Increased","Decreased"},"Changes are measured since your last scan.").noSave()
        .action("Comparison Value","Enter the number to match.",[]{
            ui::textInput(i18n::tr("Comparison Value"),util::fmt("%.9g",needle),[](const std::string& s){
                double x;if(number(s,x))needle=x;else util::notify("Invalid stat value.");
            });
        }).val([]{return util::fmt("%.9g",needle);})
        .action("New Stat Scan","Scan numeric values in the live game stat table.",[]{scan(false);})
        .action("Refine Results","Keep only previous results matching this comparison.",[]{scan(true);})
        .integer("Result Number",&selection,1,65536,1,"%d","Select a row from the scan.").noSave()
        .info("Stat ID","Name, base, variation and character prefix.",[]{auto r=current();return r?title(*r):std::string("—");})
        .info("Scanned Value","Select a row from the scan.",[]{auto r=current();return util::fmt("%d / %d    %.9g",selection,int(results.size()),r?r->value:0);})
        .action("Edit Story Stat","May affect saves. Back up the current value to TSV before writing and verify the result.",change)
        .action("Export All Stats","Write the latest scan to a new TSV in Kerosene.",[]{
            if(exportRows(all))util::notify("Stats exported to Kerosene.");else util::notify("Stat export failed.");
        });
    return id;
}
}
