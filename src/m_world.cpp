// Adapted from Menyoo DX12 v4.3.2 (MIT, see docs/Menyoo-LICENSE.txt).
// Xbox 1.0.2.1 only. No retained entity pointers and no edits to game files.
#include "kerosene.h"
#include "version.h"
#include <cstring>
namespace mport {
#if defined(_MSC_VER) && defined(_WIN32)
namespace {
using Addr=uintptr_t;
Addr image() {
    return getGameVersion()==KEROSENE_GAME_BUILD ? Addr(getGameBase()) : 0;
}
template<class T> T read(Addr p){return *reinterpret_cast<const T*>(p);}
bool valid(Addr p){return p>=0x10000 && p<0x7fffffff0000ull;}
struct alignas(16) Matrix {
    float axes[3][4];
    uint32_t packed[4];
};
static_assert(sizeof(Matrix)==64);
Addr resolve(Addr base,Entity e){
    constexpr unsigned char signature[]={0x56,0x48,0x83,0xec,0x20,0xe8,0x96,0xcc,0xc7,0xff,0x48,0x85,0xc0};
    if(!base || memcmp((void*)(base+0x7ba630),signature,sizeof signature))return 0;
    alignas(16) uint64_t ref[2]={e.a,e.b};
    return reinterpret_cast<Addr(*)(const uint64_t*)>(base+0x7ba630)(ref);
}
float norm(const float* a){return std::sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]);}
bool setScale(Addr base,Entity e,float factor) {
    __try {
        const Addr obj=resolve(base,e);
        if(!valid(obj)) return false;
        const Addr vtable=read<Addr>(obj);
        if(vtable<base || vtable>=base+0xb06d000-0x178) return false;
        const Addr fn=read<Addr>(vtable+0x170);
        if(fn<base+0x1000 || fn>=base+0x6400000) return false;
        Matrix m=read<Matrix>(obj+0x40);
        bool change=false;
        for(int axis=0;axis<3;axis++) {
            const float old=norm(m.axes[axis]);
            if(!(old>.01f && old<25.f))return false;
            if(std::fabs(old-factor)>.002f) change=true;
            for(int i=0;i<3;++i) m.axes[axis][i]*=factor/old;
        }
        if(!change)return true;
        reinterpret_cast<void(*)(Addr,const Matrix*,uint8_t,uint8_t,uint8_t)>(fn)(obj,&m,1,1,1);
        const Matrix result=read<Matrix>(obj+0x40);
        for(int i=0;i<3;++i) if(!(std::fabs(norm(result.axes[i])-factor)<.01f))return false;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
}
bool registerCar(Ped p,Vehicle v){
    struct Request{
        uint32_t owner,car,padding;
        uint8_t type,unused;
        uint16_t active;
        uint8_t flag,pad[3];
    };
    static_assert(sizeof(Request)==20);
    __try{
        Addr b=image();
        if(!b || memcmp((void*)(b+0x18175e0),"\x41\x57\x41\x56\x41\x55\x41\x54\x56\x57",10))return false;
        auto ped=resolve(b,p),vehicle=resolve(b,v);
        if(!valid(ped) || !valid(vehicle))return false;
        Request req{read<uint32_t>(ped+0x9c),read<uint32_t>(vehicle+0x9c),0,64,0,1,1,{}};
        if(!req.owner || !req.car || req.owner==req.car)return false;
        reinterpret_cast<void(*)(const Request*)>(b+0x18175e0)(&req);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool gait(Ped p,uint32_t* current,uint32_t desired){
    __try{
        Addr b=image();
        if(!b || memcmp((void*)(b+0x4d9f7c0),"\x89\xc8\x25\x00\x00\x3e\x00\x3d",8) ||
           memcmp((void*)(b+0x4f8bc0),"\x48\x8b\x05\x61\xd1\x8c\x09\x41",8) ||
           memcmp((void*)(b+0x87b130),"\x56\x57\x48\x83\xec\x28\x80\xb9",8))return false;
        auto ped=resolve(b,p);
        if(!valid(ped))return false;
        auto id=read<uint32_t>(ped+0x9c);
        if(!id)return false;
        auto comp=reinterpret_cast<Addr(*)(uint32_t)>(b+0x4d9f7c0)(id);
        if(!valid(comp))return false;
        auto& hash=*reinterpret_cast<uint32_t*>(comp+0x2120);
        auto lookup=reinterpret_cast<Addr(*)(uint32_t)>(b+0x4f8bc0);
        if(!hash || !valid(lookup(hash)))return false;
        if(current)*current=hash;
        if(!desired || desired==hash)return true;
        if(!valid(lookup(desired)))return false;
        auto ctrl=comp+0x1fd0;
        auto& dirty=*reinterpret_cast<uint8_t*>(ctrl+0x43f9);
        if(dirty>1)return false;
        dirty=0;
        hash=desired;
        reinterpret_cast<void(*)(Addr)>(b+0x87b130)(ctrl);
        return hash==desired;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool scale(Entity e,float factor){
    return factor>=.35f && factor<=3.f && game::exists(e) && e!=game::me() && e!=game::vehicle() &&
           setScale(image(),e,factor);
}
bool nearestPoint(Vector3 pos,Vector3* dest){
    const Addr base=image();
    if(!base)return false;
    __try {
        const Addr pool=read<Addr>(base+0x7bc6828);
        if(!valid(pool))return false;
        const Addr data=read<Addr>(pool), flags=read<Addr>(pool+0x28);
        const auto stride=read<uint32_t>(pool+8), count=read<uint32_t>(pool+12), mask=read<uint32_t>(pool+0x30);
        if(!valid(data)||!valid(flags)||stride<0xc2||stride>4096||count>16384)return false;
        float best=15000.f;
        bool found=false;
        for(uint32_t i=0;i<count;++i) {
            const auto bits=read<uint32_t>(flags+i*4);
            if(!bits || (bits&mask)!=mask) continue;
            const Addr b=data+i*stride;
            if(read<uint8_t>(b+0xc1)<=3 || (read<uint16_t>(b+0xb0)&0x400)) continue;
            const float x=read<float>(b+32),y=read<float>(b+36),z=read<float>(b+40);
            if(!(std::fabs(x)<20000 && std::fabs(y)<20000 && std::fabs(z)<20000) || (std::fabs(x)<=1 && std::fabs(y)<=1))continue;
            const float d=std::hypot(x-pos.x,y-pos.y);
            if(d<25 || d>best)continue;
            best=d;dest->x=x;dest->y=y;dest->z=z;found=true;
        }
        return found;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool water(float height,int state) {
    const Addr base=image();
    if(!base || !(height>=-50 && height<=120) || state < -1 || state>12)return false;
    constexpr unsigned char h[]={0xc5,0xfa,0x11,0x05,0xac,0xb9,0xe7,0x05,0xc3};
    constexpr unsigned char w[]={0x8d,0x41,0x01,0x83,0xf8,0x0d,0x77,0x05,0xe9,0xa3,0x01,0xb8,0xfd,0xc3};
    __try {
        if(memcmp((void*)(base+0x4aa1d90),h,sizeof h) || memcmp((void*)(base+0x4aa5b40),w,sizeof w))return false;
        reinterpret_cast<void(*)(int)>(base+0x4aa5b40)(state);
        reinterpret_cast<void(*)(float)>(base+0x4aa1d90)(height);
        return read<float>(base+0xa91d744)==height;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#else
bool registerCar(Ped,Vehicle){return false;}
bool gait(Ped,uint32_t*,uint32_t){return false;}
bool water(float,int){return false;}
bool scale(Entity,float){return false;}
bool nearestPoint(Vector3,Vector3*){return false;}
#endif
}
