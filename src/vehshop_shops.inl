// Kerosene - real mod-shop entry: choose an actual game mod shop, teleport the player/vehicle to its
// service forecourt and wait until the game itself registers shop_controller_menu. Only success when the
// native menu is actually opened by the game.
#include "kerosene.h"
namespace {

// 店铺类型编号来自游戏脚本 973ba46b8bfc304b.zscript 的 f_41be5（_GET_SHOP_TYPES_FOR_VEHICLE_ITEM 返回值的
// switch）：0 Donks、2 豪华、3 热杆、4 低趴、5 肌肉、6 越野、10 改装（Tuner）、12 摩托车 Chopper、
// 13 泥地摩托、14 运动摩托；其余编号在脚本里显示为 None（普通店）。
// ee 为 Ultimate Edition 独占（黄色标签）改车店：联网核实为 Rideout Customs 与 One-Eyed Willie's Auto Shop
// （games-on.net 的 UE 专属 5 店清单：Rideout Customs、One-Eyed Willie's、Stock 305、Electric Fang Tattoo、Sara's）。
struct RealShop { const char* zh; const char* en; float x, y, z; int type; bool ee; };
// 店门口落点：由玩家在门口实测后“记录店门口”写入 plugins\Kerosene\shop_forecourts.ini（shop<N>.x/y/z/heading）。
// 记录过就用它精确落点（Exact + onSurface），不再从屋顶/桥面向下找路。
struct Forecourt { float x = 0, y = 0, z = 0, heading = 0; bool have = false; };
Forecourt g_forecourt[32];
bool g_forecourtLoaded = false;
const Forecourt kBuiltinForecourt[14] = {
    // 2026-12-25 实机记录（vise.log 的 record forecourt 行，shop0..13）
    {-1158.41f, -141.62f, 1.66f, 6.193f, true},   // 0 欧式汽车坊
    {-874.33f, 957.42f, 3.33f, 6.231f, true},     // 1 百轮炸街改装
    {-2247.95f, 302.62f, 3.73f, 3.119f, true},    // 2 低价竞标改装
    {-253.77f, 1940.50f, 4.07f, 6.109f, true},    // 3 大围栏极速改装
    {-1615.37f, 382.98f, 3.58f, 5.271f, true},    // 4 罪恶城改车王
    {-6307.02f, 4219.47f, 23.86f, 5.976f, true},  // 5 荒原越野
    {-6407.37f, 2796.52f, 10.06f, 3.278f, true},  // 6 泥改铺
    {-2060.10f, -2103.09f, 5.07f, 2.581f, true},  // 7 双轮怒车业
    {-6415.55f, 2605.59f, 17.83f, 1.675f, true},  // 8 惠斯勒赛车运动
    {-3092.49f, -6601.88f, 3.75f, 3.751f, true},  // 9 海岸汽车护理
    {-1857.10f, 5650.88f, 28.30f, 5.204f, true},  // 10 独眼威利的修车店
    {-5513.15f, 6944.15f, 5.23f, 0.783f, true},   // 11 莱德福德摩托车改装店
    {-6612.56f, -129.18f, 7.93f, 1.439f, true},   // 12 卡普里经典
    {-448.80f, 1736.72f, 3.11f, 5.783f, true},    // 13 大围栏喷漆店
};
std::wstring forecourtPath() { return util::dataDir() + L"shop_forecourts.ini"; }
void loadForecourts() {
    if (g_forecourtLoaded) return;
    g_forecourtLoaded = true;
    for (int i = 0; i < 14; ++i) g_forecourt[i] = kBuiltinForecourt[i];
    util::Ini ini;
    if (!ini.load(forecourtPath())) return;
    for (int i = 0; i < 32; ++i) {
        const std::string k = util::fmt("shop%d", i);
        const float x = ini.getf((k + ".x").c_str(), 0.f), y = ini.getf((k + ".y").c_str(), 0.f), z = ini.getf((k + ".z").c_str(), 0.f);
        if (x == 0.f && y == 0.f) continue;
        g_forecourt[i] = Forecourt{x, y, z, ini.getf((k + ".heading").c_str(), 0.f), true};
    }
}
bool saveForecourt(int i, float x, float y, float z, float heading) {
    if (i < 0 || i >= 32) return false;
    loadForecourts();
    util::Ini ini;
    ini.load(forecourtPath());
    const std::string k = util::fmt("shop%d", i);
    ini.setf((k + ".x").c_str(), x); ini.setf((k + ".y").c_str(), y); ini.setf((k + ".z").c_str(), z); ini.setf((k + ".heading").c_str(), heading);
    if (!ini.save(forecourtPath(), "# Kerosene real mod shop forecourt spots (recorded in game)\n")) return false;
    g_forecourt[i] = Forecourt{x, y, z, heading, true};
    return true;
}
constexpr RealShop kRealShops[] = {
    // zh 优先用游戏自带中文地点名（locales/zh-CN.ini 的 name.location.*），其余用中文通称。
    {"欧式汽车坊", "Euroform Automotive", -1157.928f, -134.537f, 2.5f, 2, false},
    {"百轮炸街改装", "Rideout Customs", -874.113f, 963.301f, 4.77f, 0, true},
    {"低价竞标改装", "Lowballers Customs", -2247.96f, 296.7f, 5.0f, 4, false},
    {"大围栏极速改装", "Stockyard Speedshop", -252.926f, 1947.688f, 4.0f, 3, false},
    {"罪恶城改车王", "Vice Auto Customs", -1610.854f, 385.401f, 4.138f, 10, false},
    {"荒原越野", "Wasteland Off-Road", -6305.434f, 4225.569f, 24.6f, 6, false},
    {"泥改铺", "Dirt Merchants", -6406.461f, 2787.877f, 11.0f, 13, false},
    {"双轮怒车业", "Two Wheel Fury Motorsports", -2062.383f, -2107.167f, 6.0f, 14, false},
    {"惠斯勒赛车运动", "Whisler Motorsport", -6422.911f, 2604.47f, 19.317f, 7, false},
    {"海岸汽车护理", "Coastal Auto Care", -3089.225f, -6606.366f, 3.974f, 9, false},
    {"独眼威利的修车店", "One-Eyed Willie's Auto Shop", -1850.15f, 5654.516f, 28.721f, 41, true},
    {"莱德福德摩托车改装店", "Ledford Motorcycle Workshop", -5518.396f, 6948.657f, 5.5f, 12, false},
    {"卡普里经典", "Capri Classic", -6622.433f, -127.67f, 8.7f, 5, false},
};

// 当前车在游戏里的“专修店铺类型”集合：_GET_SHOP_TYPES_FOR_VEHICLE_ITEM(vehicle, &out) 的 out 是 uint32 数组
// （与脚本 f_41be5 里按编号 switch 的说法一致）。返回值只用于排序/标星，读不到就留空。
uint32_t g_carShopTypes[16] = {};
int g_carShopTypeCount = 0;
bool carShopType(uint32_t t) { for (int i = 0; i < g_carShopTypeCount; ++i) if (g_carShopTypes[i] == t) return true; return false; }
void refreshCarShopTypes() {
    g_carShopTypeCount = 0;
    const Vehicle v = game::vehicle();
    if (!game::exists(v) || !game::nativeOk(0xE9DBC6AEE3CA9477ull)) return;
    // 游戏脚本 f_41be5 把 _GET_SHOP_TYPES_FOR_VEHICLE_ITEM 的返回值当托管数组用：&local_0 出数组指针，
    // 计数在 +0x10，元素是 4 字节整数、从 +0x28 起（sdk 里同 telemetry/预设数组，见 vehpresets.cpp readHashes）。
    // f_41be5(arg0) 的 arg0 = _GET_CURRENT_VEHICLE_ITEM(vehicle)（脚本 973ba46b8bfc304b 里先取它再查店铺类型）。
    if (!game::nativeOk(0xDE8970004F3DF5DEull)) return;
    const int item = _UNNAMED::_0xDE8970004F3DF5DE(v);
    if (!item) return;
    alignas(16) uint64_t out[8] = {};
    vh::invoke<void>(0xE9DBC6AEE3CA9477ull, item, reinterpret_cast<Any>(out));
    const uint64_t arr = out[0];
    if (arr < 0x10000) return;
    const uint64_t n = reinterpret_cast<const uint64_t*>(arr)[2];
    if (n == 0 || n > 16) return;
    // 只在校验过的内存里读
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<void*>(arr + 0x28), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
        (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return;
    const uint32_t* d = reinterpret_cast<const uint32_t*>(arr + 0x28);
    for (uint64_t i = 0; i < n; ++i) g_carShopTypes[g_carShopTypeCount++] = d[i];
    static std::string s_last;
    std::string types;
    for (int j = 0; j < g_carShopTypeCount; ++j) { if (!types.empty()) types += " "; types += util::fmt("%u", g_carShopTypes[j]); }
    if (types != s_last) { s_last = types; util::log("real shop: specialist types for this vehicle = %s", types.c_str()); }
}
std::string shopTags(int i, bool zh) {
    const RealShop& s = kRealShops[i];
    std::string t;
    if (carShopType(uint32_t(s.type))) t += zh ? "★ " : "* ";
    if (s.ee) t += zh ? "◆ " : "# ";
    return t;
}
// 店铺介绍：星标含义放在这里（名称前缀只保留一个符号，不挡店名）。
std::string shopDesc(int i, bool zh) {
    const RealShop& s = kRealShops[i];
    std::string d;
    if (carShopType(uint32_t(s.type))) d += zh ? "★ 本车专修（蓝星）：这家店对当前车型有专属配件。 " : "* Specialist (blue star): this shop has exclusive parts for the car you drive. ";
    if (s.ee) d += zh ? "◆ 独占（黄标）：Ultimate Edition 内容。 " : "# Exclusive (yellow tag): Ultimate Edition content. ";
    d += zh ? "把当前载具送到该店门口；停稳后自己开进店门，原生改装店菜单才会弹出。" : "Move the vehicle to this shop front; drive in yourself - the game's own mod shop menu only opens then.";
    return d;
}
// 0x5cbda7ae is the mod-shop script's PROGRAM hash (inside the .zscript), while START_NEW_SCRIPT_WITH_NAME_HASH
// takes a script NAME hash (the game's 32-bit joaat of the script name). Passing the program hash returned 0
// in the 2026-12-25 in-game test, so it is no longer listed as a candidate; captured name hashes from real
// shop visits are.
constexpr uint32_t kShopControllerMenu = 0x37A25411u;
constexpr uint64_t kDbRegisterRva = 0x059D4340ull;
const uint8_t kDbRegisterPrologue[8] = {0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48};

std::atomic<bool> g_nativeShopOpened{false};
// Recent START_NEW_SCRIPT_WITH_NAME_HASH hashes, kept in a ring so an unrelated script does not
// overwrite the shop's hash. The menu lists them and can try each one in place.
constexpr int kCaptured = 16;
struct CapturedScript { uint32_t hash=0; int argc=0; uint64_t stack=0; uint64_t args[4]={}; };
std::atomic<uint32_t> g_captured[kCaptured];
std::atomic<int> g_capturedArg[kCaptured];
std::atomic<uint64_t> g_capturedA1[kCaptured];
std::atomic<uint64_t> g_capturedStack[kCaptured];
std::atomic<int> g_capturedTotal{0};
std::atomic<bool> g_watchRegistered{false};
int g_loggedTotal = 0;
// Watcher contract: called on the game thread that ran the script, must return immediately, no natives, no locks.
// Store the hash only; the script tick does the logging and dedup.
// START_NEW_SCRIPT_WITH_NAME_HASH(hash, args, argCount, stackSize): keep the count and stack size the
// game itself passed, so a replay can use the same shape instead of all zeros.
void onStartScript(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret) {
    (void)id; (void)ret;
    if (argc < 1 || !args) return;
    uint32_t h = uint32_t(args[0]);
    if (!h) return;
    int at = g_capturedTotal.fetch_add(1, std::memory_order_relaxed) % kCaptured;
    g_captured[at].store(h, std::memory_order_relaxed);
    g_capturedArg[at].store(argc >= 3 ? int(args[2]) : 0, std::memory_order_relaxed);
    g_capturedA1[at].store(argc >= 2 ? uint64_t(args[1]) : 0, std::memory_order_relaxed);
    g_capturedStack[at].store(argc >= 4 ? uint64_t(args[3]) : 0, std::memory_order_relaxed);
}
// Second native-menu detection channel that needs no hookInstall: the game scripts call the UIEvents
// field-changed-by-hash native (0x329EE9EE5730DA8C) with the object hash first when a DataModel field changes.
// Seeing shop_controller_menu there means the game itself is updating the shop menu.
std::atomic<bool> g_notifyWatchTried{false};
std::atomic<bool> g_notifyWatchOk{false};
std::atomic<int> g_notifySeen{0};
// Fourth channel, also hookInstall-free: DATABINDING::_REGISTER_OBJECT is a script native
// (0xA6F162820AC173A1, rva 0x044CCEE0) that registers a UI DataModel object by hash. If the game registers
// shop_controller_menu (0x37A25411) through it, nativeWatch sees it where hookInstall is unavailable.
std::atomic<bool> g_dbRegTried{false};
std::atomic<bool> g_dbRegOk{false};
std::atomic<int> g_dbRegSeen{0};
std::atomic<bool> g_dbUnregOk{false};
void onDbNativeRegister(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret) {
    (void)id; (void)ret;
    if (argc < 1 || !args) return;
    if (g_dbUnregOk.load()) rework::livecap::incar::registered(args, argc);
    if (uint32_t(args[0]) == kShopControllerMenu) {
        g_nativeShopOpened.store(true, std::memory_order_relaxed);
        g_dbRegSeen.fetch_add(1, std::memory_order_relaxed);
    }
}
void onNotifyField(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret) {
    (void)id; (void)ret;
    if (argc < 1 || !args) return;
    if (uint32_t(args[0]) == kShopControllerMenu) {
        g_nativeShopOpened.store(true, std::memory_order_relaxed);
        g_notifySeen.fetch_add(1, std::memory_order_relaxed);
    }
}
void logNewCaptured() {
    const int total = g_capturedTotal.load(std::memory_order_relaxed);
    if (total == g_loggedTotal) return;
    const int from = g_loggedTotal;
    g_loggedTotal = total;
    for (int i = from; i < total; ++i) {
        const uint32_t h = g_captured[i % kCaptured].load(std::memory_order_relaxed);
        if (h) util::log("real shop: START_NEW_SCRIPT_WITH_NAME_HASH hash=%08X args=%d stack=%llu", h,
                         g_capturedArg[i % kCaptured].load(std::memory_order_relaxed),
                         (unsigned long long)g_capturedStack[i % kCaptured].load(std::memory_order_relaxed));
    }
}
std::vector<uint32_t> capturedScripts() {
    std::vector<uint32_t> out;
    const int total = std::min(g_capturedTotal.load(std::memory_order_relaxed), kCaptured);
    for (int i = 0; i < total; ++i) {
        uint32_t h = g_captured[i].load(std::memory_order_relaxed);
        if (h && std::find(out.begin(), out.end(), h) == out.end()) out.push_back(h);
    }
    return out;
}
void ensureScriptWatch() {
    static bool s_precheckLogged = false;
    if (!s_precheckLogged) {
        s_precheckLogged = true;
        util::log("real shop: nativeExists start_script=%d uievents_hash=%d databinding_register=%d",
                  nativeExists(0x5ACCC56D14E3983Cull) ? 1 : 0,
                  nativeExists(0x329EE9EE5730DA8Cull) ? 1 : 0,
                  nativeExists(0xA6F162820AC173A1ull) ? 1 : 0);
    }
    if (!g_watchRegistered.load(std::memory_order_relaxed)) {
        const auto watch = vhx::calls().nativeWatch;  // 只要动态查到函数指针就用，不绑定电话特性组（nativeWatch 在 PhoneScreens 组）
        const bool ok = watch && watch(0x5ACCC56D14E3983Cull, onStartScript) != FALSE;
        // Only mark registered on success: a failed first attempt (script fiber not ready) retries next tick.
        if (ok) g_watchRegistered.store(true, std::memory_order_relaxed);
        static bool s_loggedFail = false;
        if (ok) util::log("real shop: nativeWatch START_NEW_SCRIPT_WITH_NAME_HASH ok");
        else if (!s_loggedFail) { s_loggedFail = true; util::log("real shop: nativeWatch START_NEW_SCRIPT_WITH_NAME_HASH failed (will retry)"); }
    }
    if (!g_notifyWatchTried.load(std::memory_order_relaxed)) {
        // Try a few times; a native the db doesn't know can't be watched, and that is fine: we still have the
        // START_NEW_SCRIPT watcher and the optional hookInstall path.
        static int s_attempts = 0;
        ++s_attempts;
        // _EVENTS_UI_NOTIFY_FIELD_CHANGED_BY_HASH(int objectHash, fieldPtr): args[0] is the DataModel object hash.
        // (The sibling 0x635B9DBEC306DF1D takes only a field pointer, so watching it could not match an object hash.)
        const auto watch = vhx::calls().nativeWatch;  // 只要动态查到函数指针就用，不绑定电话特性组（nativeWatch 在 PhoneScreens 组）
        const bool ok = watch && watch(0x329EE9EE5730DA8Cull, onNotifyField) != FALSE;
        if (ok) {
            g_notifyWatchTried.store(true, std::memory_order_relaxed);
            g_notifyWatchOk.store(true, std::memory_order_relaxed);
            util::log("real shop: nativeWatch UIEVENTS field-changed ok");
        } else if (s_attempts >= 3) {
            g_notifyWatchTried.store(true, std::memory_order_relaxed);
            util::log("real shop: nativeWatch UIEVENTS field-changed unavailable");
        }
    }
    if (!g_dbRegTried.load(std::memory_order_relaxed)) {
        static int s_attempts = 0;
        ++s_attempts;
        const auto watch = vhx::calls().nativeWatch;  // 只要动态查到函数指针就用，不绑定电话特性组（nativeWatch 在 PhoneScreens 组）
        bool unreg = g_dbUnregOk.load();
        if (!unreg && watch) unreg = watch(0x74EC2C525D399F5Cull, rework::livecap::incar::unregistered) != FALSE;
        g_dbUnregOk.store(unreg);
        const bool ok = g_dbRegOk.load() || (watch && watch(0xA6F162820AC173A1ull, onDbNativeRegister) != FALSE);
        util::log("rating: shared viewfinder watches register=%d unregister=%d", int(ok), int(unreg));
        if (ok) {
            g_dbRegTried.store(unreg || s_attempts >= 3, std::memory_order_relaxed);
            g_dbRegOk.store(true, std::memory_order_relaxed);
            util::log("real shop: nativeWatch DATABINDING register object ok");
        } else if (s_attempts >= 3) {
            g_dbRegTried.store(true, std::memory_order_relaxed);
            util::log("real shop: nativeWatch DATABINDING register object unavailable");
        }
    }
}
int g_shopHookId = 0;
void* g_shopHookOrig = nullptr;
using FnDbRegister = void (*)(uint32_t, const uint64_t*);
void onDbRegister(uint32_t hash, const uint64_t* ptrRef) {
    if (g_shopHookOrig) reinterpret_cast<FnDbRegister>(g_shopHookOrig)(hash, ptrRef);
    if (hash == kShopControllerMenu) g_nativeShopOpened.store(true, std::memory_order_relaxed);
}

bool ensureHook() {
    if (g_shopHookId) return true;
    // Use the watcher or external owner before considering a legacy inline hook.
    if (g_dbRegOk.load() || GetModuleHandleW(L"KeroseneShopWatch.asi")) return false;
    // hookInstall / getGameImage exist in newer ViceHook builds; the installed 0.x ViceHook here does not
    // export them, so resolve dynamically instead of importing them (a hard import would stop the ASI loading).
    static bool s_resolved = false;
    static int (*fnHookInstall)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
    static void* (*fnGetGameImage)(size_t*) = nullptr;
    if (!s_resolved) {
        s_resolved = true;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
            fnHookInstall = reinterpret_cast<int (*)(HMODULE, void*, void*, void**, const void*, int)>(
                reinterpret_cast<void*>(GetProcAddress(vh, "hookInstall")));
            fnGetGameImage = reinterpret_cast<void* (*)(size_t*)>(
                reinterpret_cast<void*>(GetProcAddress(vh, "getGameImage")));
        }
        util::log("real shop: ViceHook hookInstall=%s getGameImage=%s", fnHookInstall ? "yes" : "no", fnGetGameImage ? "yes" : "no");
    }
    if (!fnHookInstall || !fnGetGameImage) {
        static bool s_loggedMissing = false;
        if (!s_loggedMissing) {
            s_loggedMissing = true;
            util::log("real shop: this ViceHook has no hookInstall/getGameImage; native shop detection unavailable");
        }
        return false;
    }
    HMODULE mod = GetModuleHandleW(L"Kerosene.asi");
    if (!mod) mod = nullptr;
    size_t sz = 0;
    void* base = fnGetGameImage(&sz);
    if (!base) return false;
    void* target = reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(base) + kDbRegisterRva);
    g_nativeShopOpened.store(false);
    g_shopHookId = fnHookInstall(mod, target, reinterpret_cast<void*>(&onDbRegister), &g_shopHookOrig, kDbRegisterPrologue, sizeof(kDbRegisterPrologue));
    util::log("real shop: shop_controller_menu hook %s", g_shopHookId ? "installed" : "unavailable");
    return g_shopHookId != 0;
}

struct ShopRequest { int index = -1; double until = 0; bool moving = false; bool attempted = false; int captureAt = 0; bool sawScript = false; };
ShopRequest g_shopReq;
// The START_NEW_SCRIPT hashes seen right before shop_controller_menu was registered: the game's own mod-shop
// menu script is among them (recorded 2026-12-25 19:12 when the player drove into the shop themselves).
uint32_t g_menuScripts[8] = {};
int g_menuScriptCount = 0;
void rememberMenuScripts() {
    const int total = std::min(g_capturedTotal.load(std::memory_order_relaxed), kCaptured);
    g_menuScriptCount = 0;
    for (int i = 0; i < total && g_menuScriptCount < 8; ++i) {
        // newest first
        const int at = (total - 1 - i) % kCaptured;
        const uint32_t h = g_captured[at].load(std::memory_order_relaxed);
        if (!h) continue;
        bool seen = false;
        for (int j = 0; j < g_menuScriptCount; ++j) if (g_menuScripts[j] == h) seen = true;
        if (seen) continue;
        g_menuScripts[g_menuScriptCount++] = h;
        util::log("real shop: script hash near shop_controller_menu = %08X (args=%d)", h,
                  g_capturedArg[at].load(std::memory_order_relaxed));
    }
}

void startShop(int i, bool teleport) {
    if (i < 0 || i >= int(sizeof(kRealShops)/sizeof(kRealShops[0]))) return;
    // Do not block on the native-menu hook: this ViceHook may not export hookInstall. Teleport always works;
    // the hook, when present, only adds the "native menu opened" confirmation.
    const bool hooked = ensureHook();
    if (!hooked) util::log("real shop: using shared native watch and ShopWatch state when available");
    g_nativeShopOpened.store(false);
    g_shopReq = ShopRequest{};
    g_shopReq.index = i;
    g_shopReq.attempted = true;
    g_shopReq.captureAt = g_capturedTotal.load(std::memory_order_relaxed);
    g_shopReq.until = util::now() + 120.0;   // the player drives into the shop themselves; give them time
    if (!teleport) { util::notify("%s", "已请求原地触发；没有检测到原生开店入口，直接返回视为未成功。"); return; }
    loadForecourts();
    teleport::Request r;
    r.label = std::string(i18n::language()=="zh-CN" ? kRealShops[i].zh : kRealShops[i].en);
    if (g_forecourt[i].have) {
        // 玩家记录的店门口落点：精确落在记录位置，车头朝向记录朝向，不找路、不贴屋顶。
        r.to = game::vec(g_forecourt[i].x, g_forecourt[i].y, g_forecourt[i].z);
        r.mode = teleport::Mode::Exact;
        r.onSurface = true;
        r.heading = true; r.headingRad = g_forecourt[i].heading;
    } else {
        r.to = game::vec(kRealShops[i].x, kRealShops[i].y, kRealShops[i].z);
        r.mode = teleport::Mode::Ground;
        r.street = true;
        r.streetBelow = true;
        r.shopForecourt = true;
    }
    r.quiet = true;
    if (!teleport::go(r)) { util::notify("%s", "传送启动失败，请稍后重试。"); g_shopReq.index = -1; return; }
    g_shopReq.moving = true;
    util::notify("%s", "已送到店外街道；请自己把车开进店门触发游戏原生改装店菜单。");
}

void shopTick(double now) {
    // nativeWatch is script-fiber only; a UI-thread registration fails with FALSE. Register here,
    // once, on the script fiber itself, so START_NEW_SCRIPT hashes are actually captured.
    if (!g_watchRegistered.load(std::memory_order_relaxed) || !g_notifyWatchTried.load(std::memory_order_relaxed) || !g_dbRegTried.load(std::memory_order_relaxed)) ensureScriptWatch();
    logNewCaptured();
    // Third channel: the little VISE plugin KeroseneShopWatch.asi hooks DATABINDING::_REGISTER_OBJECT and writes
    // "<open> <ticks>" beside itself in the plugins folder. Read it when it exists.
    {
        static double s_nextPoll = 0; static bool s_said = false;
        if (now >= s_nextPoll) {
            s_nextPoll = now + 0.25;
            const std::wstring path = util::moduleDir() + L"KeroseneShopWatch.state";
            if (FILE* f = _wfopen(path.c_str(), L"rb")) {
                int open = 0; unsigned seq = 0;
                if (fscanf(f, "%d %u", &open, &seq) == 2) {
                    rework::livecap::incar::shopOpen = open != 0;
                    if (!s_said) { s_said = true; util::log("real shop: KeroseneShopWatch.asi state present"); }
                    // seq grows on every shop_controller_menu registration: only a NEW seq is an "opened" event
                    // (open stays 1 while the menu is up, so using 'open' alone would fire on later requests).
                    static unsigned s_lastSeq = 0;
                    if (seq != s_lastSeq) {
                        s_lastSeq = seq;
                        if (seq > 0) g_nativeShopOpened.store(true, std::memory_order_relaxed);
                    }
                }
                fclose(f);
            }
        }
    }
    static int s_seenLogged = 0;
    const int seen = g_notifySeen.load(std::memory_order_relaxed);
    if (seen != s_seenLogged) {
        s_seenLogged = seen;
        util::log("real shop: UIEVENTS shop_controller_menu field change seen (x%d)", seen);
    }
    static int s_dbLogged = 0;
    const int dbSeen = g_dbRegSeen.load(std::memory_order_relaxed);
    if (dbSeen != s_dbLogged) {
        s_dbLogged = dbSeen;
        util::log("real shop: DATABINDING shop_controller_menu registered (x%d)", dbSeen);
    }
    if (g_shopReq.index < 0 && g_shopReq.index != -2) return;
    if (g_nativeShopOpened.exchange(false)) {
        rememberMenuScripts();
        if (g_shopReq.index >= 0) util::notify("%s: 游戏原生改装店菜单已打开。", i18n::language()=="zh-CN" ? kRealShops[g_shopReq.index].zh : kRealShops[g_shopReq.index].en);
        else if (g_shopReq.index == -2) util::notify("%s", "游戏原生改装店菜单已打开。");
        g_shopReq = ShopRequest{};
        return;
    }
    // 旁证仅记日志：到店后新脚本启动不代表菜单已开，也不提示成功。
    if (g_shopReq.index >= 0 && !g_shopReq.sawScript &&
        g_capturedTotal.load(std::memory_order_relaxed) > g_shopReq.captureAt) {
        g_shopReq.sawScript = true;
        util::log("real shop: new script started after arriving (not the menu itself); waiting for shop_controller_menu");
    }
    if (now > g_shopReq.until) {
        if (g_shopReq.index >= 0 && teleport::busy())
            g_shopReq.until = now + 5.0;   // still being moved
        else {
            if (g_shopReq.index >= 0)
                util::notify("%s", "已送到店外街道。请自己把车开进店门，原生改装店菜单才会弹出；本提示不代表菜单已打开。");
            g_shopReq = ShopRequest{};
        }
    }
}

void buildShop(ui::Menu& m) {
    const bool zh = i18n::language() == "zh-CN";
    m.title = zh ? "进入真实改装店" : "Enter Real Mod Shop";
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) {
        m.info(zh ? "不在车内" : "Not in a vehicle", zh ? "先坐进一辆车；载具会被一起送到店服务区。" : "Get in a vehicle first.");
        return;
    }
    const bool hookOk = ensureHook();
    const bool notifyOk = g_notifyWatchOk.load(std::memory_order_relaxed);
    const bool startOk = g_watchRegistered.load(std::memory_order_relaxed);
    const bool watchFile = GetFileAttributesW((util::moduleDir() + L"KeroseneShopWatch.state").c_str()) != INVALID_FILE_ATTRIBUTES;
    const bool dbOk = g_dbRegOk.load(std::memory_order_relaxed);
    m.info(zh ? "检测通道状态" : "Detection channels",
           zh ? util::fmt("备用钩子: %s；DB注册原生: %s；UIEvents: %s；START_NEW_SCRIPT: %s；ShopWatch插件: %s。只有原生 shop_controller_menu 真正出现才报成功；通道不可用时仍可传送。",
                          hookOk ? "可用" : (dbOk || watchFile ? "无需启用" : "不可用"), dbOk ? "可用" : (g_dbRegTried.load() ? "不可用" : "尝试中"),
                          notifyOk ? "可用" : (g_notifyWatchTried.load() ? "不可用" : "尝试中"), startOk ? "可用" : "尝试中", watchFile ? "已检测到" : "未安装")
              : util::fmt("hookInstall: %s; DB register native: %s; UIEvents: %s; START_NEW_SCRIPT: %s; ShopWatch plugin: %s. Success only when shop_controller_menu really appears; teleport works regardless.",
                          hookOk ? "ok" : "unavailable", dbOk ? "ok" : (g_dbRegTried.load() ? "unavailable" : "trying"),
                          notifyOk ? "ok" : (g_notifyWatchTried.load() ? "unavailable" : "trying"), startOk ? "ok" : "trying", watchFile ? "present" : "missing"));
    if (g_shopReq.index >= 0) m.info(zh ? "进行中" : "In progress", zh ? "已传送到店外：请自己把车开进店门，游戏原生改装店菜单才会出现。" : "At the street outside: drive into the shop yourself; the game's own mod shop menu only opens then.");
    if (g_menuScriptCount > 0) {
        std::string list;
        for (int j = 0; j < g_menuScriptCount; ++j) { if (!list.empty()) list += " "; list += util::fmt("%08X", g_menuScripts[j]); }
        m.info(zh ? "菜单打开时附近的脚本哈希" : "Script hashes seen near menu open", list + (zh ? "（实机进店后记录）" : " (recorded on a real shop visit)"));
    }
    refreshCarShopTypes();
    const int nShops = int(sizeof(kRealShops)/sizeof(kRealShops[0]));
    // ★ 本车专修店（蓝星）排最前，其次 ◆ UE 独占店（黄标），其余按原顺序。
    std::vector<int> order(nShops);
    for (int i = 0; i < nShops; ++i) order[i] = i;
    auto rankOf = [&](int i) { int r = 2; if (kRealShops[i].ee) r = 1; if (carShopType(uint32_t(kRealShops[i].type))) r = 0; return r; };
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return rankOf(a) < rankOf(b); });
    if (g_carShopTypeCount > 0) {
        std::string types;
        for (int j = 0; j < g_carShopTypeCount; ++j) { if (!types.empty()) types += " "; types += util::fmt("%u", g_carShopTypes[j]); }
        m.info(zh ? "本车专修店类型" : "This vehicle's specialist types", types);
    } else {
        m.info(zh ? "本车专修店类型" : "This vehicle's specialist types", zh ? "未读到（游戏原生查询没有数据）；专修店可能无法标星。" : "Not read (native returned nothing); specialist marking may be missing.");
    }
    // 原地启动已移除：实机测试中请求/重放脚本会让游戏直接退出（2026-12-25 20:42 日志）。
    loadForecourts();
    for (int k = 0; k < nShops; ++k) {
        const int i = order[k];
        const RealShop& s = kRealShops[i];
        m.action(shopTags(i, zh) + (zh ? s.zh : s.en), shopDesc(i, zh), [i] { startShop(i, true); });
    }
    m.info(zh ? "说明" : "Notes", zh ? "传送到店门口附近，自己开进店门后原生菜单才会弹出。原地启动会让游戏退出，已移除。" : "Teleport lands near the shop entrance; drive in yourself. In-place script start closed the game in testing and is removed.");
}
} // namespace
