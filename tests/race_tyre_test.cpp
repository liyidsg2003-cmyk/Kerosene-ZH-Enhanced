#include "vehsmart.h"
#include "vehcompare.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <map>
using namespace std;
using Vehicle=int;
namespace smart{vshop_compare::Table t;auto dataOf(uint32_t i){return t.find(i);}}
constexpr uint32_t kTires=0x90C4FF07,kTiresRear=0x113E14BB,kGrip=0x40665BB5,kSusp=0xE6DE018F,kRideFront=0x5DABD1FE,kRideRear=0xD2BA6A19,kEngine=1,kBrakes=2,kTrans=3;
struct Change{uint32_t slot,item;bool anyPart;string why;};
vehsmart::Locks g_locks;
map<uint32_t,vector<uint32_t>> pool;
map<uint32_t,int64_t> installed;
map<int,uint32_t> grip;
vector<uint32_t> model;
string cat="Sports";
string categoryOf(){return cat;}
const auto& modelParts(uint32_t){return model;}
const auto& listed(uint32_t s){return pool[s];}
uint32_t gripIdFromNumber(int n){return grip[n];}
bool listedFor(Vehicle,uint32_t s,uint32_t i){auto& p=pool[s];return find(p.begin(),p.end(),i)!=p.end();}
bool fitsModel(Vehicle,uint32_t){return true;}
int64_t readSlot(Vehicle,uint32_t s){return installed[s];}
string partName(uint32_t){return "";}string slotName(uint32_t){return "";}
bool kitInstalled(int,uint32_t,uint32_t,int){return false;}
uint32_t bestPart(int,uint32_t){return 0;}
#include "shop_courses.inl"
int main(){
ifstream f("data/parts_compare.tsv");vector<string> lines;string l;while(getline(f,l))lines.push_back(l);smart::t.loadLines(lines);
for(auto& kv:smart::t.rows()){
 auto& d=kv.second;pool[d.slot].push_back(d.part);if(d.slot==kGrip)grip[d.gripId]=d.part;
}
int n=0,whole=0;vector<string> notes;
for(auto c:courses){
 cat=c.group<3?"Sports":"Motorcycles & Bicycles";
 model={grip[c.tyre]};
 for(bool full:{true,false}){
  vector<Change> list;addTyre(1,c.tyre,c.alt,full,list,notes);
  assert(list.size()==1);
  auto x=list.front();auto d=smart::dataOf(x.item);
  assert(x.slot==kTires);++whole;assert(vshop_compare::resolveGripChild(*d,smart::t)->gripId==c.tyre);
  ++n;
 }
}
assert(whole>=17);
for(int id:{23,24,25,27,28,29})assert(!familyAllows(1,id));
assert(!familyAllows(3,1)&&!familyAllows(4,24)&&!familyAllows(3,29));
cat="Off-Road";
for(float h:{.15f,-.03f,.15f,-.09f,.06f}){
 vector<Change> list;targetHeight(1,h,list,notes);assert(list.size()==1);auto x=list.front();
 assert(abs(smart::dataOf(x.item)->height-h)<.0001);installed[x.slot]=x.item;
}
pool[kSusp].clear();vector<Change> list;targetHeight(1,.15f,list,notes);assert(list.size()==2);
pool[kTires].clear();list.clear();addTyre(1,1,4,true,list,notes);assert(list.empty());list.clear();addTyre(1,1,4,false,list,notes);assert(list.empty());
g_locks.grip=true;list.clear();addTyre(1,1,4,true,list,notes);assert(list.empty());
cout<<"PASS "<<n<<" course/tyre plans; "<<whole<<" full kits; repeated height, split, fallback, locks"<<endl;
}
