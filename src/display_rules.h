#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace displayRules {
inline int hdrGain(int nits,int white){
    if(nits<100 || nits>400 || white<80 || white>1000)return 100;
    return int(std::clamp(std::pow(double(nits)/white,1./2.2)*100.+.5,30.,100.));
}
inline uint32_t tint(uint32_t color,int brightness){
    if(brightness==100)return color;
    uint32_t out=color&255u;
    for(int bit=8;bit<=24;bit+=8){
        int c=int((color>>bit)&255u);
        out|=uint32_t(std::clamp((c*brightness+50)/100,0,255))<<bit;
    }
    return out;
}
inline unsigned delayMs(double elapsed,int fps){
    if(fps<20 || fps>240 || !(elapsed>=0))return 0;
    return unsigned(std::clamp((1./fps-elapsed)*1000.+.5,0.,50.));
}
}
