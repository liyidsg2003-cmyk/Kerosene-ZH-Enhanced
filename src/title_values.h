#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
namespace titleValues {
using Word=uint32_t;
constexpr Word start=0x67e2000, end=start+48*1024*1024;
constexpr size_t limit=256;
inline bool allowed(Word slot){return slot>=start && slot<end && !(slot%4);}
// Permit an edit only when both the original and the replacement pass
// the same reference check. Otherwise the reverse operation could be refused.
inline bool reversiblePair(uint64_t pair,Word slot,Word next){
    if(!allowed(slot))return false;
    auto plausible=[](uint64_t v){return v>0xffffffffull && v<0x0000800000000000ull;};
    unsigned shift=(slot&4u)?32:0;
    uint64_t changed=(pair&~(0xffffffffull<<shift))|(uint64_t(next)<<shift);
    return !plausible(pair) && !plausible(changed);
}
inline double value(Word bits,bool decimal){
    if(!decimal)return double(int32_t(bits));
    float f;std::memcpy(&f,&bits,4);return double(f);
}
inline bool encode(const std::string& s,bool decimal,Word& bits){
    char* tail=nullptr;
    double x=std::strtod(s.c_str(),&tail);
    if(tail==s.c_str() || tail!=s.data()+s.size() || !std::isfinite(x))return false;
    if(decimal){
        if(std::fabs(x)>1.e12)return false;
        float f=float(x);
        std::memcpy(&bits,&f,4);
    }else{
        if(std::trunc(x)!=x || x<-2147483648. || x>2147483647.)return false;
        bits=Word(int32_t(x));
    }
    return true;
}
inline bool match(int filter,bool decimal,Word previous,Word now,Word target){
    auto n=value(now,decimal);
    if(!std::isfinite(n))return false;
    switch(filter){
    case 0:return decimal?std::fabs(n-value(target,true))<=.0001:n==value(target,false);
    case 1:return previous!=now;
    case 2:return previous==now;
    case 3:return n>value(previous,decimal);
    case 4:return n<value(previous,decimal);
    default:return false;
    }
}
}
