#include "display_rules.h"
#include <cassert>
#include <cstdio>
int main(){
    using namespace displayRules;
    assert(hdrGain(0,200)==100 && hdrGain(200,200)==100 && hdrGain(300,200)==100);
    assert(hdrGain(100,200)==73);
    assert(tint(0xfecbaa11,100)==0xfecbaa11);
    assert(tint(0xffffff11,160)==0xffffff11);
    assert(tint(0x8040207f,50)==0x4020107f);
    assert(!delayMs(.05,0) && !delayMs(.1,60));
    assert(delayMs(.010,60)==7 && delayMs(.0,20)==50);
    puts("display_rules: passed");
}
