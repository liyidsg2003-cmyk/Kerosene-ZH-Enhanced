#include <windows.h>
#include <cstdint>
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include "version.h"
namespace util { void log(const char*, ...) {} }
auto getGameVersion() { return KEROSENE_GAME_BUILD; }
void* getGameBase() { return nullptr; }
namespace vhx {
struct Host { int (*hookInstall)(HMODULE,void*,void*,void**,const void*,int); };
Host calls() { return {}; }
}
#include <cstring>
static uint64_t clockMs = 500;
#define GetTickCount64() clockMs
bool readMem(uint64_t ptr, void* out, size_t len) {
    std::memcpy(out, reinterpret_cast<void*>(ptr), len);
    return true;
}
namespace PAD {
int enables = 0, writes = 0;
bool active = false;
BOOL SET_CONTROL_VALUE_NEXT_FRAME(int group, uint32_t action, float value) {
    assert(group==0 && action==0xBD38566Bu && value==1.f);
    ++writes;
    return TRUE;
}
BOOL IS_CONTROL_PRESSED(int group, uint32_t action) {
    assert(group==0 && (action==0xBD38566Bu || action==0x4CF871D0u));
    return active;
}
void ENABLE_CONTROL_ACTION(int group, uint32_t action, BOOL value) {
    assert(group==0 && action==0xBD38566Bu && value);
    ++enables;
}
}
#include "incar_scan.inl"
#undef GetTickCount64

int main() {
    using namespace incar;
    uint64_t args[]={9,8,0,0,1}, out=0;
    Call c{args,&out,0};
    phoneOriginal=cameraOriginal=[](Call* x){*x->result=0;};
    vehicleOriginal=[](Call* x){*x->result=1;};
    auto tick=[](bool seat, bool up){update(clockMs,seat,up,9,8);};
    tick(true,true); phone(&c); assert(out==0);
    assert(!PAD::enables);
    ready=true;
    tick(false,true); assert(!PAD::enables);
    shopOpen=true; tick(true,true); assert(!PAD::enables);
    shopOpen=false;
    tick(true,false);assert(!PAD::enables);
    for (int duration: {140,187,249}) {
        tick(true,true); clockMs+=100;tick(true,true);
        clockMs+=duration-100;tick(true,true); tick(true,false);
        assert(!PAD::enables && !PAD::writes);
    }
    auto hold = [&](){tick(true,true);clockMs+=150;tick(true,true);clockMs+=100;tick(true,true);};
    PAD::active=true;hold();tick(true,false);PAD::active=false;
    assert(!PAD::writes); // game already received camera
    tick(false,true);hold();tick(true,false);
    assert(!PAD::writes); // key carried out of menu or from on foot
    tick(true,true);clockMs+=400;tick(true,true);tick(true,false);
    assert(!PAD::writes); // no delayed activation across a pause
    hold();assert(PAD::writes==1 && PAD::enables==1);
    tick(true,false);assert(PAD::writes==1);
    for(int duration: {3782,1781,1469,4328}) {
        int old=PAD::writes;
        for(int ms=0;ms<duration;ms+=33){tick(true,true);clockMs+=33;}
        assert(PAD::writes>old);
        old=PAD::writes;tick(true,false);assert(PAD::writes==old);
    }
    vehicle(&c); assert(out==1);
    camera(&c); assert(out==0);
    phone(&c); assert(out==1);
    vehicle(&c); assert(out==0);
    vehicle(&c); assert(out==1);
    phone(&c); clockMs+=5; vehicle(&c); assert(out==1);
    hold();
    vehicle(&c); assert(out==0);
    camera(&c); assert(out==1);
    args[4]=0; vehicle(&c); assert(out==1);
    args[4]=1; args[1]=7; phone(&c); assert(out==0);
    vehicle(&c); assert(out==1);
    args[1]=8; c.flags=-1; camera(&c); assert(out==0);
    c.flags=0;
    for(int i=0;i<100;++i){clockMs+=20;tick(true,true);}
    camera(&c); assert(out==1);
    tick(true,false); vehicle(&c); assert(out==1);
    unsigned char object[64]{};
    uint64_t addr=reinterpret_cast<uint64_t>(object);
    uint64_t db[]={0x37A25411u, reinterpret_cast<uint64_t>(&addr)};
    registered(db,2); assert(!cameraObject);
    db[0]=0x944287B7u;
    registered(db,1);assert(!cameraObject);
    registered(db,2);assert(uint64_t(cameraObject)==addr);
    object[48]=1;
    tick(true,false);assert(visible);
    object[48]=0;tick(true,false);assert(!visible);
    object[48]=1;
    observeField(addr+47);assert(!visible);
    observeField(addr+48);assert(visible);
    Ref value{};
    uint64_t focusArgs[]={0,reinterpret_cast<uint64_t>(&value)}, valid=0;
    Call check{focusArgs,&valid,0};
    focusOriginal=[](Call*){};
    focusState.player=0;
    focusState.mine={12,34};
    focusState.candidate={45,67};
    focusState.expiry=clockMs+120;
    focus(&check);
    assert(valid==1 && value.same({45,67}) && selectedVehicle(clockMs).same(value));
    value={23,89}; focus(&check);assert(value.same({23,89}));
    value={12,34}; focus(&check);assert(value.same({45,67}));
    focusState.candidate={}; valid=0;value={};focus(&check);
    assert(valid && value.same({12,34}) && selectedVehicle(clockMs).same(value));
    value={23,89};focus(&check);assert(value.same({23,89}));
    focusState.candidate={12,34};valid=0;focus(&check);assert(valid && value.same({12,34}));
    focusState.candidate={45,67};
    value={12,34};focusArgs[0]=1;focus(&check);assert(value.same({12,34}));
    focusArgs[0]=0;focusState.expiry=clockMs;focus(&check);assert(value.same({12,34}));
    assert(!selectedVehicle(clockMs+250).valid());
    object[48]=0;observeField(addr+48);
    focusState.downAim=true;held=true;expires=clockMs+180;focusState.expiry=clockMs+120;
    valid=0;value={};focus(&check);assert(valid&&value.same({12,34}));
    value={55,66};focus(&check);assert(value.same({55,66}));
    held=false;valid=0;focus(&check);assert(!valid);
    value={12,34};valid=1;focusState.downAim=false;object[48]=1;observeField(addr+48);
    int priorEnables=PAD::enables;
    tick(true,true); tick(true,false); assert(PAD::enables==priorEnables);
    vehicle(&c);assert(out==0);
    camera(&c);assert(out==1);
    object[48]=0;observeField(addr+48);
    vehicle(&c);assert(out==1);
    focusState.expiry=clockMs+120;focus(&check);assert(value.same({12,34}));
    object[48]=1;observeField(addr+48);
    tick(false,false);phone(&c);assert(out==0);
    vehicle(&c);assert(out==1);
    uint64_t other=addr+8, ref=reinterpret_cast<uint64_t>(&other);
    unregistered(0,&ref,1,nullptr);assert(visible);
    addr=0;
    unregistered(0,db+1,1,nullptr);assert(!visible && !cameraObject);
    tick(true,true);clockMs+=201;vehicle(&c);assert(out==1);
    puts("incar_scan OK: eligibility, pairing, hold, release, viewfinder, seat, expiry");
}
