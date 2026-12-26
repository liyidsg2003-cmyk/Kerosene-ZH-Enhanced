#include "vehgeom.h"
#include <fstream>
#include "shop_kit.h"
#include "shop_shuffle.h"
#include "paint_cleanup.h"
#include <cassert>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <functional>
#include <iostream>
using namespace std;
using Vehicle=int; constexpr bool FALSE=false;
int veh=1;
namespace ui{
struct Item{function<void()> fn,enter;};
Item* current=nullptr;
const Item* liveSelected(){return current;}
}
string slotName(uint32_t s){return to_string(s);}namespace util{void notify(const char*,...){}void log(const char*,...){}}
namespace game{int vehicle(){return veh;}bool exists(int v){return v>0;}int modelOf(int v){return v*100;}}
map<int,map<uint32_t,int64_t>> dataNow;
map<uint32_t,uint32_t> slotFor;
uint32_t failId=0;
vector<uint32_t> writes;
struct Api{
 bool add(int v,uint32_t id){if(id==failId)return false;writes.push_back(id);dataNow[v][slotFor.at(id)]=id;return true;}
 bool remove(int v,uint32_t id){writes.push_back(0);dataNow[v][slotFor.at(id)]=0;return true;}
} testApi;
Api& api(){return testApi;}
bool apiParts(){return true;}
struct{int at;}g_cur;
void forgetNowParts(){}
int64_t readSlot(int v,uint32_t s){return dataNow[v][s];}
bool listedFor(int,uint32_t s,uint32_t id){return slotFor.at(id)==s;}
bool fitsModel(int,uint32_t){return true;}
void snapStock(int){}
void rememberStock(int,uint32_t,int64_t){}
namespace smartsuite{
bool pending=false,locked=false;
struct Change{uint32_t slot,item;bool anyPart=false;string why;};
struct Expected{uint32_t slot,item;int64_t before;};
struct Snapshot{int v,model;bool valid,readable;string what;map<uint32_t,int64_t> slots,appliedTo;}g_undo;
bool hasPending(int){return pending;}
vector<Change> lockFilter(vector<Change> c){if(locked)c.clear();return c;}
void queueVerify(int v,vector<Expected> ex,string,bool){
 assert(!ex.empty());
 for(auto a:ex)assert(readSlot(v,a.slot)==a.item);
 pending=true;
}
}
namespace smart{vehgeom::Table t;auto dataOf(uint32_t id){return t.find(id);}}
struct {bool paint=false;}g_locks;
#include "shop_live.inl"
int main(){
using namespace live;
slotFor={{11,1},{12,1},{13,1},{14,1},{21,2},{22,2}};
dataNow[1]={{1,11},{2,0}};
ui::Item x{pick(1,"A","A",[]{return List{{1,12}};})};
ui::Item y{pick(1,"B","B",[]{return List{{1,13}};})};
ui::Item z{pick(1,"C","C",[]{return List{{1,14},{2,21}};})};
double t=0;
auto focus=[&](ui::Item& it){ui::current=&it;tick(t+=1);tick(t+=.1);};
auto done=[&]{pending=false;tick(t+=1);};
auto check=[&](int i,int j=0){assert(readSlot(1,1)==i&&readSlot(1,2)==j);};
focus(x);check(12);focus(y);check(13);leave();check(11);assert(history.empty());
focus(x);x.fn();done();check(12);
focus(z);check(14,21);leave();check(12);
focus(y);y.fn();done();check(13);y.fn();done();check(12);
focus(z);z.fn();done();check(14,21);z.fn();done();check(12);
focus(x);check(12);focus(y);check(13);y.fn();y.fn();done();done();check(12);
focus(z);check(14,21);veh=2;tick(t+=1);check(12);assert(dataNow[2].empty());veh=1;
failId=21;focus(z);check(12);failId=0;
focus(y);check(13);dataNow[1][1]=14;leave();check(14);
locked=true;focus(x);check(14);locked=false;
focus(y);check(13);leave();check(14);
dataNow[1][2]=-1;focus(z);assert(readSlot(1,1)==14);leave();

ifstream f("data/parts_compare.tsv");vector<string> lines;string line;
vector<uint32_t> ids;
while(getline(f,line)){
 lines.push_back(line);if(line.size()<18||line[8]!='\t'||line[17]!='\t')continue;
 auto id=uint32_t(strtoul(line.c_str(),nullptr,16));auto slot=uint32_t(strtoul(line.c_str()+9,nullptr,16));
 slotFor[id]=slot;if(slot==shopkit::finish)ids.push_back(id);
}
smart::t.loadLines(lines);
assert(ids.size()==41);
auto read=[](uint32_t s){return readSlot(1,s);};
Values orig={{0x1FD596CBu,0x9CB3DDF1u},{0xC22B0BD3u,0xC5B6704Au},{0xDD9E4400u,0x68F821B8u},{shopkit::finish,0}};
for(auto id:ids){
 assert(shopkit::material(id,smart::dataOf));
 dataNow[1]=orig;
 ui::Item item{pick(1,to_string(id),"finish",[id]{return List{{shopkit::finish,id}};})};
 focus(item);
 assert(shopkit::installed(shopkit::finish,id,0,smart::dataOf,read));
 if(id==0x4810C070u){
  assert(read(0x1FD596CB)==0x8780F007u&&read(0xC22B0BD3)==0xCF8F7112u&&read(0xDD9E4400)==0x442E22C6u);
 }
 bool same=dataNow[1]==orig;
 leave();assert(dataNow[1]==orig);
 if(same){for(auto c:smart::dataOf(0x4810C070u)->children)dataNow[1][c.first]=c.second;}
 auto prior=dataNow[1];focus(item);item.fn();done();
 assert(!g_undo.slots.count(shopkit::finish));
 assert(shopkit::installed(shopkit::finish,id,0,smart::dataOf,read));
 for(auto child:smart::dataOf(id)->children){
   dataNow[1][child.first]=-1;assert(!shopkit::installed(shopkit::finish,id,0,smart::dataOf,read));
   dataNow[1][child.first]=0;assert(!shopkit::installed(shopkit::finish,id,0,smart::dataOf,read));
   dataNow[1][child.first]=child.second;
 }
 item.fn();done();assert(dataNow[1]==prior);leave();
}
{
 using namespace shufflelook;
 for(int m:{Paint,Accessories,Everything,Stripes,Colours,Finish}){
    for(auto slot:{0x1324C9DAu,0x03BC4FB4u,0xCF237743u,0x3A25339Au,0x46E7A30Fu})
        assert(!accepts(m,slot,0,false));
    assert(!accepts(m,0xE03DFE17u,1,false));
 }
 assert(accepts(Paint,shopkit::finish,3,false)&&accepts(Paint,0x5A3D8325u,3,true));
 assert(accepts(Stripes,0x805D8F10u,3,false)&&accepts(Stripes,0x46268FEEu,3,false));
 assert(accepts(Everything,0x659DA09Bu,1,false)&&!accepts(Paint,0x659DA09Bu,1,false));
 assert(!accepts(Accessories,shopkit::finish,3,false));
 slotFor[101]=0x805D8F10u;slotFor[102]=0x805D8F10u;
 dataNow[1]=orig;dataNow[1][0x805D8F10u]=101;auto prior=dataNow[1];
 ui::Item mixed{pick(1,"mixed","mixed",[]{return List{{shopkit::finish,0x4810C070u},{0x805D8F10u,102}};})};
 focus(mixed);assert(read(0x805D8F10u)==102);assert(shopkit::installed(shopkit::finish,0x4810C070u,0,smart::dataOf,read));
 leave();assert(dataNow[1]==prior);focus(mixed);mixed.fn();done();mixed.fn();done();leave();assert(dataNow[1]==prior);
 cout<<"PASS shuffle filters, simultaneous livery and material preview/undo"<<endl;
}
{
 dataNow[1]={{1,11},{2,0}};
 ui::Item row{};focus(row);
 auto first=pick(1,"roll/1","pair",[]{return List{{1,12},{2,21}};});
 assert(first.preview(true));focus(row);check(12,21);
 assert(first.adjustPage(1,14));check(14,21);
 assert(first.adjustPage(2,22));check(14,22);
 assert(!first.adjustPage(1,22));check(14,22);
 assert(cancel());check(11);
 auto second=pick(1,"roll/2","second",[]{return List{{1,13},{2,22}};});
 assert(second.preview(true));focus(row);check(13,22);
 dataNow[1][2]=0;
 assert(second.confirmPage());leave();done();check(13,0);
 assert(g_undo.slots.at(1)==11&&!g_undo.slots.count(2));
 assert(first.preview(true));dataNow[1][1]=0;leave();check(13);
 assert(first.preview(true));dataNow[1][1]=14;assert(!first.confirmPage());leave();check(14);
 focus(row);assert(checking(1));focus(row);assert(!checking(1));check(14);
 for(int i=0;i<100;++i){
    auto lim=shufflelook::budget(shufflelook::Everything,i,i,i);
    int decals=0,groups=0,body=0;
    for(int j=0;j<20;++j){
        decals+=lim.take(0xCA4AD6F8u,3,false);
        groups+=lim.take(0x805D8F10u,3,false);
        body+=lim.take(0x659DA09Bu,1,false);
    }
    assert(decals<=2&&groups<=2&&body>=2&&body<=5);
 }
 cout<<"PASS pinned roll, reroll, partial confirmation, empty-slot recovery, conflict, density"<<endl;
}
{
 ui::Item row{};focus(row);
 dataNow[1]={{1,11},{2,0}};
 auto a=pick(1,"roll/a","a",[]{return List{{1,12},{2,21}};});
 auto b=pick(1,"roll/b","b",[]{return List{{1,13},{2,21}};});
 auto c=pick(1,"roll/c","c",[]{return List{{1,14}};});
 assert(a.preview(true));writes.clear();
 assert(b.preview(true));check(13,21);assert(writes==vector<uint32_t>{13});
 assert(trial.before.at(1)==11&&trial.before.at(2)==0);
 writes.clear();assert(c.preview(true));check(14);assert(writes==vector<uint32_t>({14,0}));
 leave();check(11);assert(a.preview(true));assert(b.preview(true));
 assert(b.confirmPage());done();leave();check(13,21);
 assert(g_undo.slots.at(1)==11&&g_undo.slots.at(2)==0);
 dataNow[1]={{1,11},{2,0}};
 assert(a.preview(true));failId=22;
 auto bad=pick(1,"roll/fail","fail",[]{return List{{1,14},{2,22}};});
 assert(!bad.preview(true));check(12,21);assert(trial.key=="roll/a");failId=0;
 leave();check(11);
 auto clean=pick(1,"clean/test","paint",[]{return List{{1,0,true}};});
 assert(clean.preview(true));check(0);clean.commit();done();leave();
 assert(g_undo.slots.at(1)==11&&g_undo.appliedTo.at(1)==0);
 cout<<"PASS direct roll without stock writes, skipped unchanged, rollback, exit, confirm, paint removal"<<endl;
}
{
 using namespace paintclean;
 for(auto k:{Art,Layers,First,Second,Stripes,Stickers,Pearl,Material,Effects,Original,FlipOnly,PearlOnly}){
    for(auto s:{0x1324C9DAu,0x03BC4FB4u,0x5FBD8E4Du,0xCF237743u})assert(!includes(k,s,true));
 }
 assert(includes(First,first,true)&&!includes(First,second,true));
 assert(includes(Stripes,first,true)&&!includes(Stripes,first,false));
 assert(includes(Art,second,false)&&includes(Art,0xCA4AD6F8u,false));
 assert(!includes(Art,0x5A3D8325u,false)&&!includes(Material,first,true));
 assert(includes(Pearl,0x5A3D8325u,false)&&!includes(Pearl,0xC22B0BD3u,false));
 assert(desired(Original,0xFDB508CBu,123,-1)==123&&desired(Original,0xFDB508CBu,123,456)==456);
 assert(desired(Original,first,123,456)==0);
 for(auto id:knownFinishes){
    assert(shopkit::material(id,smart::dataOf));
    auto kind=id==pearlFinish?PearlOnly:FlipOnly;
    assert(isFlip(id)==(kind==FlipOnly));
    assert(protect(id,kind==FlipOnly,kind==PearlOnly));
    assert(!protect(id,kind!=FlipOnly,kind!=PearlOnly));
    dataNow[1]=orig;
    for(auto child:smart::dataOf(id)->children)dataNow[1][child.first]=child.second;
    dataNow[1][first]=101;dataNow[1][0x5A3D8325u]=987;
    auto base=dataNow[1];
    List changes;
    assert(!detach(kind==FlipOnly?PearlOnly:FlipOnly,id,smart::dataOf,read,changes)&&changes.empty());
    assert(detach(kind,id,smart::dataOf,read,changes)&&changes.size()==3);
    auto clear=pick(1,"clean/flip","flip",[changes]{return changes;});
    writes.clear();assert(clear.preview(true));
    if(kind==FlipOnly){
        assert(shopkit::installed(shopkit::finish,gloss,0,smart::dataOf,read));
        assert(writes.size()==3&&find(writes.begin(),writes.end(),0u)==writes.end());
    }else{
        assert(writes==vector<uint32_t>({0,0,0}));
        for(auto child:smart::dataOf(id)->children)assert(read(child.first)==0);
    }
    assert(read(first)==101&&read(0x5A3D8325u)==987);
    leave();assert(dataNow[1]==base);
    dataNow[1][shopkit::finish]=id;changes.clear();
    assert(detach(kind,id,smart::dataOf,read,changes)&&changes.size()==1);
    auto target=kind==FlipOnly?gloss:0u;
    assert(changes.front().item==target);
    auto direct=pick(1,"clean/direct","direct",[changes]{return changes;});
    assert(direct.preview(true));assert(read(shopkit::finish)==target);
    leave();assert(read(shopkit::finish)==id);
 }
 cout<<"PASS cleanup masks, all flip variants to plain Gloss, direct and expanded material, pearl protection, rollback"<<endl;
}
dataNow[1]=orig;failId=0xCF8F7112u;
ui::Item fail{pick(1,"fail","fail",[]{return List{{shopkit::finish,0x4810C070u}};})};
focus(fail);assert(dataNow[1]==orig);assert(trial.key.empty());leave();
cout<<"PASS 41 real kits + real log + partial failure rollback"<<endl;
cout<<"PASS live preview, cancel, repeat A, deferred undo, vehicle, rollback, conflict, lock, unreadable"<<endl;
}
