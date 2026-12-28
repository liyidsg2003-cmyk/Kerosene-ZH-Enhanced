// Menyoo DX12 v4.3.2, hook.rs. See docs/Menyoo-LICENSE.txt.
// Touch only transient picture data. Leave timecycle updates and renderer code intact.
namespace picture {
// Verified against the timecycle variable table in the 1.0.2.1 executable, indices 213, 741, 667, 668.
struct PictureHold {uint32_t id;float value;bool held=false;};
PictureHold bounce{0x6632ece0,0},vignette{0xc51c8494,0},aperture{0xf2b13f14,128},focal{0xb444a1c8,1};
bool noVignette=false,deepFocus=false,emp=false;
bool request(PictureHold& h,bool enable){
    if(enable==h.held)return true;
    if(!vhx::ready(vhx::Feature::PictureValues))return false;
    if(enable){
        float sample=0;
        if(!vhx::calls().timecycleVarGet(h.id,&sample) || !std::isfinite(sample) ||
           !vhx::calls().timecycleVarSet(h.id,h.value))return false;
    }else vhx::calls().timecycleVarClear(h.id);
    h.held=enable;
    return true;
}
void updatePicture(){
    bool ok=true;
    if(!request(bounce,emp)){emp=false;ok=false;}
    if(!request(vignette,noVignette)){noVignette=false;ok=false;}
    if(!request(aperture,deepFocus) || !request(focal,deepFocus)){
        deepFocus=false;request(aperture,false);request(focal,false);ok=false;
    }
    if(!ok)util::notify("Picture controls unavailable on this build");
}
bool sky=false,flare=false,blackout=false,dark=false;
float rgb[]={.4f,.65f,1.f},lod=1;
template<class T> struct Override {
    T old{},last{};
    bool held=false;
    void apply(uintptr_t p,T value,bool active){
        if(!held && !active)return;
        auto& field=*reinterpret_cast<volatile T*>(p);
        const T current=field;
        if(active){
            if(!held || current!=last)old=current;
            field=value;
            last=value;
        }else if(current==last)field=old;
        held=active;
    }
};
Override<float> colors[2][8][3], intensity;
Override<uint8_t> rays[2];
bool dirty=false,lodHeld=false;
bool apply(){
#if defined(_WIN32) && defined(_MSC_VER)
    __try{
        auto b=uintptr_t(getGameBase());
        if(!b || getGameVersion()!=KEROSENE_GAME_BUILD ||
           memcmp((void*)(b+0x494cb3),"\xe8\x08\x4d\xe1\x04\x66\x89\x35",8) ||
           memcmp((void*)(b+0x3e57bb0),"\xc5\xfa\x11\x05\x4c\x66\x30\x06",8))return false;
        if((lodHeld || lod!=1) && lod>=.1f && lod<=3.f)
            reinterpret_cast<void(*)(float)>(b+0x3e57bb0)(lod);
        lodHeld=lod!=1;
        constexpr int offsets[]={0x62c,0x644,0x6c4,0x6d0,0x6dc,0x708,0x718,0x74c};
        constexpr float mul[]={.96f,.62f,1.15f,1.15f,1.15f,.48f,.64f,.88f};
        constexpr float bias[]={0,.18f,.30f,.30f,.30f,0,0,.22f};
        for(int k=0;k<2;k++)for(int i=0;i<8;i++)for(int j=0;j<3;j++){
            auto p=b+(k?0xab4a400:0xab48d40)+offsets[i]+4*j;
            colors[k][i][j].apply(p,bias[i]+mul[i]*rgb[j],sky);
        }
        rays[0].apply(b+0x7b94590,0,flare);
        rays[1].apply(b+0x7b95535,0,flare);
        intensity.apply(b+0x7b945e4,0,flare);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
#else
    return false;
#endif
}
void tick(){
    if(blackout || dark){
        if(game::nativeOk(0x953D811632D7B1D0ull)){
            GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(blackout);
            dark=blackout;
        }else{
            blackout=false;
            util::notify("Picture controls unavailable on this build");
        }
    }
    if(!sky && !flare && lod==1 && !lodHeld && !dirty)return;
    dirty=true;
    if(apply())dirty=sky || flare;
    else{
        if(sky || flare || lod!=1)util::notify("Picture controls unavailable on this build");
        sky=flare=false;lod=1;
    }
}
void clear(){
    emp=noVignette=deepFocus=false;
    updatePicture();
    sky=flare=blackout=false;
    lod=1;
    tick();
}
void preset(float r,float g,float b){
    rgb[0]=r;rgb[1]=g;rgb[2]=b;sky=true;
}
int menu(){
    int id=ui::create("Sky & Rendering","world_picture");
    ui::get(id)
        .toggle("Custom Sky",&sky,"Tint daylight, night sky and moon.").noSave()
        .real("Sky Red",rgb,0,1.5f,.05f,"%.2f","Tint daylight, night sky and moon.")
        .real("Sky Green",rgb+1,0,1.5f,.05f,"%.2f","Tint daylight, night sky and moon.")
        .real("Sky Blue",rgb+2,0,1.5f,.05f,"%.2f","Tint daylight, night sky and moon.")
        .action("Amber Sky","Tint daylight, night sky and moon.",[]{preset(1.3f,.55f,.14f);})
        .action("Azure Sky","Tint daylight, night sky and moon.",[]{preset(.22f,.65f,1.25f);})
        .action("Violet Sky","Tint daylight, night sky and moon.",[]{preset(.75f,.24f,1.f);})
        .real("Draw Distance Multiplier",&lod,.1f,3.f,.1f,"%.1fx","Higher distances increase GPU load.").noSave()
        .toggle("Disable Lens Flare",&flare,"Hide the sun starburst.").noSave()
        .toggle("EMP Blackout",&emp,"Reduce ambient bounce lighting to zero.",updatePicture).noSave()
        .toggle("Disable Vignette",&noVignette,"Remove timecycle edge darkening.",updatePicture).noSave()
        .toggle("Deep Focus",&deepFocus,"Minimize depth-of-field blur via aperture and focal length.",updatePicture).noSave()
        .toggle("Distant Blackout",&blackout,"Switch off distant artificial lights.").noSave()
        .action("Restore Sky & Rendering","Release all overrides on this page.",clear);
    return id;
}
}
