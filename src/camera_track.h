#pragma once
#include <cmath>
#include <vector>
namespace track {
struct Key {float x,y,z,pitch,yaw,roll,fov;};
inline float angle(float a,float b,float t){return a+std::remainder(b-a,360.f)*t;}
inline Key sample(const Key& a,const Key& b,float t) {
    const float s=t*t*(3.f-2.f*t);
    auto blend=[s](float x,float y){return x+s*(y-x);};
    return {blend(a.x,b.x),blend(a.y,b.y),blend(a.z,b.z),blend(a.pitch,b.pitch),
            angle(a.yaw,b.yaw,s),angle(a.roll,b.roll,s),blend(a.fov,b.fov)};
}
struct Path {
    std::vector<Key> keys;
    float pos=0, seconds=3;
    bool loop=false, running=false;
    bool start(){pos=0;return running=keys.size()>=2;}
    bool step(float dt, Key& k){
        if(!running || keys.size()<2 || !(seconds>0) || !std::isfinite(dt)) return false;
        if(dt>0) pos+=dt/seconds;
        const size_t n=keys.size();
        if(loop) pos=std::fmod(pos,float(n));
        else if(pos>=float(n-1)){ k=keys.back();running=false;return true; }
        const size_t i=size_t(pos);
        k=sample(keys[i],keys[(i+1)%n],pos-float(i));
        return true;
    }
};
}
