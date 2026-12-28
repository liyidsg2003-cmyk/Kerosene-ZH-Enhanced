#include "travel_rules.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace travel_rules;
 float d=220;
 assert(!nearer(300,d) && !nearer(NAN,d));
 assert(nearer(50,d) && !nearer(100,d) && nearer(10,d) && d==10);
 Waypoint w;
 assert(!w.update(true,50,20,true));
 assert(!w.update(true,50,20,true));
 assert(!w.update(true,51,21,false));
 assert(w.update(true,51,21,true));
 assert(!w.update(true,51,21,true));
 assert(!w.update(false,0,0,true));
 assert(w.update(true,51,21,true));
 assert(!w.update(true,NAN,21,true));
 puts("travel_rules: passed");
}
