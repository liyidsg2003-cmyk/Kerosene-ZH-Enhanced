#include "menu_input_gate.h"
#include "pad_filter.h"
#include <cassert>
#include <iostream>
struct Button{bool pressed=false,fired=false;};
int main(){
 int tests=0;
 for(int b=0;b<7;++b)for(bool pad:{false,true}){
    menuinput::Gate g;
    assert(g.take(0,true,true,pad,b));
    assert(!g.take(.01,true,true,!pad,b));
    assert(!g.take(.02,false,false,pad,b));
    assert(!g.take(.11,true,true,!pad,b));
    assert(!g.repeat);
    assert(!g.take(.13,false,false,!pad,b));
    assert(g.take(.31,true,true,pad,b));
    assert(!g.take(.95,true,true,pad,b));
    assert(g.repeat==(b<4));
    assert(!g.take(1,false,false,pad,b));
    assert(g.take(1.1,false,true,pad,b));
    ++tests;
 }
 for(int m=0;m<64;m++)for(int held=0;held<16;held++){
    Button btn[6]={};for(int i=0;i<6;++i){btn[i].pressed=m&(1<<i);btn[i].fired=(held|m)&(1<<i);}
    menuinput::resolve(btn);
    int n=0;for(auto b:btn)n+=b.fired||b.pressed;
    assert(n<=1);if(m&32)assert(btn[5].pressed);
    if(m==16)assert(btn[4].pressed);
    if(m==17)assert(btn[0].pressed);
    ++tests;
 }
 for(int b=0;b<6;b++){
    PadFilter f;menuinput::Gate g;
    for(int fps:{20,30,60,120}){
        f={};g={};int count=0;
        for(int i=0;i<fps;++i){
            double now=double(i)/fps;bool held=now<.05||(now>=.1&&now<.15)||now>=.5;
            bool edge=f.take(now,held,held,b>=4,b==5);
            count+=g.take(now,held&&f.armed,edge,true,b);
        }
        assert(count==2);++tests;
    }
 }
 std::cout<<"PASS "<<tests<<" navigation, cross-device, repeat, pad bounce cases\n";
}
