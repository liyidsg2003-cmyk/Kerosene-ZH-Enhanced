#include <cmath>
// Menyoo DX12 v4.3.2's local stamina delta rule, applied through Kerosene's existing SafetyHook.
namespace localGuard {
static std::atomic<uintptr_t> owner{0};
static SafetyHookMid guard;
static std::atomic<unsigned> hits{0};
static void delta(SafetyHookContext& v) {
    if (v.rcx && owner.load()==v.rcx && v.xmm1.f32[0]<0.f && std::isfinite(v.xmm1.f32[0])) {
        v.xmm1.f32[0]=0.f;
        ++hits;
    }
}
static void stop() { owner=0; guard.reset(); }
static bool matches(uintptr_t b) {
    __try {
        return !memcmp((void*)(b+0x1971180),"\x41\x56\x56\x57\x53\x48\x83\xec\x58\xc5\xf8\x29\x7c\x24\x40",15)
            && !memcmp((void*)(b+0x50dbe50),"\x89\xc8\x25\x00\x00\x3e\x00\x3d\x00\x00\x06\x00",12);
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static uintptr_t current(uintptr_t b) {
    __try {
        auto p=*reinterpret_cast<uintptr_t*>(b+0xab56e38);
        if (p<0x10000) return 0;
        auto id=*reinterpret_cast<uint32_t*>(p+0x9c);
        auto get=reinterpret_cast<uintptr_t(*)(uint32_t)>(b+0x50dbe50);
        auto c=get(id);
        return c>0x10000 && ((*reinterpret_cast<uintptr_t*>(c+8)&~uintptr_t(15))==p) ? c : 0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
void track(bool active) {
    static bool tried=false,reported=false;
    if (!active) { if (tried) owner=0; return; }
    auto b=uintptr_t(getGameBase());
    if (!tried && b) {
        tried=true;
        if (getGameVersion()==KEROSENE_GAME_BUILD && matches(b) && util::onPluginUnload(stop))
            guard=safetyhook::create_mid(b+0x1971180,delta);
        util::log("local stamina: guard=%d",int(bool(guard)));
    }
    owner=(guard && b)?current(b):0;
    if (hits.load() && !reported) { reported=true; util::log("local stamina: player depletion blocked"); }
}
}
