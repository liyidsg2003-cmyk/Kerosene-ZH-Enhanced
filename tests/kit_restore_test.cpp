#include "vehgeom.h"
#include <fstream>
#include "shop_kit.h"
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
struct Api{
 bool add(int v,uint32_t id){if(id==failId)return false;dataNow[v][slotFor.at(id)]=id;return true;}
 bool remove(int v,uint32_t id){dataNow[v][slotFor.at(id)]=0;return true;}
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
dataNow[1]=orig;failId=0xCF8F7112u;
ui::Item fail{pick(1,"fail","fail",[]{return List{{shopkit::finish,0x4810C070u}};})};
focus(fail);assert(dataNow[1]==orig);assert(trial.key.empty());leave();
cout<<"PASS 41 real kits + real log + partial failure rollback"<<endl;
cout<<"PASS live preview, cancel, repeat A, deferred undo, vehicle, rollback, conflict, lock, unreadable"<<endl;
}
