#include "../src/vehratings.h"
#include <cstdio>
#include <cmath>
static int fails=0,pass=0;
#define C(c,what) do{if(c)++pass;else{++fails;std::printf("FAIL: %s\n",what);}}while(0)
int main(){
  float road[6]={669.f,6.1f*100.f,3.7f*100.f,7.4f*100.f,0.f,0.85f};
  float off[6]={578.f,6.1f*100.f,4.3f*100.f,7.4f*100.f,0.f,0.85f};
  auto r=vehratings::fromNative(road,off,true,true);
  C(r.valid,"valid");
  C(r.road==669 && r.offroad==578 && r.overall==669,"1000 ratings");
  C(std::fabs(r.bars.speed-6.1f)<.01f,"speed 6.1");
  C(std::fabs(r.bars.acceleration-7.4f)<.01f,"accel 7.4");
  C(std::fabs(r.bars.asphalt-3.7f)<.01f,"asphalt 3.7");
  C(std::fabs(r.bars.offroad-4.3f)<.01f,"offroad 4.3");
  C(std::fabs(r.bars.strength-8.5f)<.01f,"strength 8.5");
  auto n=vehratings::fromNative(nullptr,nullptr,false,false);
  C(!n.valid,"invalid");
  float big[6]={1500.f,2000.f,2000.f,2000.f,0.f,20.f};
  auto b=vehratings::fromNative(big,big,true,true);
  C(b.road==1000 && b.bars.speed==10 && b.bars.strength==10,"clamped");
  float noRoad[6]={0,0,0,0,0,0}; float onlyOff[6]={727.f,5.5f*100,8.4f*100,5.8f*100,0,3.5f};
  auto o=vehratings::fromNative(noRoad,onlyOff,false,true);
  C(o.valid && o.road==0 && o.offroad==727 && o.overall==727,"offroad only");
  std::printf("vehratings_test: %d passed, %d failed\n",pass,fails);
  return fails?1:0;
}