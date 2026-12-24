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
#include "shop_kit.h"
#ifndef LIVE_SLIDER_TEST
#include "vehgeom.h"
namespace smart{vehgeom::Table t;auto dataOf(uint32_t i){return t.find(i);}}
struct{bool paint=false;}g_locks;
#endif
#include "shop_live.inl"

int main(){
using namespace live;
slotFor={{11,1},{12,1},{13,1}};dataNow[1][1]=12;tick(1);
Trial t{1,100,{{1,11}},{{1,12}},"tyre","test"};
failId=11;assert(!restore(t));assert(checking(1));failId=0;
tick(1.2);assert(readSlot(1,1)==11);tick(1.6);assert(!checking(1));
dataNow[1][1]=13;assert(!restore(t));tick(2);tick(2.5);assert(readSlot(1,1)==13&&!checking(1));
dataNow[1][1]=-1;assert(!restore(t));tick(3);dataNow[1][1]=11;tick(3.5);assert(!checking(1));
dataNow[1][1]=12;failId=11;assert(!restore(t));failId=0;pending=true;tick(4);tick(4.5);assert(readSlot(1,1)==12&&!checking(1));
cout<<"PASS delayed restore, external edit, transient unreadable, new pending batch"<<endl;
}
