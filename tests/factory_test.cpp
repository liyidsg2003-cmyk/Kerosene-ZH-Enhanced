#include <cassert>
#include <cstdint>
#include <algorithm>
#include <string>
#include <vector>
#include <cstdio>
using Vehicle=int;using Car=int;
using Ids=std::vector<uint32_t>;
int carId=1,g_car=0;double clockNow=1;
uint32_t kitId=9,current=1,refuse=0;
Ids items{10,99,111},possibleIds{1,3,2},calls;
namespace game{int vehicle(){return carId;}bool exists(int v){return v>0;}int modelOf(int){return 42;}}
namespace vmods{struct Info{};bool inspect(int,Info*){return true;}uint32_t kit(Info){return kitId;}uint32_t preset(Info){return current;}}
namespace vpresets{
 bool bodyless(uint32_t id){return id==3;}bool supported(){return true;}
 Ids possible(int){return possibleIds;}
 bool apply(int v,uint32_t id){
   assert(v==1&&id!=3);calls.push_back(id);
   if(refuse!=id&&id!=current){current=id;items={10,id*100};}
   return true;
 }
}
namespace ui{
 bool isOpen(){return false;}int currentMenu(){return 9;}void refresh(){}
 struct Menu{void info(const char*,const char*){}template<class T>void action(std::string,const char*,T){}};
}
namespace util{
 void notify(const char*,...){}void log(const char*,...){}double now(){return clockNow;}
 std::string fmt(const char*,...){return "";}
}
namespace smartsuite{void clearSmartCache(){}}
namespace rework{void clearColourCache(){}void invalidateLiveRating(){}}
bool apiParts(){return true;}bool allParts(int,Ids* out){*out=items;return true;}
void forgetCar(){}void forgetUndoForStock(int){}bool stillFitting(int){return false;}
unsigned partSlot(unsigned i){return i;}bool riskySlot(unsigned){return false;}constexpr unsigned kRimsSlot=99;
struct Api{
 void remove(int v,unsigned id){assert(v==1);items.erase(std::remove(items.begin(),items.end(),id),items.end());}
 void add(int v,unsigned id){assert(v==1);items.push_back(id);}
} host;
Api& api(){return host;}
#include "shop_factory.inl"
void run(){for(int i=0;i<40&&factoryBusy(1);++i){clockNow+=.2;factory::tick(clockNow);}assert(!factoryBusy(1));}
int main(){
 using namespace factory;
 State before;assert(read(1,before));start(before,1);run();
 assert(calls==Ids({2,1})&&items==Ids({10,100})&&job.available);
 undo(false);run();assert(equal(before.parts,items)&&!job.available);
 calls.clear();possibleIds={1,3};start(before,1);assert(calls.empty());
 possibleIds={1,2};start(before,2);run();assert(current==2);
 undo(false);run();assert(current==1&&equal(before.parts,items));
 calls.clear();carId=2;start(before,1);assert(calls.empty());carId=1;
 start(before,1);carId=2;run();assert(current==1&&equal(before.parts,items));carId=1;
 refuse=2;start(before,1);run();assert(current==1&&equal(before.parts,items));
 puts("PASS native preset bridge, undo, wrong car, bodyless, single preset, timeout");
}
