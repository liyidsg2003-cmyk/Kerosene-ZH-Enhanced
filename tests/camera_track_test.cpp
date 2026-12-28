#include "camera_track.h"
#include <cassert>
#include <cstdio>
int main(){
 track::Path p;track::Key k{};
 assert(!p.start());
 p.keys.push_back({0,0,0,10,179,170,60});
 assert(!p.start());
 p.keys.push_back({10,10,10,20,-179,-170,80});
 assert(p.start() && p.step(1.5f,k));
 assert(k.x==5 && k.yaw==180 && k.roll==180 && k.fov==70);
 assert(p.step(2,k) && !p.running && k.x==10);
 p.loop=true;assert(p.start() && p.step(4.5f,k) && k.x==5);
 assert(p.step(1.5f,k) && k.x==0);
 assert(!p.step(NAN,k));
 puts("camera_track: passed");
}
