// Kerosene - Mod Shop vehicle rating page (vehshop_stats.inl).
// Included by vehshop.cpp inside namespace vshop { namespace { ... } } after vehshop_rework.inl.
// Reads the game's own six-float vehicle rating query (0xC2CD1FDE5F355294) for asphalt and off-road,
// shows the five 0-10 bars and the two 0-1000 ratings, and can send the game's vehicle-scan control.
#include "vehratings.h"

namespace rework {

int g_statsPage = -1;

// ---- on-screen rating overlay (A1): shown only while the Vehicle page is open, on by default ----
// Settings are saved in settings.ini. Kept to plain flags so the HUD can be toggled from the rating page
// (which is opened from the Vehicle page, or from Mod Shop > Performance).
bool g_ratingHud = true;      // on by default
bool g_ratingAvoidSpeedo = true;   // move up above the Speedometer
bool g_ratingAvoidTacho = true;    // move up above the Drivetrain tachometer
bool g_ratingCompact = false;      // compact layout: overall/road/offroad only
bool g_ratingAutoScan = true;      // opening the Vehicle page sends the game's scan key once
bool g_ratingHudLoaded = false;
std::wstring ratingIniPath() { return util::dataDir() + L"settings.ini"; }
void saveRatingHud() {
    util::Ini ini; ini.load(ratingIniPath());
    ini.seti("vrating_hud", g_ratingHud);
    ini.seti("vrating_avoid_speedo", g_ratingAvoidSpeedo);
    ini.seti("vrating_avoid_tacho", g_ratingAvoidTacho);
    ini.seti("vrating_compact", g_ratingCompact);
    ini.seti("vrating_autoscan", g_ratingAutoScan);
    ini.save(ratingIniPath(), nullptr);
}
void loadRatingHud() {
    if (g_ratingHudLoaded) return;
    g_ratingHudLoaded = true;
    util::Ini ini;
    if (ini.load(ratingIniPath())) {
        g_ratingHud = ini.geti("vrating_hud", g_ratingHud) != 0;
        g_ratingAvoidSpeedo = ini.geti("vrating_avoid_speedo", g_ratingAvoidSpeedo) != 0;
        g_ratingAvoidTacho = ini.geti("vrating_avoid_tacho", g_ratingAvoidTacho) != 0;
        g_ratingCompact = ini.geti("vrating_compact", g_ratingCompact) != 0;
        g_ratingAutoScan = ini.geti("vrating_autoscan", g_ratingAutoScan) != 0;
    }
}
bool ratingHudOnImpl() { loadRatingHud(); return g_ratingHud; }

// ---- live (current, parts fitted) rating from the game's own stats panel -------------------------------
// 0xC2CD1FDE5F355294 gives the stock ratings from the game files (per model, never changed by parts).
// The game's own panel (hood check, WAiNK scan, Pay 'n' Spray) shows the car as it is now. Those numbers are
// read here through the two inner engine functions WAiNK Scanner hooks (build 1.0.2.1). Nothing is overridden:
// the hooks call the game's own code first and only copy values out.
//   0x03758AE0  HUD::_CREATE_LOCALIZED_TEXT             (0x00E253A3 "Racing Class", 0xD22A124D "~1~" boxed ints)
//   0x01517F10  UIEVENTS::_EVENTS_UI_NOTIFY_FIELD_CHANGED (field address)
namespace livecap {

struct StatBar {
    uint64_t header; uint32_t labelHash; float delta; float value; float minVal; float maxVal;
    float baseVal; float targetVal; uint8_t showBar; uint8_t showPot; uint8_t pad26[2];
    float potential; int32_t compState; uint8_t f30; uint8_t f31; uint8_t pad32[6];
};
static_assert(offsetof(StatBar, labelHash) == 0x08, "StatBar.labelHash");
static_assert(offsetof(StatBar, value) == 0x10, "StatBar.value");
static_assert(offsetof(StatBar, baseVal) == 0x1C, "StatBar.baseVal");
static_assert(offsetof(StatBar, targetVal) == 0x20, "StatBar.targetVal");
static_assert(offsetof(StatBar, compState) == 0x2C, "StatBar.compState");

struct RacingClass {
    uint64_t header; uint64_t pad08; uint64_t labelLoc; uint64_t primaryValLoc; int32_t primaryIcon;
    uint8_t primaryPotState; uint8_t pad25[3]; uint32_t primaryCompType; uint32_t pad2C;
    uint64_t primaryDeltaLoc; uint8_t secondaryVis; uint8_t pad39[7]; uint64_t secondaryValLoc;
    int32_t secondaryIcon; uint8_t secondaryPotState; uint8_t pad4D[3];
    uint32_t secondaryCompType; uint32_t pad54; uint64_t secondaryDeltaLoc;
};
static_assert(offsetof(RacingClass, labelLoc) == 0x10, "RacingClass.labelLoc");
static_assert(offsetof(RacingClass, primaryValLoc) == 0x18, "RacingClass.primaryValLoc");
static_assert(offsetof(RacingClass, primaryIcon) == 0x20, "RacingClass.primaryIcon");
static_assert(offsetof(RacingClass, secondaryValLoc) == 0x40, "RacingClass.secondaryValLoc");

constexpr uint64_t kCreateTextRva = 0x03758AE0ull;
constexpr uint64_t kNotifyFieldRva = 0x01517F10ull;
constexpr uint32_t kLabelRacingClass = 0x00E253A3u;
constexpr uint32_t kLabelNumFormat = 0xD22A124Du;

int statIndex(uint32_t labelHash) {
    switch (labelHash) {
    case 0x0968799Fu: return 0;  // speed
    case 0x87FA1F00u: return 1;  // acceleration
    case 0x2094CFECu: return 2;  // asphalt handling
    case 0x9701E5DCu: return 3;  // off-road handling
    case 0x11122C71u: return 4;  // strength
    default: return -1;
    }
}
bool validBar(const StatBar& b) {
    return std::isfinite(b.minVal) && std::isfinite(b.maxVal) && std::isfinite(b.value) &&
           std::isfinite(b.baseVal) && std::isfinite(b.targetVal) && b.minVal == 0.0f && b.maxVal == 10.0f &&
           b.value >= 0.0f && b.value <= 10.05f;
}
bool readable(uint64_t addr, size_t n) {
    return addr >= 0x10000ull && addr <= 0x00007FFFFFFFFFFFull - n && (addr % 4ull) == 0;
}
bool readMem(uint64_t addr, void* out, size_t n) {
    if (!out || !n || addr < 0x10000ull || addr > 0x00007FFFFFFFFFFFull - n) return false;
#if defined(_WIN32) && defined(_MSC_VER)
    __try { std::memcpy(out, reinterpret_cast<const void*>(addr), n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
#else
    return false;
#endif
}
// The native integer text argument: argsArray[+0x08] length, [+0x10] stride 8, [+0x28] boxed int32 of type 0x8000000B.
bool boxedInt(uint64_t argsArray, int32_t& out) {
    if (!argsArray) return false;
    uint32_t len = 0, stride = 0; uint64_t elem0 = 0;
    if (!readMem(argsArray + 0x08, &len, 4) || len < 1 || len > 9) return false;
    if (!readMem(argsArray + 0x10, &stride, 4) || stride != 8) return false;
    if (!readMem(argsArray + 0x28, &elem0, 8) || !readable(elem0, 0x10)) return false;
    uint64_t typeInfo = 0; uint32_t typeId = 0;
    if (!readMem(elem0, &typeInfo, 8) || !readable(typeInfo, 0x20)) return false;
    if (!readMem(typeInfo + 0x1C, &typeId, 4) || typeId != 0x8000000Bu) return false;
    int32_t v = 0;
    if (!readMem(elem0 + 0x08, &v, 4)) return false;
    out = v;
    return true;
}

struct Snapshot { bool valid = false; float bars[5] = {}; int road = 0, offroad = 0; ULONGLONG tick = 0; uint64_t model = 0; };
SRWLOCK g_lock = SRWLOCK_INIT;
float g_bars[5] = {};
Snapshot g_snap{};
bool g_newCapture = false;
bool g_hookOk = false;
int g_hookAttempts = 0;

// ---- WAiNK Scanner bridge (VISE plugin, optional) -------------------------------
// WAiNK hooks the same two inner engine functions; a second hookInstall on them is refused and would
// leave one of the two without data. So when WAiNK is loaded we do not hook them: its plugin emits
// ws:panel:live_stats (road, offroad, five bars) on the ViceHook event bus and its in-car check is
// armed by ws:incar:intent. Both are wired here. Without WAiNK our own hooks above are used.
using WainkEventFn = void (*)(const char*, const char*, void*);
using WainkSubscribeFn = int (*)(HMODULE, const char*, WainkEventFn, void*);
using WainkEmitFn = BOOL (*)(const char*, const char*);
WainkSubscribeFn g_evSub = nullptr;
WainkEmitFn g_evEmit = nullptr;
int g_evLive = 0, g_evReady = 0;
bool g_eventsTried = false;
bool g_wainkReady = false;
int g_tickCount = 0;

void onWainkLive(const char*, const char* text, void*) {
    if (!text) return;
    json::Value v;
    if (!json::parse(text, &v)) return;
    const auto& bars = v.list("bars");
    if (bars.size() != 5) return;
    Snapshot snap{};
    for (int i = 0; i < 5; ++i) snap.bars[i] = static_cast<float>(bars[i].num);
    snap.road = static_cast<int>(v.n("road", 0));
    snap.offroad = static_cast<int>(v.n("offroad", 0));
    if (snap.road <= 0 && snap.offroad <= 0) return;
    snap.valid = true;
    snap.tick = GetTickCount64();
    AcquireSRWLockExclusive(&g_lock);
    g_snap = snap;
    g_newCapture = true;
    ReleaseSRWLockExclusive(&g_lock);
}

void onWainkReady(const char*, const char* text, void*) {
    if (g_wainkReady) return;
    g_wainkReady = true;
    std::string ver = "?";
    json::Value v;
    if (text && json::parse(text, &v)) ver = v.s("version", "?");
    util::log("rating: WAiNK Scanner ready (v%s): live stats come from its events, own hooks stand down", ver.c_str());
}

void ensureEvents() {
    if (g_eventsTried) return;
    g_eventsTried = true;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return;
    g_evSub = reinterpret_cast<WainkSubscribeFn>(reinterpret_cast<void*>(GetProcAddress(vh, "eventSubscribe")));
    g_evEmit = reinterpret_cast<WainkEmitFn>(reinterpret_cast<void*>(GetProcAddress(vh, "eventEmit")));
    if (!g_evSub) return;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&onWainkLive), &self);
    g_evLive = g_evSub(self, "ws:panel:live_stats", &onWainkLive, nullptr);
    g_evReady = g_evSub(self, "ws:core:ready", &onWainkReady, nullptr);
    util::log("rating: WAiNK event channels: live=%s ready=%s", g_evLive ? "ok" : "unavailable", g_evReady ? "ok" : "unavailable");
}

void setWainkIntent(bool active) {
    if (!g_evEmit || !GetModuleHandleW(L"WainkScanner.asi")) return;
    g_evEmit("ws:incar:intent", active ? "{\"active\":true}" : "{\"active\":false}");
}

struct Session { int phase = 0; ULONGLONG startTick = 0; uint64_t rcAddr = 0; int32_t score[2] = {}; };
thread_local Session t_sess{};
thread_local uint64_t t_lastNotifyAddr = 0;
thread_local ULONGLONG t_lastNotifyTick = 0;

using FnCreateText = uint64_t (*)(uint64_t* outLoc, int32_t context, uint32_t labelHash, uint64_t argsArray);
using FnNotifyField = void (*)(uint64_t fieldAddr);
FnCreateText g_origCreate = nullptr;
FnNotifyField g_origNotify = nullptr;

uint64_t detourCreateText(uint64_t* outLoc, int32_t context, uint32_t labelHash, uint64_t argsArray) {
    const FnCreateText orig = g_origCreate;
    if (!orig) return 0;
    const ULONGLONG now = GetTickCount64();
    if (labelHash == kLabelRacingClass) {
        t_sess = Session{};
        t_sess.phase = 1;
        t_sess.startTick = now;
        (void)t_lastNotifyAddr;  // anchor of the panel was notified right before this label; kept for diagnostics only
        return orig(outLoc, context, labelHash, argsArray);
    }
    if (labelHash == kLabelNumFormat && t_sess.phase >= 1 && t_sess.phase <= 2 && now <= t_sess.startTick + 80ULL) {
        int32_t val = 0;
        const bool got = boxedInt(argsArray, val);
        const uint64_t ret = orig(outLoc, context, labelHash, argsArray);
        // One call is the score; two calls (car has a comparison delta) are delta first, score last.
        if (got) t_sess.score[t_sess.phase - 1] = val;
        return ret;
    }
    return orig(outLoc, context, labelHash, argsArray);
}

void detourNotifyField(uint64_t fieldAddr) {
    const FnNotifyField orig = g_origNotify;
    if (!orig) return;
    orig(fieldAddr);
    if (fieldAddr < 0x10000ull) return;
    t_lastNotifyAddr = fieldAddr;
    t_lastNotifyTick = GetTickCount64();
    if ((fieldAddr % 4ull) != 0) return;
    // The five stat bars: the game notifies &bar->targetVal (+0x20) while it writes the bar.
    if (fieldAddr >= 0x10020ull) {
        const uint64_t barAddr = fieldAddr - 0x20ull;
        StatBar bar{};
        if (readMem(barAddr, &bar, sizeof bar)) {
            const int idx = statIndex(bar.labelHash);
            if (idx >= 0 && validBar(bar)) {
                const float liveVal = bar.targetVal > 0.0f ? bar.targetVal : bar.value;
                AcquireSRWLockExclusive(&g_lock);
                g_bars[idx] = liveVal;
                ReleaseSRWLockExclusive(&g_lock);
                return;
            }
        }
    }
    // The two Racing Class scores: road score text -> notify(rc+0x18, primaryValLoc) -> off-road texts ->
    // notify(rc+0x40, secondaryValLoc). Anchor the object on the primary notification and publish on the secondary.
    const ULONGLONG now = GetTickCount64();
    Session& s = t_sess;
    if (s.phase == 0 || now > s.startTick + 120ULL) return;
    if (s.phase == 1 && s.rcAddr == 0 && fieldAddr >= 0x10018ull) {
        const uint64_t candRc = fieldAddr - 0x18ull;
        RacingClass rc{};
        if (readable(candRc, sizeof rc) && readMem(candRc, &rc, sizeof rc) && rc.labelLoc != 0 && rc.primaryValLoc != 0 &&
            rc.primaryIcon == 0) {
            s.rcAddr = candRc;
            s.phase = 2;
        }
        return;
    }
    if (s.rcAddr == 0) return;
    if (s.phase == 2 && fieldAddr == s.rcAddr + 0x40ull) {
        if (s.score[0] > 0 || s.score[1] > 0) {
            Snapshot snap{};
            snap.road = s.score[0];
            snap.offroad = s.score[1];
            snap.valid = true;
            snap.tick = now;
            AcquireSRWLockExclusive(&g_lock);
            for (int i = 0; i < 5; ++i) snap.bars[i] = g_bars[i];
            g_snap = snap;
            g_newCapture = true;
            ReleaseSRWLockExclusive(&g_lock);
        }
        s.phase = 0;
    }
}

bool wainkLoaded() { return GetModuleHandleW(L"WainkScanner.asi") != nullptr; }

void installHooks() {
    if (g_hookOk || g_hookAttempts >= 3) return;
    if (wainkLoaded()) {  // WAiNK owns both addresses; its events feed us instead
        g_hookAttempts = 3;
        util::log("rating: WAiNK Scanner is loaded: using its ws:panel:live_stats events, own capture hooks stand down");
        return;
    }
    ++g_hookAttempts;
    if (getGameVersion() != KEROSENE_GAME_BUILD || !getGameBase()) {
        util::log("rating: capture hooks not installed: not the 1.0.2.1 game build");
        return;
    }
    const auto hookInstall = vhx::calls().hookInstall;
    if (!hookInstall) {
        util::log("rating: capture hooks not installed: this ViceHook has no hookInstall");
        g_hookAttempts = 3;
        return;
    }
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&detourCreateText), &self);
    const uintptr_t base = reinterpret_cast<uintptr_t>(getGameBase());
    static const unsigned char kPrologCreate[8] = {0x48, 0x83, 0xEC, 0x28, 0x4C, 0x89, 0x4C, 0x24};
    static const unsigned char kPrologNotify[8] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48};
    const int a = hookInstall(self, reinterpret_cast<void*>(base + kCreateTextRva),
                              reinterpret_cast<void*>(&detourCreateText), reinterpret_cast<void**>(&g_origCreate),
                              kPrologCreate, 8);
    const int b = hookInstall(self, reinterpret_cast<void*>(base + kNotifyFieldRva),
                              reinterpret_cast<void*>(&detourNotifyField), reinterpret_cast<void**>(&g_origNotify),
                              kPrologNotify, 8);
    g_hookOk = a != 0 && b != 0;
    util::log("rating: capture hooks: text=%s notify=%s", a ? "ok" : "refused", b ? "ok" : "refused");
}

}  // namespace livecap

void ratingCaptureTick() {
    livecap::ensureEvents();
    livecap::installHooks();
    static bool s_logged = false;
    bool fresh = false;
    livecap::Snapshot snap{};
    AcquireSRWLockExclusive(&livecap::g_lock);
    if (livecap::g_newCapture) { fresh = true; livecap::g_newCapture = false; snap = livecap::g_snap; }
    ReleaseSRWLockExclusive(&livecap::g_lock);
    if (fresh) {
        // Tie the panel to the car it is about: the car we're in, else the closest one by the player.
        uint64_t model = 0;
        const Vehicle mine = game::vehicle();
        if (game::exists(mine)) model = game::modelOf(mine);
        if (!model) {
            const float radius = 6.0f;
            const Vector3 who = game::coords(game::me());
            float best = radius;
            for (const Vehicle& o : game::nearbyVehicles(radius, 16)) {
                if (!game::exists(o)) continue;
                const float d = game::dist(who, game::coords(o));
                if (d < best) { best = d; model = game::modelOf(o); }
            }
        }
        AcquireSRWLockExclusive(&livecap::g_lock);
        livecap::g_snap.model = model;
        ReleaseSRWLockExclusive(&livecap::g_lock);
        snap.model = model;
    }
    if (fresh || (!s_logged && snap.valid)) {
        s_logged = true;
        util::log("rating: live panel captured: model=%016llX road=%d offroad=%d bars=%.1f/%.1f/%.1f/%.1f/%.1f",
                  (unsigned long long)snap.model, snap.road, snap.offroad, snap.bars[0], snap.bars[1], snap.bars[2],
                  snap.bars[3], snap.bars[4]);
    }
}

bool readLiveRating(uint64_t model, vehratings::VehicleRating* out) {
    if (!out) return false;
    livecap::Snapshot snap{};
    AcquireSRWLockShared(&livecap::g_lock);
    snap = livecap::g_snap;
    ReleaseSRWLockShared(&livecap::g_lock);
    if (!snap.valid) return false;
    if (GetTickCount64() - snap.tick > 600000ULL) return false;  // 10 min: a capture no longer about the car in hand
    if (snap.model && model && snap.model != model) return false;  // panel was for another model
    vehratings::VehicleRating r;
    r.bars.speed = vehratings::bar10(snap.bars[0]);
    r.bars.acceleration = vehratings::bar10(snap.bars[1]);
    r.bars.asphalt = vehratings::bar10(snap.bars[2]);
    r.bars.offroad = vehratings::bar10(snap.bars[3]);
    r.bars.strength = vehratings::bar10(snap.bars[4]);
    r.road = snap.road;
    r.offroad = snap.offroad;
    r.overall = std::max(r.road, r.offroad);
    r.valid = true;
    r.live = true;
    *out = r;
    return true;
}

void invalidateLiveRating() {
    AcquireSRWLockExclusive(&livecap::g_lock);
    livecap::g_snap.valid = false;
    ReleaseSRWLockExclusive(&livecap::g_lock);
}

struct NativeRatingCache {
    Vehicle v{};
    uint64_t model = 0;
    double at = 0;
    vehratings::VehicleRating value{};
    bool haveRoad = false, haveOff = false;
};
NativeRatingCache g_ratingCache;

bool readRatingCells(uint64_t model, int surface, float out[6]) {
    for (int i = 0; i < 6; ++i) out[i] = 0.f;
    constexpr uint64_t kBaseRatings = 0xC2CD1FDE5F355294ull;
    if (!game::nativeOk(kBaseRatings) || !model) return false;
    nativeInit(kBaseRatings);
    nativePush64(model);
    nativePush64(uint64_t(surface));
    const uint64_t* cells = nativeCall();
    if (!cells) return false;
    std::memcpy(out, cells, sizeof(float) * 6);
    return vehratings::readable(out);
}

const vehratings::VehicleRating& currentRating(const Vehicle& v) {
    const uint64_t model = game::exists(v) ? game::modelOf(v) : 0;
    const double now = util::now();
    // Current car (what the game's own panel shows) first; the stock query below is the fallback until a panel is read.
    vehratings::VehicleRating live;
    if (readLiveRating(model, &live)) {
        g_ratingCache.v = v;
        g_ratingCache.model = model;
        g_ratingCache.at = now + 0.25;
        g_ratingCache.value = live;
        return g_ratingCache.value;
    }
    if (g_ratingCache.v == v && g_ratingCache.model == model && now < g_ratingCache.at)
        return g_ratingCache.value;
    g_ratingCache.v = v;
    g_ratingCache.model = model;
    g_ratingCache.at = now + 0.5;
    float road[6] = {}, off[6] = {};
    g_ratingCache.haveRoad = readRatingCells(model, 0, road);
    g_ratingCache.haveOff = readRatingCells(model, 1, off);
    g_ratingCache.value = vehratings::fromNative(road, off, g_ratingCache.haveRoad, g_ratingCache.haveOff);
    return g_ratingCache.value;
}

// 修改器发出指令：关掉自己的菜单，按住游戏原生的车辆扫描键（0xBD38566B，手柄方向键上）。
// 游戏原版在步行面向车辆时用；装了 WAiNK 插件时车内也能用。扫描面板弹出后，面板里的
// 当前车评分由上面的 livecap 钩子读取。
int g_scanPulseFrames = 0;

bool g_scanIntentOn = false;

void ratingScanPulseTick() {
    // Auto: the first frame the Vehicle page is on screen, send the scan key once (switchable on the rating page).
    static bool s_wasOnPage = false;
    const bool onPage = vehicles::vehiclePageOn();
    if (onPage && !s_wasOnPage && g_ratingAutoScan && game::exists(game::vehicle()) && g_scanPulseFrames <= 0)
        g_scanPulseFrames = 24;
    s_wasOnPage = onPage;
    if (g_scanPulseFrames <= 0) {
        if (g_scanIntentOn) { livecap::setWainkIntent(false); g_scanIntentOn = false; }
        return;
    }
    constexpr uint32_t kScanControl = 0xBD38566Bull;
    if (!g_scanIntentOn && livecap::wainkLoaded()) { livecap::setWainkIntent(true); g_scanIntentOn = true; }
    PAD::ENABLE_CONTROL_ACTION(0, kScanControl, TRUE);
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, kScanControl, 1.f);
    if (--g_scanPulseFrames == 0) util::log("rating: scan key sent (0xBD38566B held %d frames)", 24);
}

void triggerNativeScanPanel() {
    g_scanPulseFrames = 24;  // ~0.4 s at 60 fps: the game wants a hold, a single frame does nothing
    if (ui::isOpen()) ui::close();  // let the game see the key, not the menu
    if (livecap::wainkLoaded()) livecap::setWainkIntent(true);
    util::notify("%s", "已发送游戏车辆扫描键（方向键上，按住约 0.4 秒）：面向车辆或装 WAiNK 后车内会弹出游戏原生评级面板；弹出后浮窗自动读取其中的当前评分。");
}

void drawRatingHudImpl(bool tachometer) {
    loadRatingHud();
    if (!g_ratingHud || ui::hidden()) return;
    // A1: the panel shows only while the Vehicle page is the page on screen.
    if (!vehicles::vehiclePageOn()) return;
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return;
    const vehratings::VehicleRating& r = currentRating(v);
    if (!r.valid) return;
    const float aspect = ui::winAspect();
    auto W = [aspect](float f) { return f / aspect; };
    const float h = g_ratingCompact ? 0.050f : 0.104f, w = W(0.230f);
    float x = 1.f - w - W(0.030f), y = 0.925f - h;
    // Avoid the speedometer (bottom-right) and the drivetrain tachometer (same corner): stack above them.
    if (g_ratingAvoidSpeedo && speedometer::bottomRightActive()) y -= 0.086f;
    if (g_ratingAvoidTacho && tachometer) y -= 0.306f;
    ui::rect(x, y, w, h, 0x0A0713C8);
    ui::rect(x, y, w, ui::PY(2), ui::accent());
    ui::text(util::fmt("%d", r.overall), x + W(0.012f), y + 0.036f, 0.034f, 0xFFFFFFFF, 0);
    ui::text("/1000", x + W(0.086f), y + 0.043f, 0.012f, ui::accent2(), 0);
    ui::text(r.live ? "当前" : "基础", x + W(0.116f), y + 0.020f, 0.0105f, r.live ? ui::accent() : 0xA59CBDFF, 0);
    ui::text(util::fmt("公路 %d  越野 %d", r.road, r.offroad), x + W(0.150f), y + 0.020f, 0.0115f, 0xA59CBDFF, 0);
    if (g_ratingCompact) return;
    // five bars (speed, acceleration, asphalt, off-road, strength), each 0..10
    const struct { const char* name; float v; } rows[5] = {
        {"速度", r.bars.speed}, {"加速", r.bars.acceleration}, {"公路操控", r.bars.asphalt},
        {"越野操控", r.bars.offroad}, {"刚度", r.bars.strength}};
    for (int i = 0; i < 5; ++i) {
        const float by = y + 0.056f + i * 0.0095f;
        ui::text(rows[i].name, x + W(0.012f), by + 0.004f, 0.0095f, 0xA59CBDFF, 0);
        const float bx = x + W(0.060f), bw = W(0.118f);
        ui::rect(bx, by, bw, 0.006f, 0x22FFFFFF);
        ui::rect(bx, by, bw * std::clamp(rows[i].v / 10.f, 0.f, 1.f), 0.006f, ui::accent());
        ui::text(util::fmt("%.1f", rows[i].v), x + W(0.184f), by + 0.004f, 0.0095f, 0xFFFFFFFF, 0);
    }
}

void buildStats(ui::Menu& m) {
    init();
    m.title = "车辆评分";
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info("不在车内", "先坐进一辆车再看车辆评分。"); return; }
    const vehratings::VehicleRating r = currentRating(v);
    if (!r.valid) {
        m.info("评分读取失败", "本构建的原生车辆评分查询没有返回数据。下面的入口仍会发送游戏扫描按键。");
        m.action("打开游戏原生车辆扫描面板", "关闭修改器菜单并按住游戏自己的车辆扫描键（方向键上，约 0.4 秒）。面向车辆时游戏原生评级面板会弹出。", [] { triggerNativeScanPanel(); });
        return;
    }
    m.info("评分来源", "「当前」= 从游戏自己的评级面板读到的本车当前评分（含已装配件）；「基础」= 游戏文件里该车型原厂评分，未装件时才一样。按下面的扫描键弹出原生面板后，浮窗/本页会自动换成当前评分。",
           [live = r.live] { return std::string(live ? "当前（游戏面板）" : "基础（原厂数据）"); });
    m.info("综合评级（1000 分制）", "取公路/越野两套评级的较高者，最高 1000。",
           [o = r.overall] { return util::fmt("%d / 1000", o); });
    m.info("公路评级", "柏油路评级（0–1000）。", [s = r.road] { return util::fmt("%d", s); });
    m.info("越野评级", "越野评级（0–1000）。", [s = r.offroad] { return util::fmt("%d", s); });
    m.info("速度", "条形值（0–10）。", [x = r.bars.speed] { return util::fmt("%.1f", x); });
    m.info("加速", "条形值（0–10）。", [x = r.bars.acceleration] { return util::fmt("%.1f", x); });
    m.info("柏油路操控", "条形值（0–10）。", [x = r.bars.asphalt] { return util::fmt("%.1f", x); });
    m.info("越野操控", "条形值（0–10）。", [x = r.bars.offroad] { return util::fmt("%.1f", x); });
    m.info("刚度", "条形值（0–10）。", [x = r.bars.strength] { return util::fmt("%.1f", x); });
    loadRatingHud();
    m.toggle("打开载具页自动扫描一次", &g_ratingAutoScan, "打开载具（Vehicle）页面的第一帧就自动发送一次游戏扫描键，不用再手动按；车内需要 WAiNK Scanner 才会弹出原生面板。", [] { saveRatingHud(); });
    m.toggle("显示载具评分浮窗", &g_ratingHud, "只在打开载具（Vehicle）页面时，在右下角显示当前车辆的评分。默认开启。", [] { saveRatingHud(); });
    m.toggle("避让速度表", &g_ratingAvoidSpeedo, "速度表在右下角时，把评分浮窗向上让开。", [] { saveRatingHud(); });
    m.toggle("避让转速表", &g_ratingAvoidTacho, "传动与声音的转速表显示时，把评分浮窗向上让开。", [] { saveRatingHud(); });
    m.toggle("简洁模式", &g_ratingCompact, "只看综合评级和公路/越野分，不显示五条细项。", [] { saveRatingHud(); });
    m.action("打开游戏原生车辆扫描面板", "关闭修改器菜单并按住游戏自己的车辆扫描键（方向键上，约 0.4 秒）。原版站在车旁面向车辆可用；装 WAiNK 插件后车内也可用。面板弹出后本页与浮窗自动改用面板里的当前评分。",
             [] { triggerNativeScanPanel(); });
    m.info("说明", "游戏文件里的车型数据只给原厂基础评分；含已装配件的当前评分由游戏自己的评级面板算出，本修改器只读取面板显示的数字，不自己估算。");
}

}  // namespace rework
