#include "vehsmart.h"
#include "vehcompare.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <map>
using namespace std;
using Vehicle=int;
namespace smart{vshop_compare::Table t;auto dataOf(uint32_t i){return t.find(i);}}
constexpr uint32_t kTires=0x90C4FF07,kTiresRear=0x113E14BB,kGrip=0x40665BB5,kSusp=0xE6DE018F,kRideFront=0x5DABD1FE,kRideRear=0xD2BA6A19,kEngine=0x1324C9DA,kBrakes=0x3A25339A,kTrans=0x03BC4FB4,kTune=0xFB1F80FF,kSteer=0x4C41A65E;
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
map<uint32_t,string> names;
string rawName(uint32_t i){return names[i];}
#include "shop_event.inl"
int main(){
ifstream f("data/parts_compare.tsv");vector<string> lines;string l;while(getline(f,l))lines.push_back(l);smart::t.loadLines(lines);
for(auto& kv:smart::t.rows()){
 auto& d=kv.second;pool[d.slot].push_back(d.part);if(d.slot==kGrip)grip[d.gripId]=d.part;
}

ifstream parts("data/vehicle_parts.txt");
while(getline(parts,l))if(l.size()>11&&l[0]=='P'&&l[1]=='|'){
 auto id=uint32_t(stoul(l.substr(2,8),nullptr,16));auto n=l.substr(11);names[id]=n;
 if(n.find("Engine Upgrade Stage ")==0)pool[kEngine].push_back(id);
 if(n.find("Transmission Upgrade Level ")==0)pool[kTrans].push_back(id);
}
int plans=0;
for(auto c:courses){
 cat=c.group<3?"Sports":"Motorcycles & Bicycles";model={grip[c.tyre]};
 for(int scope=0;scope<=3;scope++){
  auto plan=eventPlan(1,c,scope);map<uint32_t,uint32_t> result;
  for(auto x:plan.parts){assert(!result.count(x.slot));result[x.slot]=x.item;}
  assert(result.count(kGrip)+result.count(kTires)==1);
  bool full=scope==0&&c.group!=4;
  assert((result.count(kSusp)>0)==(c.height!=0&&scope<=1));
  assert((result.count(kTune)>0)==full&&(result.count(kEngine)>0)==full&&(result.count(kTrans)>0)==full);
  assert(!result.count(kBrakes)&&(result.count(kSteer)>0)==(full&&c.group<3));
  if(full){
    auto d=smart::dataOf(result[kTune]);assert(d->hasBrake&&abs(d->brake-c.spec.brake)<.001&&abs(d->rebound-c.spec.rebound)<.001);
    assert(rawName(result[kEngine])[21]=='0'+c.spec.engine);
    assert(rawName(result[kTrans])[27]=='0'+c.spec.gear);
    if(c.group<3)assert(abs(smart::dataOf(result[kSteer])->steer-c.spec.angle)<.001);
  }
  plans++;
 }
 g_locks.power=g_locks.suspension=g_locks.grip=true;assert(eventPlan(1,c,0).parts.empty());g_locks={};
}
cat="Sports";assert(eventPlan(1,courses[15],0).parts.empty());
pool[kTune].clear();pool[kSteer].clear();installed[kEngine]=-1;
for(auto x:eventPlan(1,courses[0],0).parts)assert(x.slot!=kTune&&x.slot!=kSteer&&x.slot!=kEngine);
cout<<"PASS "<<plans<<" plans, locks, mismatch, missing parts"<<endl;
}
