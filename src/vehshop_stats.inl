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
bool g_ratingHudLoaded = false;
std::wstring ratingIniPath() { return util::dataDir() + L"settings.ini"; }
void saveRatingHud() {
    util::Ini ini; ini.load(ratingIniPath());
    ini.seti("vrating_hud", g_ratingHud);
    ini.seti("vrating_avoid_speedo", g_ratingAvoidSpeedo);
    ini.seti("vrating_avoid_tacho", g_ratingAvoidTacho);
    ini.seti("vrating_compact", g_ratingCompact);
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
    }
}
bool ratingHudOnImpl() { loadRatingHud(); return g_ratingHud; }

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

void triggerNativeScanPanel() {
    // WAiNK Scanner / the game's vehicle scan is driven by control 0xBD38566B (D-pad Up).
    constexpr uint32_t kScanControl = 0xBD38566Bull;
    PAD::ENABLE_CONTROL_ACTION(0, kScanControl, TRUE);
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, kScanControl, 1.f);
    util::notify("%s", "已发送游戏车辆扫描按键：原版在步行时用，装 WAiNK 插件时车内可用。");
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
        m.action("打开游戏原生车辆扫描面板", "发送游戏自己的车辆扫描按键（0xBD38566B）。", [] { triggerNativeScanPanel(); });
        return;
    }
    m.info("综合评级（1000 分制）", "取公路/越野两套原生评级中的较高者，最高 1000。",
           [o = r.overall] { return util::fmt("%d / 1000", o); });
    m.info("公路评级", "游戏原生柏油路评级（0–1000）。", [s = r.road] { return util::fmt("%d", s); });
    m.info("越野评级", "游戏原生越野评级（0–1000）。", [s = r.offroad] { return util::fmt("%d", s); });
    m.info("速度", "原生条形值（0–10）。", [x = r.bars.speed] { return util::fmt("%.1f", x); });
    m.info("加速", "原生条形值（0–10）。", [x = r.bars.acceleration] { return util::fmt("%.1f", x); });
    m.info("柏油路操控", "原生条形值（0–10）。", [x = r.bars.asphalt] { return util::fmt("%.1f", x); });
    m.info("越野操控", "原生条形值（0–10）。", [x = r.bars.offroad] { return util::fmt("%.1f", x); });
    m.info("刚度", "原生条形值（0–10）。", [x = r.bars.strength] { return util::fmt("%.1f", x); });
    loadRatingHud();
    m.toggle("显示载具评分浮窗", &g_ratingHud, "只在打开载具（Vehicle）页面时，在右下角显示当前车辆的评分。默认开启。", [] { saveRatingHud(); });
    m.toggle("避让速度表", &g_ratingAvoidSpeedo, "速度表在右下角时，把评分浮窗向上让开。", [] { saveRatingHud(); });
    m.toggle("避让转速表", &g_ratingAvoidTacho, "传动与声音的转速表显示时，把评分浮窗向上让开。", [] { saveRatingHud(); });
    m.toggle("简洁模式", &g_ratingCompact, "只看综合评级和公路/越野分，不显示五条细项。", [] { saveRatingHud(); });
    m.action("打开游戏原生车辆扫描面板", "发送游戏自己的车辆扫描按键（0xBD38566B）。原版在步行时可用；安装 WAiNK 插件后车内也可用。",
             [] { triggerNativeScanPanel(); });
    m.info("说明", "这组数字来自游戏原生车辆评分查询，不是把配件字段估算成 0–100。");
}

}  // namespace rework
