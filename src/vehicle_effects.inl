// Menyoo DX12 v4.3.2, hook.rs (MIT, docs/Menyoo-LICENSE.txt).
bool rainbowBody=false, rainbowLights=false;
float massFactor=1;
struct Effects {
    Vehicle v{};
    int64_t paint=-1, fitted=-1;
    double next=0;
    uintptr_t inst=0;
    float original[8]{}, applied=1;
    bool lights=false;
    unsigned char channels[4]{};
    unsigned rgb[3]{};
} fx;
#if defined(_WIN32) && defined(_MSC_VER)
template<class T> T& cell(uintptr_t p){return *reinterpret_cast<T*>(p);}
bool mass(uintptr_t car,float factor){
    __try {
        if(car<65536 || !(factor>=.5f && factor<=10))return false;
        auto inst=cell<uintptr_t>(car+0x38);
        if(inst<65536 || (fx.inst && fx.inst!=inst))return false;
        auto arch=cell<uintptr_t>(inst+8);
        if(arch!=inst+0x1e0)return false;
        float* a=reinterpret_cast<float*>(arch+0x40);
        for(int i=0;i<8;i++)if(!std::isfinite(a[i]))return false;
        if(!(a[3]>1 && a[3]<1e8f && std::fabs(a[3]*a[7]-1)<.01f))return false;
        if(!fx.inst){
            std::copy_n(a,8,fx.original);
            fx.inst=inst;
        }
        auto col=cell<uintptr_t>(inst+0x20);
        float target=fx.original[3]*factor;
        if(col>=65536 && cell<uintptr_t>(col+8)==inst){
            float& m=cell<float>(col+0x28);
            float& inv=cell<float>(col+0x2c);
            if(m>1 && std::fabs(m*inv-1)<.01f && std::fabs(m-target)>.001f &&
               (std::fabs(m-a[3])<1 || std::fabs(m-fx.original[3]*fx.applied)<1 || std::fabs(m-fx.original[3])<1)){
                float ratio=target/m;
                for(int i=0;i<12;i++)if(i%4!=3){
                    cell<float>(col+0x30+i*4)/=ratio;
                    cell<float>(col+0x1b0+i*4)*=ratio;
                }
                inv=fx.original[7]/factor;
                m=target;
            }
        }
        if(a[3]!=target || fx.applied!=factor){
            for(int i=0;i<4;i++){
                a[i]=fx.original[i]*factor;
                a[i+4]=fx.original[i+4]/factor;
            }
        }
        fx.applied=factor;
        if(factor==1)fx.inst=0;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool neon(const vmods::Info& info,const unsigned* rgb){
    __try{
        auto b=uintptr_t(getGameBase());
        if(!b || info.vehicle<65536 || !info.ecs ||
           memcmp((void*)(b+0x4db7a10),"\x89\xc8\x25\x00\x00\x3e\x00\x3d",8) ||
           memcmp((void*)(b+0x4f56f90),"\x48\x83\xc1\x18\xba\x15\x00\x00",8) ||
           memcmp((void*)(b+0x4a9e430),"\x56\x57\x53\x48\x83\xec\x50\x48",8) ||
           memcmp((void*)(b+0x4aa19c0),"\x56\x57\x53\x48\x83\xec\x30\x48",8))return false;
        auto comp=reinterpret_cast<uintptr_t(*)(uint32_t)>(b+0x4db7a10)(info.ecs);
        auto handle=cell<uintptr_t>(info.vehicle+0x28);
        if(handle<65536 || comp<65536)return false;
        auto shader=reinterpret_cast<uintptr_t(*)(uintptr_t)>(b+0x4f56f90)(handle);
        if(shader<65536)return false;
        if(!fx.lights){
            if(!rgb)return true;
            for(int i=0;i<3;i++){
                float c=cell<float>(shader+0x154+i*4);
                if(!(c>=0 && c<=1.05f))return false;
                fx.rgb[i]=unsigned((std::min)(1.f,c)*255+.5f);
            }
            memcpy(fx.channels,(void*)(comp+0x280),4);
            fx.lights=true;
        }
        alignas(16) uint64_t ref[]={fx.v.a,fx.v.b};
        auto set=reinterpret_cast<void(*)(const uint64_t*,uint8_t,uint8_t,uint8_t,uint8_t)>(b+0x4a9e430);
        if(rgb)set(ref,1,1,1,1);
        auto color=rgb?rgb:fx.rgb;
        reinterpret_cast<void(*)(const uint64_t*,unsigned,unsigned,unsigned)>(b+0x4aa19c0)(ref,color[0],color[1],color[2]);
        if(!rgb){
            set(ref,fx.channels[0],fx.channels[1],fx.channels[2],fx.channels[3]);
            fx.lights=false;
        }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#else
bool mass(uintptr_t,float){return false;}
bool neon(const vmods::Info&,const unsigned*){return false;}
#endif
bool bodyColor(const unsigned* rgb){
    const auto current=readSlot(fx.v,kSlotPrimary);
    if(current<0 || !natives())return false;
    if(fx.fitted>=0 && current!=fx.fitted && current!=fx.paint && current!=0){
        // A different paint was applied manually. Do not overwrite it on exit.
        fx.paint=fx.fitted=-1;
        rainbowBody=false;
        return true;
    }
    if(!rgb && fx.paint<0)return true;
    if(fx.paint<0)fx.paint=current;
    auto item=uint32_t(fx.paint);
    if(rgb){
        auto p=paintFor(kSlotPrimary,rgb[0],rgb[1],rgb[2]);
        if(!p)return false;
        item=p->item;
    }
    if(current!=item){
        if(current)remove(fx.v,uint32_t(current));
        if(item)fit(fx.v,item);
        if(readSlot(fx.v,kSlotPrimary)!=item){
            if(rgb){
                fx.fitted=item;
                rainbowBody=false;
                if(readSlot(fx.v,kSlotPrimary)==0 && fx.paint>0)fit(fx.v,uint32_t(fx.paint));
                util::notify("Paint change failed. Restoring original paint.");
            }
            return false;
        }
    }
    fx.fitted=rgb?int64_t(item):-1;
    if(!rgb)fx.paint=-1;
    return true;
}
bool releaseEffects(){
    if(!game::exists(fx.v))return true;
    bool ok=fx.paint<0 || bodyColor(nullptr);
    if(fx.inst || fx.lights){
        vmods::Info old;
        if(!vmods::inspect(fx.v,&old))return false;
        if(fx.inst && !mass(old.vehicle,1))ok=false;
        if(fx.lights && !neon(old,nullptr))ok=false;
    }
    return ok;
}
void effectsTick(double now,Vehicle v){
    if(!rainbowBody && !rainbowLights && massFactor==1)v={};
    if(fx.v!=v){
        if(fx.v.valid())massFactor=1;
        if(!releaseEffects())return;
        fx=Effects{};
        fx.v=v;
    }
    if(!v.valid() || now<fx.next)return;
    fx.next=now+.125;
    unsigned rgb[3];
    for(int i=0;i<3;i++)rgb[i]=unsigned(127.5+127.5*std::cos(now*2-i*2.0943951));
    if(rainbowBody || fx.paint>=0)bodyColor(rainbowBody?rgb:nullptr);
    vmods::Info info;
    if(!vmods::inspect(v,&info))return;
    if((fx.inst || massFactor!=1) && !mass(info.vehicle,massFactor)){
        massFactor=1;
        util::notify("Vehicle mass unavailable");
    }
    if((rainbowLights || fx.lights) && !neon(info,rainbowLights?rgb:nullptr)){
        rainbowLights=false;
        util::notify("Vehicle neon unavailable");
    }
}
