/* Native call layout and 1.0.2.1 locations adapted from Says24/WainkScanner 1.1.0.
MIT License

Copyright (c) 2026 Says24

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
namespace incar {
struct Call { uint64_t* args; uint64_t* result; int32_t flags; };
using Handler = void (*)(Call*);
Handler phoneOriginal = nullptr, cameraOriginal = nullptr, vehicleOriginal = nullptr;
bool ready = false;
SRWLOCK gate = SRWLOCK_INIT;
uint64_t playerA = 0, playerB = 0, expires = 0;
// The UI object is registered by the game. Observe its viewfinder flag only.
// Shared nativeWatch dispatch in vehshop_shops.inl. ShopWatch owns both
// inner databinding functions; never compete for those entry points.
volatile LONG64 cameraObject = 0, cameraRef = 0;
volatile LONG visible = 0;
bool shopOpen = false; // script fiber only, from the existing ShopWatch poll
void registered(const uint64_t* args, int argc) {
    if (!args || argc < 2 || uint32_t(args[0]) != 0x944287B7u) return;
    uint64_t address = 0;
    if (args[1] && readMem(args[1], &address, 8) && address >= 0x10000) {
        InterlockedExchange(&visible, 0);
        InterlockedExchange64(&cameraRef, args[1]);
        InterlockedExchange64(&cameraObject, address);
    }
}
void unregistered(uint64_t, const uint64_t* args, int argc, const uint64_t*) {
    if (!args || argc < 1 || !args[0]) return;
    const auto ptr = InterlockedCompareExchange64(&cameraObject, 0, 0);
    if (!ptr) return;
    uint64_t address = 0;
    if (args[0] != uint64_t(InterlockedCompareExchange64(&cameraRef, 0, 0)) &&
        (!readMem(args[0], &address, 8) || address != uint64_t(ptr))) return;
    if (InterlockedCompareExchange64(&cameraObject, 0, ptr) == ptr)
        InterlockedExchange(&visible, 0);
}
void observeField(uint64_t field) {
    const auto ptr = static_cast<uint64_t>(InterlockedCompareExchange64(&cameraObject, 0, 0));
    uint8_t flag = 0;
    if (ptr && field == ptr + 0x30 && readMem(field, &flag, 1))
        InterlockedExchange(&visible, flag != 0);
}

// The original input stays untouched for taps, release and page changes.
// In shared and gamemodes, the phone eligibility query immediately precedes
// the player vehicle test. Camera checks can run in reverse order.
struct Pair { uint64_t a, b, tick; };
thread_local Pair pending{};
bool held = false;
LONG hits = 0;
volatile LONG enabled = 0;

constexpr uint32_t cameraAction = 0xBD38566Bu; // INPUT_PHONE_CAMERA

// Local 1.0.2.1 mapping 0x9C275D02 has a 0xFA hold interval. Never turn a
// tap into a pulse. Mirror only a continuing physical hold if the action
// was missing before fallback. Stop on release, app open or lost eligibility.
struct Hold {
    bool down = false, blocked = false, native = false, forwarding = false;
    uint64_t start = 0, last = 0, a = 0, b = 0;
    unsigned attempts = 0, accepted = 0, readback = 0;
    bool route(uint64_t now, bool eligible, bool up, bool view, uint64_t pa, uint64_t pb) {
        if (!up) {
            if (down) util::log("rating: Up released after %llu ms nativeCamera=%d sent=%u accepted=%u readback=%u view=%d",
                (unsigned long long)(now-start), int(native), attempts, accepted, readback, int(view));
            *this = {};
            return false;
        }
        if (!down) { down = true; start = last = now; a = pa; b = pb; }
        if (!eligible || view || a != pa || b != pb || now-last > 200) blocked = true;
        last = now;
        if (blocked) return false;
        const bool active = PAD::IS_CONTROL_PRESSED(0, cameraAction) != 0;
        if (forwarding) readback += active;
        else native |= active;
        if (now-start < 250 && !native) return false;
        if (!native) {
            PAD::ENABLE_CONTROL_ACTION(0, cameraAction, TRUE);
            if (!forwarding && PAD::IS_CONTROL_PRESSED(0, cameraAction)) native = true;
            if (!native) {
                forwarding = true;
                ++attempts;
                accepted += PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, cameraAction, 1.f) != 0;
                if (attempts==1) util::log("rating: real Up hold, camera fallback accepted=%u", accepted);
            }
        }
        return true;
    }
};
Hold input;
void update(uint64_t now, bool seated, bool up, uint64_t a, uint64_t b) {
    if (!ready) return;
    // Some builds register the camera but do not notify changes to this field.
    auto obj=uint64_t(InterlockedCompareExchange64(&cameraObject,0,0));
    if(seated && obj)observeField(obj+0x30);
    const bool view = InterlockedCompareExchange(&visible, 0, 0) != 0;
    seated = seated && !shopOpen;
    const bool intent = input.route(now, seated, up, view, a, b);
    static bool lastView = false;
    const bool changed = view != lastView;
    lastView = view;
    AcquireSRWLockExclusive(&gate);
    const bool pressed = seated && intent;
    const bool edge = held != pressed;
    const LONG seen = (edge || changed) ? InterlockedExchange(&hits, 0) : 0;
    held = pressed;
    playerA = a; playerB = b;
    expires = seated ? now + 200 : 0; // stale player guard if ticks stop
    InterlockedExchange(&enabled, seated ? 1 : 0);
    ReleaseSRWLockExclusive(&gate);
    if (edge || changed) util::log("rating: scan intent=%d viewfinder=%d registered=%d previous checks phone=%d paired=%d camera=%d reverse=%d",
        int(pressed), int(view), int(InterlockedCompareExchange64(&cameraObject,0,0)!=0),
        seen & 1, (seen >> 1) & 1, (seen >> 2) & 1, (seen >> 3) & 1);
}

void apply(Call* c, LONG kind) {
    const Pair prior = pending;
    pending = {};
    if (!InterlockedCompareExchange(&enabled, 0, 0) || !c || c->flags < 0 || !c->args || !c->result) return;
    const auto args = c->args;
    if (kind == 4 && (args[2] || args[3] || args[4] != 1)) return;
    AcquireSRWLockShared(&gate);
    const auto now = GetTickCount64();
    if (now < expires && (playerA || playerB) && args[0] == playerA && args[1] == playerB) {
        const bool viewing = InterlockedCompareExchange(&visible, 0, 0) != 0;
        const bool paired = prior.a == playerA && prior.b == playerB && now - prior.tick <= 4;
        if (kind == 1) {
            pending = {playerA, playerB, now};
            *c->result = 1;
            InterlockedOr(&hits, 1);
        } else if (kind == 2 && (held || viewing)) {
            *c->result = 1;
            InterlockedOr(&hits, 4);
        } else if (kind == 4 && (paired || held || viewing)) {
            *c->result = 0;
            InterlockedOr(&hits, paired ? 2 : 8);
        }
    }
    ReleaseSRWLockShared(&gate);
}
void phone(Call* c) { phoneOriginal(c); apply(c, 1); }
void camera(Call* c) { cameraOriginal(c); apply(c, 2); }
void vehicle(Call* c) { vehicleOriginal(c); apply(c, 4); }

// Only assist a confirmed open camera with an empty/self focus. The script
// still owns all discovery, distance, validity and page selection checks.
struct Ref {
    uint64_t a = 0, b = 0;
    bool valid() const { return a || b; }
    bool same(Ref other) const { return a == other.a && b == other.b; }
};
struct FocusState {
    Ref mine, candidate, selected;
    bool downAim=false;
    int player = -1;
    uint64_t expiry = 0, selectedAt = 0;
};
FocusState focusState{};
Handler focusOriginal = nullptr;
bool focusReady = false;
volatile LONG focusBits = 0;
bool writeFocus(uint64_t address, Ref value) {
    if (address < 0x10000 || address > 0x7FFFFFFFFFEFull) return false;
    __try { std::memcpy(reinterpret_cast<void*>(address), &value, sizeof value); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void focus(Call* c) {
    focusOriginal(c);
    if (!c || c->flags < 0 || !c->args || !c->result ||
        !InterlockedCompareExchange(&enabled,0,0)) return;
    const auto now = GetTickCount64();
    AcquireSRWLockShared(&gate);
    auto state = focusState;
    const bool aiming=held && now<expires && state.downAim && InterlockedCompareExchange64(&cameraObject,0,0);
    ReleaseSRWLockShared(&gate);
    if(!aiming&&!InterlockedCompareExchange(&visible,0,0))return;
    if (state.player < 0 || int(c->args[0]) != state.player || now >= state.expiry) return;
    const auto addr = c->args[1];
    Ref found{};
    if (*c->result && !readMem(addr, &found, sizeof found)) return;
    const bool missing = !found.valid() || found.same(state.mine);
    InterlockedOr(&focusBits, missing ? 1 : 2);
    if (missing) {
        // Keep a native external target. An empty line of sight can rate the occupied vehicle.
        const auto choice = state.downAim || !state.candidate.valid() ? state.mine : state.candidate;
        if (!choice.valid() || !writeFocus(addr, choice)) return;
        *c->result = 1;
        found = choice;
        if (found.same(state.mine)) InterlockedOr(&focusBits, 8);
        InterlockedOr(&focusBits, 4);
    }
    AcquireSRWLockExclusive(&gate);
    if (focusState.mine.same(state.mine) && focusState.player == state.player) {
        focusState.selected = found;
        focusState.selectedAt = now;
    }
    ReleaseSRWLockExclusive(&gate);
}
Ref selectedVehicle(uint64_t now) {
    AcquireSRWLockShared(&gate);
    const auto state = focusState;
    ReleaseSRWLockShared(&gate);
    return now-state.selectedAt < 250 ? state.selected : Ref{};
}
void install() {
    static bool tried = false;
    if (tried || getGameVersion() != KEROSENE_GAME_BUILD || !getGameBase()) return;
    tried = true;
    const auto hook = vhx::calls().hookInstall;
    HMODULE self = nullptr;
    if (!hook || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&phone), &self)) {
        util::log("rating: in-car scan unavailable (host)");
        return;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(getGameBase());
    auto attach = [&](uintptr_t offset, Handler detour, Handler& original) {
        static const unsigned char prefix[] = {0x56,0x57,0x48,0x83,0xEC,0x38,0x83,0x79,0x10,0x00,0x48,0x89,0xCE,0x78};
        return hook(self, reinterpret_cast<void*>(base + offset), reinterpret_cast<void*>(detour),
                    reinterpret_cast<void**>(&original), prefix, sizeof prefix) > 0;
    };
    const bool p = attach(0x04C12660, phone, phoneOriginal);
    const bool c = attach(0x04C126C0, camera, cameraOriginal);
    const bool v = attach(0x04BF5E90, vehicle, vehicleOriginal);
    ready = p && c && v;
    static const unsigned char focusPrefix[] = {0x56,0x57,0x48,0x83,0xec,0x28,0x83,0x79,0x10,0,0x48,0x89,0xce,0x78};
    focusReady = ready && hook(self,reinterpret_cast<void*>(base+0x04500AF0),
        reinterpret_cast<void*>(&focus),reinterpret_cast<void**>(&focusOriginal),focusPrefix,sizeof focusPrefix)>0;
    util::log("rating: camera focus hook=%d", int(focusReady));
    util::log("rating: in-car hooks phone=%d camera=%d vehicle=%d ready=%d", int(p), int(c), int(v), int(ready));
}
} // namespace incar
