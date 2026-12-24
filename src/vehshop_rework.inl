// Kerosene - Mod Shop rework: colours, stance & wheels, style library, random and preview.
// Included by vehshop.cpp inside namespace vshop { namespace { ... } } after smartsuite_ui.inl.
// Shared state/change-list build on smartsuite (Change / applySmart / undo / preview) and on the pure
// rules in vehshop_colour.h and vehgeom.h.  Hovering, menu refresh, tab changes and Back never write.
#include "vehshop_colour.h"
#include "vehgeom.h"
namespace rework {
using namespace smartsuite;
using namespace vshop_colour;
bool g_inited = false;
ColourIndex g_colourIndex;
void init() {
    if (g_inited) return;
    g_inited = true;
    smart::loadTable();
    g_colourIndex.build(smart::g_table);
    util::log("mod shop rework: colour index %zu preset rows", g_colourIndex.rows().size());
}
// ---- colour read with short failure retry (a failed -1 must not stick for the session) ----
struct ColourCache { int32_t value = -1; double at = 0; bool tried = false; };
std::map<uint32_t, ColourCache> g_colourCache;
int32_t itemColourCached(uint32_t item, bool force = false) {
    if (!item) return -1;
    const double now = util::now();
    auto it = g_colourCache.find(item);
    const double retry = 2.5;   // short failure retry window
    if (!force && it != g_colourCache.end() && it->second.tried && (it->second.value >= 0 || now < it->second.at)) return it->second.value;
    uint8_t r = 0, g = 0, b = 0;
    const bool ok = vmods::itemColour(item, &r, &g, &b);
    ColourCache c;
    c.value = ok ? int32_t((r << 16) | (g << 8) | b) : -1;
    c.at = now + retry;
    c.tried = true;
    g_colourCache[item] = c;
    return c.value;
}
Rgb rgbOfItem(uint32_t item, bool* known = nullptr) {
    const int32_t c = itemColourCached(item);
    if (known) *known = c >= 0;
    if (c < 0) return Rgb{};
    return Rgb{(c >> 16) & 255, (c >> 8) & 255, c & 255};
}
bool rgbOf(uint32_t item, Rgb* out) {
    const int32_t c = itemColourCached(item);
    if (c < 0) return false;
    *out = Rgb{(c >> 16) & 255, (c >> 8) & 255, c & 255};
    return true;
}
void clearColourCache() { g_colourCache.clear(); }
// Snapshot of the fitted values of the colour-relevant slots for the current vehicle.
void readColourActual(const Vehicle& v, std::map<uint32_t, int64_t>* out) {
    out->clear();
    for(auto s:{0xACE68306u,0x7F520968u,0x05271C29u,0x68DBE4F2u,0x69D2023Bu})(*out)[s]=readSlot(v,s);
    for (uint32_t s : {kPaintPrimary, kPaintSecondary, kPaintSecondaryAlt, kPaintThird, kPaintFourthActual,
                       kPaintFifthActual, kPresetPrimary, kPresetSecondary, kPresetThird, kPresetFourth, kPresetFifth}) {
        (*out)[s] = readSlot(v, s);
    }
}
std::string colourWordForItem(uint32_t item) {
    Rgb c = rgbOfItem(item);
    if (!c.valid()) return "暂未读到颜色";
    return colourNameZh(c);
}
// ---- locks migration: new configs default geometry adjustable; old g_perfProtect/g_allowSusp do not disable stance ----
void migrateLocksOnce() {
    loadLocks();
    const std::wstring path = locksPath();
    util::Ini ini;
    readSmartIni(ini,path);
    if(ini.get("schema","")=="2")return;
    g_perfProtect=false;g_allowSusp=true;saveLocks();
}
bool geometryAllowed() { return !g_locks.suspension; }
void unlockSuspensionForPage() {
    if (g_locks.suspension) {
        g_locks.suspension = false;
        saveLocks();
        util::notify("%s", smart::zh() ? "已解除悬挂/几何锁，可调整姿态。" : "Suspension/geometry lock released.");
    }
}
// ---- colour state for the paint page: unified resolution, never "None" for a real applied colour ----
struct PaintState {
    uint32_t presetSlot = 0;
    ColourIndex::Resolution res;
    Rgb primary, secondary;
    bool primaryKnown = false, secondaryKnown = false;
    uint32_t presetItem = 0;
};
void readPaintState(const Vehicle& v, uint32_t presetSlot, PaintState* out) {
    init();
    std::map<uint32_t, int64_t> actual;
    readColourActual(v, &actual);
    const uint32_t presetRead = actual.count(presetSlot) && actual[presetSlot] > 0 ? uint32_t(actual[presetSlot]) : 0u;
    const bool verifying = busyWith(v) || verifyBusy(v);
    out->presetSlot = presetSlot;
    out->res = g_colourIndex.resolve(presetSlot, presetRead, actual, car(false).readable, verifying,
                                     [](uint32_t item, Rgb* c) { return rgbOf(item, c); });
    out->primary = out->res.primary;
    out->secondary = out->res.secondary;
    out->primaryKnown = out->res.primaryKnown;
    out->secondaryKnown = out->res.secondaryKnown;
    out->presetItem = out->res.presetItem;
}
std::string paintStateWord(const PaintState& ps) {
    switch (ps.res.status) {
    case ColourIndex::Resolution::FullSet: return "已装整套";
    case ColourIndex::Resolution::PrimaryMatchOnly: return "颜色吻合，其他效果未确认";
    case ColourIndex::Resolution::SameColourDifferentKit: return "颜色相同，套件不同";
    case ColourIndex::Resolution::CustomColour: return "已改为自选色";
    case ColourIndex::Resolution::Verifying: return "正在核对";
    case ColourIndex::Resolution::Unread: return "暂未读到";
    case ColourIndex::Resolution::NotAvailable: return "本车无此部位";
    case ColourIndex::Resolution::NoColour: return "暂未读到当前漆色";
    case ColourIndex::Resolution::Ambiguous: return "正在确认是哪一套";
    default: return "暂未读到颜色";
    }
}
// Primary paint swatch bytes: 0xRRGGBBAA, unknown transparent 0.
uint32_t paintSwatch(const Vehicle& v, uint32_t slot) {
    const int64_t item = readSlot(v, slot);
    if (item <= 0) return 0;
    const Rgb c = rgbOfItem(uint32_t(item));
    return c.swatch();
}
uint32_t itemSwatch(uint32_t item) { return rgbOfItem(item).swatch(); }
// ---- colour descriptions ----
std::string colourDescPrimary(const Vehicle& v) {
    const int64_t cur = readSlot(v, kPaintPrimary);
    if (cur < 0) return "主色暂未读到，可稍后刷新或继续选色。";
    if (cur == 0) return "当前没有主色。选择下方配色会写入主色槽。";
    const Rgb c = rgbOfItem(uint32_t(cur));
    return "当前" + colourWordForItem(uint32_t(cur)) + (c.valid() ? "（" + c.hex() + "）" : "") + "。只改车身主色，副色与贴花不变。";
}
// ---- shared change list helpers ----
Change makeChange(uint32_t slot, uint32_t item, bool any, const std::string& why) {
    return Change{slot, item, any, why};
}
// Colour candidates for a slot from the car's own listed parts, with Rgb.
struct ColourCand { uint32_t item; Rgb rgb; };
std::vector<ColourCand> colourCandidates(uint32_t slot) {
    std::vector<ColourCand> out;
    for (uint32_t id : listed(slot)) {
        if (!id||!fitsModel(game::vehicle(),id)) continue;
        const Rgb c = rgbOfItem(id);
        if (c.valid()) out.push_back({id, c});
    }
    return out;
}
// 12 original colour palettes (target Rgb; actual nearest part chosen per car; over delta limit keeps the
// item and warns).
struct PaletteDef {
    const char* key; const char* zh; const char* en;
    int pr, pg, pb;       // primary target Rgb
    int sr, sg, sb;       // secondary target Rgb
    const char* zhDesc; const char* enDesc;
};
inline const std::vector<PaletteDef>& palettes() {
    static const std::vector<PaletteDef> k = {
        {"blackknight", "黑武士", "Black knight", 9, 10, 12, 25, 27, 31, "低亮度低饱和黑色主副漆，不会用深红或深蓝冒充。", "Low-brightness, low-saturation black; never dark red or blue disguised as black."},
        {"pearl", "珍珠白黑顶风", "Pearl white black roof", 242, 240, 233, 17, 19, 24, "珍珠白主色配深色副色；副色不一定对应车顶，按实际部位预览。", "Pearl white primary with dark secondary; secondary is not necessarily the roof."},
        {"midnight", "午夜湾岸", "Midnight bay", 16, 31, 67, 52, 60, 74, "深海蓝主色配枪灰副色。", "Deep sea blue primary with gunmetal grey secondary."},
        {"cement", "水泥灰街车", "Cement grey street", 136, 141, 145, 32, 35, 38, "水泥灰主色配炭黑副色。", "Cement grey primary with charcoal secondary."},
        {"britgreen", "英伦复古绿", "British racing green", 18, 63, 50, 201, 171, 125, "深绿主色配米棕副色，复古味道。", "Deep green primary with tan beige secondary."},
        {"seasalt", "海盐复古", "Sea salt retro", 80, 139, 138, 234, 220, 192, "海盐青主色配奶油米色副色。", "Sea-salt teal primary with cream secondary."},
        {"wine", "酒红行政", "Wine executive", 82, 24, 39, 33, 27, 29, "酒红主色配深棕副色。", "Wine red primary with dark brown secondary."},
        {"muscle", "美式宽后胎", "American wide rear", 181, 58, 31, 22, 22, 22, "橙红主色配近黑副色。", "Burnt orange primary with near-black secondary."},
        {"jdm", "日系展示低趴", "JDM show low", 104, 66, 128, 25, 22, 32, "紫色主色配深紫黑副色。", "Purple primary with dark violet-black secondary."},
        {"trackred", "赛道红", "Track red", 203, 40, 34, 32, 34, 38, "赛道红主色配深灰副色。", "Track red primary with dark grey secondary."},
        {"rallyblue", "蓝白拉力", "Blue-white rally", 25, 71, 139, 237, 234, 225, "拉力蓝主色配米白副色。", "Rally blue primary with off-white secondary."},
        {"desert", "沙漠穿越", "Desert expedition", 183, 155, 114, 50, 54, 45, "沙色主色配军绿灰副色。", "Sand primary with military green-grey secondary."},
    };
    return k;
}
// Nearest listed colour item for a slot to a target Rgb (const-base delta limit 42; beyond still returns best
// with withinLimit=false).
RgbMatch matchColour(uint32_t slot, const Rgb& target, int maxDelta = 42) {
    std::vector<std::pair<uint32_t, Rgb>> cands;
    for (const ColourCand& c : colourCandidates(slot)) cands.emplace_back(c.item, c.rgb);
    return nearestRgb(cands, target, maxDelta);
}
// ---- recommendation library shapes ----
struct StyleRecDef {
    const char* key; const char* zh; const char* en;
    const char* paletteKey;          // palette reference (nullptr: none)
    const char* stanceKey;           // stance preset reference (nullptr: none)
    const char* rimWord;             // substring to match in listed rim names (nullptr: none)
    const char* categoryHint;        // zh category hint for suitability
};
inline const std::vector<StyleRecDef>& styleRecs() {
    static const std::vector<StyleRecDef> k = {
        {"blackknight", "黑武士", "Black knight", "blackknight", "factory", "sport", "街头/豪华"},
        {"pearl", "珍珠白黑顶风", "Pearl white black roof", "pearl", "mildlow", "multispoke", "街头/豪华"},
        {"midnight", "午夜湾岸", "Midnight bay", "midnight", "mildlow", "mesh", "跑车"},
        {"cement", "水泥灰街车", "Cement grey street", "cement", "flush", "sport", "街头"},
        {"britgreen", "英伦复古绿", "British racing green", "britgreen", "factory", "classic", "复古/豪华"},
        {"seasalt", "海盐复古", "Sea salt retro", "seasalt", "factory", "classic", "复古"},
        {"wine", "酒红行政", "Wine executive", "wine", "mildlow", "multispoke", "豪华"},
        {"muscle", "美式宽后胎", "American wide rear", "muscle", "musclerear", "muscle", "肌肉车"},
        {"jdm", "日系展示低趴", "JDM show low", "jdm", "jdm", "mesh", "跑车/街头"},
        {"trackred", "赛道红", "Track red", "trackred", "touge", "race", "竞技/跑车"},
        {"rallyblue", "蓝白拉力", "Blue-white rally", "rallyblue", "rally", "sport", "拉力/越野"},
        {"desert", "沙漠穿越", "Desert expedition", "desert", "expedition", "off-road", "越野/SUV"},
    };
    return k;
}
const PaletteDef* paletteByKey(const std::string& key) {
    for (const auto& p : palettes()) if (key == p.key) return &p;
    return nullptr;
}
const vehgeom::StancePresetDef* stanceByKey(const std::string& key) {
    for (const auto& d : vehgeom::stancePresets()) if (key == d.key) return &d;
    return nullptr;
}
const StyleRecDef* styleByKey(const std::string& key) {
    for (const auto& d : styleRecs()) if (key == d.key) return &d;
    return nullptr;
}
// ---- stance build on the current car ----
vehgeom::StanceCar currentStanceCar(const Vehicle& v) {
    vehgeom::StanceCar car;
    const Car& cc = ::vshop::car(false);
    car.listedSlots = cc.slots;
    car.suspensionLocked = g_locks.suspension;
    auto cat=util::lower(categoryOf());
    for(std::string word:{"boat","plane","heli","bicycle","motorcycle","train"})if(cat.find(word)!=std::string::npos)car.listedSlots.clear();
    car.fits = [v](uint32_t item) {const auto* d=smart::dataOf(item);return d&&listedFor(v,d->slot,item)&&fitsModel(v,item);};
    for (uint32_t s : {kSusp, kRideFront, kRideRear, kTrack, 0x45331854u, 0x7C20A488u, kWheelWidth, 0x5B3D6626u, 0x3E67C803u,
                       kCamber, 0xF75A745Au, 0x96C92330u, kOffset, 0x53C722E4u, 0x3DB98196u, 0x8B99C9BCu, 0xE2CC7268u, 0x79259AC6u,
                       kRimSize}) {
        car.current[s] = readSlot(v, s);
    }
    return car;
}
// Convert a vehgeom plan into a smart Change list (with explanatory why), applying locks via lockFilter.
std::vector<Change> stanceChanges(const Vehicle& v, const vehgeom::StancePlan& plan, std::vector<std::string>* notes) {
    std::vector<Change> out;
    for (const auto& c : plan.changes) {
        if (!c.item) continue;
        if (!listedFor(v, c.slot, c.item)||readSlot(v,c.slot)<0) continue;
        out.push_back({c.slot, c.item, false, c.why});
    }
    if (notes) *notes = plan.notes;
    return lockFilter(out);
}
void ensureStanceHeight(Vehicle v,const vehgeom::StancePresetDef& sp,std::vector<Change>& changes,std::vector<std::string>& notes){
    if(g_locks.suspension||tyreFamily()!=1)return;
    for(auto& c:changes)if(c.slot==kSusp||c.slot==kRideFront||c.slot==kRideRear)return;
    std::string key=sp.key;
    if(key=="factory"){notes.push_back("原厂精致保留当前高度。");return;}
    float h=key=="expedition"?.12f:key=="rally"?.045f:key=="jdm"?-.07f:key=="widebody"?-.04f:-.025f;
    targetHeight(v,h,changes,notes);
}
// ---- 12 outfit styles: import the 15 old style names mapped by key where possible, without duplicating ----
std::string styleListTitle(const StyleRecDef& d) { return d.zh; }
// ---- random helpers ----
bool g_rngSeeded = false;
uint64_t g_rng = 0;
void seedRandom(uint64_t fixedSeed = 0) {
    g_rng = fixedSeed ? fixedSeed : (uint64_t(GetTickCount64()) ^ (uint64_t(rand()) << 32));
    g_rngSeeded = true;
}
uint32_t rngNext() {
    if (!g_rngSeeded) seedRandom();
    g_rng ^= g_rng >> 12; g_rng ^= g_rng << 25; g_rng ^= g_rng >> 27;
    return uint32_t((g_rng * 2685821657736338717ULL) >> 32);
}
int rngPick(int n) { return n <= 1 ? 0 : int(rngNext() % uint32_t(n)); }
// ---- random stance: street/track/show/offroad ----
struct RandStanceDef { const char* key; const char* zh; const char* en; int maxAmp; bool show, offroad; };
inline const std::vector<RandStanceDef>& randStances() {
    static const std::vector<RandStanceDef> k = {
        {"light", "轻微", "Light", 1, false, false},
        {"street", "街道", "Street", 2, false, false},
        {"show", "展示", "Show", 3, true, false},
        {"offroad", "越野", "Off-road", 2, false, true},
    };
    return k;
}
std::map<std::string, int> g_lastRandomStance;
int g_randStanceMode = 1;   // 0 light, 1 street, 2 show, 3 offroad
vehgeom::StanceSpec randomStanceSpec(const std::string& modeKey, uint64_t seed, const std::string& avoidKey = "") {
    seedRandom(seed);
    const RandStanceDef* mode = &randStances()[1];
    for (const auto& d : randStances()) if (modeKey == d.key) mode = &d;
    vehgeom::StanceSpec spec;
    const bool offroad = mode->offroad, show = mode->show;
    const int amp = mode->maxAmp;
    auto pick = [&](int lo, int hi) { return lo + rngPick(hi - lo + 1); };
    // Bounded choices: street stays mild; show may go lower; offroad raises.
    const int hf = offroad ? pick(1, std::max(1, amp)) : -pick(0, amp);
    const int hr = offroad ? hf + pick(0, 1) : -pick(0, amp);
    spec.heightF = {true, hf}; spec.heightR = {true, hr};
    if (show) {
        spec.camberF = {true, -pick(0, 2)}; spec.camberR = {true, -pick(1, 3)};
    }
    spec.trackF = {true, pick(0, amp)}; spec.trackR = {true, pick(0, amp)};
    if (!show&&!offroad){spec.widthF={true,pick(0,1)};spec.widthR={true,pick(0,amp)};}
    if (show || offroad) spec.widthF = {true, pick(0, 1)};
    if (show || offroad) spec.widthR = {true, pick(0, 2)};
    if (offroad) { spec.widthF.steps = 1; spec.widthR.steps = 1; }
    if (show) spec.offsetF = {true, pick(0, 1)};
    (void)avoidKey;
    return spec;
}
// ---- colour random: pick a palette or a free Rgb target, at least one colour slot changed ----
struct ColourPlan { std::vector<Change> changes; std::string chosen; std::vector<std::string> notes; };
ColourPlan paletteChanges(const Vehicle& v, const PaletteDef& p, bool applyPrimary = true, bool applySecondary = true,
                          bool anyPart = false) {
    ColourPlan plan;
    if(g_locks.paint){plan.notes.push_back("已锁定车漆。");return plan;}
    auto add=[&](uint32_t slot,Rgb goal,std::string name){
        std::vector<std::pair<uint32_t,Rgb>> pool;
        for(const auto& c:colourCandidates(slot)){
            if(std::string(p.key)=="blackknight"){
                int high=std::max({c.rgb.r,c.rgb.g,c.rgb.b});
                if(high>48||high-std::min({c.rgb.r,c.rgb.g,c.rgb.b})>14)continue;
            }
            pool.emplace_back(c.item,c.rgb);
        }
        auto match=nearestRgb(pool,goal,42);
        if(!match.withinDelta||!match.found){plan.notes.push_back(name+"没有足够接近的漆色，保留原色。");return;}
        plan.changes.push_back({slot,match.item,anyPart,name+" · "+colourNameZh(match.actual)});
        plan.chosen+=name+" "+colourNameZh(match.actual)+" ";
    };
    if(applyPrimary)add(kPaintPrimary,{p.pr,p.pg,p.pb},"主色");
    if(applySecondary)add(listed(kPaintSecondary).empty()?kPaintSecondaryAlt:kPaintSecondary,{p.sr,p.sg,p.sb},"副色");
    plan.changes=lockFilter(plan.changes);return plan;
}
// Random rim style: choose from rimChoices excluding the current one, avoiding immediate repeat when possible.
uint32_t randomRimChoice(const Vehicle& v, uint32_t avoid) {
    std::vector<uint32_t> rims = rimChoices(v);
    if (rims.empty()) return 0;
    std::vector<uint32_t> cands;
    for (uint32_t r : rims) if (r != avoid) cands.push_back(r);
    if (cands.size() < 2) { if (cands.empty()) cands = rims; }
    return cands[size_t(rngPick(int(cands.size())))];
}
// Random whole style: pick a style rec (avoiding the previous one when possible), compose palette + stance + rim.
struct RandStylePlan {
    std::string styleKey, styleZh;
    std::vector<Change> changes;
    std::vector<std::string> notes;
    bool keepPaint = false, keepStance = false, keepRims = false;
    std::string paintDesc, stanceDesc, rimDesc;
};
RandStylePlan randomStylePlan(const Vehicle& v, const std::string& avoidKey, bool keepPaint, bool keepStance, bool keepRims,const StyleRecDef* fixed=nullptr) {
    RandStylePlan out;
    const auto& recs = styleRecs();
    std::vector<const StyleRecDef*> cands;
    for (const auto& r : recs) if (avoidKey.empty() || avoidKey != r.key) cands.push_back(&r);
    if (cands.empty()) for (const auto& r : recs) cands.push_back(&r);
    const StyleRecDef* sd = fixed?fixed:cands[size_t(rngPick(int(cands.size())))];
    out.styleKey = sd->key; out.styleZh = sd->zh;
    out.keepPaint = keepPaint; out.keepStance = keepStance; out.keepRims = keepRims;
    if (!keepPaint && sd->paletteKey) {
        if (const PaletteDef* p = paletteByKey(sd->paletteKey)) {
            const ColourPlan cp = paletteChanges(v, *p);
            out.paintDesc = cp.chosen;
            for (const auto& ch : cp.changes) out.changes.push_back(ch);
            for (const auto& n : cp.notes) out.notes.push_back(n);
        }
    }
    if(!keepStance&&(g_perfProtect||!g_allowSusp))out.notes.push_back("姿态已受保护，可在整车风格页调整。");
    if (!keepStance && !g_perfProtect && g_allowSusp && sd->stanceKey) {
        if (const vehgeom::StancePresetDef* sp = stanceByKey(sd->stanceKey)) {
            const vehgeom::StancePlan plan = vehgeom::buildStance(smart::g_table, currentStanceCar(v), vehgeom::specOf(*sp));
            std::vector<std::string> notes;
            std::vector<Change> changes = stanceChanges(v, plan, &notes);
            ensureStanceHeight(v,*sp,changes,notes);
            for (const auto& ch : changes) out.changes.push_back(ch);
            for (const auto& n : notes) out.notes.push_back(n);
            int n = 0;
            for (const auto& ch : changes) if (ch.slot == kRideFront || ch.slot == kRideRear || ch.slot == kSusp || ch.slot == kTrack || ch.slot == 0x45331854u || ch.slot == 0x7C20A488u || ch.slot == kWheelWidth || ch.slot == 0x22102152u || ch.slot == 0xF75A745Au || ch.slot == 0x96C92330u) ++n;
            out.stanceDesc = std::string(sp->zh, std::char_traits<char>::length(sp->zh)) + (n ? "（可调几何）" : "（本车无适配姿态件）");
        }
    }
    if (!keepRims && sd->rimWord && !g_locks.rim) {
        uint32_t chosen = 0;
        for (uint32_t id : rimChoices(v)) {
            const std::string nm = util::lower(rawName(id));
            if (nm.find(sd->rimWord) != std::string::npos) { chosen = id; break; }
        }
        if (!chosen && !fixed) {
            chosen = randomRimChoice(v, 0);
            if (chosen) out.notes.push_back("没有匹配风格的轮毂，已从本车可用轮毂中选一项。");
        }
        if (chosen) out.changes.push_back({kRims, chosen, false, "轮毂·" + std::string(sd->zh)});
        out.rimDesc = chosen ? partName(chosen) : "沿用当前轮毂";
    }
    if(fixed&&!keepPaint&&!keepRims&&!keepStance&&!g_perfProtect&&g_allowSusp&&!g_locks.suspension){
        std::string key=sd->key;
        int n=key=="desert"?1:key=="rallyblue"?4:key=="muscle"?16:key=="trackred"?19:key=="wine"||key=="seasalt"||key=="britgreen"?10:13;
        addTyre(v,n,n==1?4:n==4?7:10,true,out.changes,out.notes);
    }
    if (out.changes.empty()) out.notes.push_back("这辆车没有可核对的搭配件，未改动。");
    // de-duplicate by slot preserving first
    std::vector<Change> uniq;
    for (const auto& c : out.changes) {
        bool seen = false;
        for (const auto& u : uniq) if (u.slot == c.slot) seen = true;
        if (!seen) uniq.push_back(c);
    }
    out.changes = uniq;
    return out;
}
// ============================================================================================
// UI pages
// ============================================================================================
int g_paintPage = -1, g_paintPresets = -1, g_paintCurrent = -1, g_paintCustom = -1, g_paintFinish = -1, g_paintDecal = -1;
int g_paintColourPick = -1;
int g_stancePage = -1, g_stancePresets = -1, g_stanceCurrent = -1, g_stanceAxle = -1, g_stanceRims = -1;
int g_stylePage = -1, g_styleAll = -1, g_randomPage = -1, g_randomStyle = -1;
int g_reworkPreview = -1;
bool g_showDetail = false;
int g_colourFamily = 0;   // Family
// Current vehicle guard for every page build/action.
bool haveCar(const Vehicle& v) { return game::exists(v); }

bool isPaint(uint32_t s){
    return isPresetSlot(s)||s==kPaintPrimary||s==kPaintSecondary||s==kPaintThird||s==kPaintFourthActual||s==kPaintFifthActual||
        s==kPaintSecondaryAlt||s==0x607F6345u||s==0x7E462AECu;
}
std::string paintTitle(uint32_t s){
    if(s==kPaintPrimary)return "主色 · 车身底漆";
    if(s==kPaintSecondary)return "副色 · 局部分色";
    if(s==kPaintThird)return "第三色 · 珠光或局部";
    if(s==kPresetPrimary)return "主色预调漆 · 车身";
    if(s==kPresetSecondary)return "副色预调漆 · 局部";
    if(s==kPresetThird)return "第三色预调漆 · 珠光";
    if(s==kPaintSecondaryAlt)return "副色漆（其他款式）";
    if(s==kPaintFifthActual)return "第五色";
    return slotName(s);
}
uint32_t baseSlot(uint32_t slot){return isPresetSlot(slot)?primarySlotOfPreset(slot):slot;}
uint32_t baseId(uint32_t slot,uint32_t item){
    if(!isPresetSlot(slot))return item;
    if(auto* r=g_colourIndex.row(item))for(auto c:r->direct)if(c.slot==baseSlot(slot))return c.item;
    return 0;
}
std::string shortColour(int64_t id){return id>0?colourWordForItem(uint32_t(id)):id==0?"原厂配色":"暂未读到";}
std::string paintArea(uint32_t slot){
    switch(baseSlot(slot)){
    case kPaintPrimary:return "主色通常覆盖车身大面。贴膜、涂装可能盖住底漆。";
    case kPaintSecondary:case kPaintSecondaryAlt:return "副色只影响分色区域，部分车型看不到。整车换色请选主色。";
    case kPaintThird:return "第三色多用于珠光反射或局部，换个角度观察。";
    case kPaintFourthActual:case kPaintFifthActual:return "仅部分车型使用这层分色，具体位置看试装。";
    case 0x607F6345u:return "只改轮毂配色，部分轮毂不支持。";
    case 0x7E462AECu:return "只影响内饰配色。";
    default:return "色块表示配件底色。";
    }
}
void colourLink(ui::Menu& m,Vehicle v,uint32_t slot){
    if(listed(slot).empty())return;
    auto cur=readSlot(v,baseSlot(slot));
    std::string status;
    if(isPresetSlot(slot)){PaintState ps;readPaintState(v,slot,&ps);status=paintStateWord(ps)+"。";}
    std::string other;
    if(baseSlot(slot)!=kPaintPrimary)other=" 主色底漆："+shortColour(readSlot(v,kPaintPrimary))+"。";
    else if(readSlot(v,0x805D8F10u)>0||readSlot(v,0x46268FEEu)>0)other=" 检测到涂装层。";
    m.link(paintTitle(slot),slotPageId(),paintArea(slot)+" 这层底色："+shortColour(cur)+"。"+other+status,[slot]{g_slot=slot;g_colourFamily=0;})
     .val([cur]{return shortColour(cur);}).swatch([cur]{return cur>0?itemSwatch(uint32_t(cur)):0u;});
}
int paintChoice=0;
void colourRows(ui::Menu& m,Vehicle v,uint32_t slot){
    init();
    const bool kit=isPresetSlot(slot);
    const auto actual=baseSlot(slot);
    auto now=readSlot(v,actual);
    PaintState state;
    if(kit)readPaintState(v,slot,&state);
    m.title=paintTitle(slot);
    m.info("已装底色",paintArea(slot)+" 色块只表示这一层。",
        [now]{return shortColour(now);}).swatch([now]{return now>0?itemSwatch(uint32_t(now)):0u;});
    if(kit)m.list("更换范围",&paintChoice,{"预调套装","只换底色"},"套装会同时替换配套效果。无法安全还原时只预览底色。",[]{ui::refresh();});
    m.list("色系",&g_colourFamily,{"全部","黑白灰","红橙","黄绿","蓝紫","棕米","其他"},"只筛选列表，不改车。",[]{ui::refresh();});
    m.action("重新读取颜色","颜色加载不全时重查本车目录。",[]{clearColourCache();ui::refresh();});
    std::map<uint32_t,int64_t> known;
    auto readable=[&](uint32_t s){if(!known.count(s))known[s]=readSlot(v,s);return known.at(s)>=0;};
    int count=0;
    for(auto id:listed(slot)){
        const auto child=baseId(slot,id);
        auto rgb=rgbOfItem(child);
        if(g_colourFamily && int(familyOf(rgb))!=g_colourFamily)continue;
        ++count;
        auto name=colourNameZh(rgb);
        const auto original=partName(id);
        auto pos=original.find('#');
        if(pos!=std::string::npos)name+=" · "+original.substr(pos);
        else if(!rgb.valid())name+=" · "+std::to_string(count);
        bool same=now>0&&now==int64_t(child);
        bool full=kit&&state.presetItem==id&&state.res.status==ColourIndex::Resolution::FullSet;
        std::string desc=paintTitle(slot)+"："+shortColour(now)+" → "+colourNameZh(rgb)+"。"+paintArea(slot);
        if(kit)desc+=paintChoice?"只换底色。":"含配套效果。";
        desc+="A 确认，再按还原，B 放弃。";
        if(ui::settings.compareDetail)desc+=" "+original+" "+rgb.hex();
        const auto key="paint"+std::to_string(slot)+"/"+std::to_string(id)+"/"+std::to_string(kit?paintChoice:0);
        auto make=[v,slot,id,actual,child,kit,baseOnly=paintChoice,&readable]{
            std::vector<Change> changes;
            auto safe=[&](uint32_t s,uint32_t i){return i&&listedFor(v,s,i)&&fitsModel(v,i)&&readable(s);};
            if(kit&&!baseOnly){
                const auto* r=g_colourIndex.row(id);
                bool ok=r&&!r->cycle&&r->missing.empty()&&!r->direct.empty();
                if(ok)for(auto e:r->direct){
                    if(!safe(e.slot,e.item)){ok=false;break;}
                    changes.push_back({e.slot,e.item,false,"预调漆配套效果"});
                }
                if(!ok)changes.clear();
            }
            if(changes.empty()&&safe(actual,child))changes.push_back({actual,child,false,"单独换色"});
            return changes;
        };
        auto changes=make();
        if(changes.empty()||lockFilter(changes).size()!=changes.size()){
            m.info(name,"部位已锁定或无法核对配件，保留当前颜色。",[]{return "暂不可用";}).swatch([rgb]{return rgb.swatch();});continue;
        }
        if(kit&&!paintChoice&&changes.size()==1)desc=paintArea(slot)+" 配套效果无法核对，只换底色。A 确认，再按还原。";
        m.action(name,desc,live::pick(v,key,paintTitle(slot),[changes]{return changes;})).val([same,full,kit,key]()->std::string{
            if(live::trial.key==key)return "试装中";
            return full?"已装整套":same?(kit?"底色匹配":"已安装"):"";
        }).swatch([rgb]{return rgb.swatch();});
    }
    if(!count)m.info("没有匹配的颜色","换个色系或选择全部。");
}
int stylePageId(){return g_stylePage;}
void buildPaint(ui::Menu& m){
    init();m.title="车漆与涂装";auto v=game::vehicle();if(!game::exists(v))return;car(false);
    for(auto s:{kPaintPrimary,kPaintSecondary,kPaintThird})if(!listed(s).empty())colourLink(m,v,s);
    m.info("选黑色后仍有别的颜色？","主色决定大面积底漆。副色只改局部，第三色可能改变反光。整车贴膜可盖住底漆，材质也会影响观感。");
    live::List dark;
    std::string note;
    for(auto s:{kPaintPrimary,listed(kPaintSecondary).empty()?kPaintSecondaryAlt:kPaintSecondary,kPaintThird}){
        int best=10000;uint32_t id=0;
        for(auto c:colourCandidates(s)){
            auto rgb=c.rgb;int high=std::max({rgb.r,rgb.g,rgb.b}),low=std::min({rgb.r,rgb.g,rgb.b});
            int score=high+2*(high-low);
            if(high<=28&&high-low<=5&&score<best){best=score;id=c.item;}
        }
        if(id&&readSlot(v,s)>=0){
            dark.push_back({s,id,false,"黑色底漆"});
            note+=(s==kPaintPrimary?"主色":s==kPaintThird?"第三色":"副色")+std::string(" ")+colourWordForItem(id)+"。";
        }
    }
    if(!dark.empty()&&dark.front().slot==kPaintPrimary&&!g_locks.paint)
        m.action("黑色搭配 · 保留涂装",note+"仅改列出的颜色，保留贴膜和材质。A 确认，再按还原。",live::pick(v,"dark","黑色搭配",[dark]{return dark;}));
    m.link("推荐配色",g_paintPresets,"12 套搭配，可以分别换主色、副色或一起换。");
    m.link("预调漆与当前状态",g_paintCurrent,"预调漆是底色和配套效果的组合。主色管车身，副色管局部，第三色可能影响反光。");
    m.link("单色与自定义调色",g_paintCustom,"选主副色、珠光、轮毂或内饰配色，或用红绿蓝滑块调色。");
    m.link("材质与珠光",g_paintFinish,"更换漆面效果，色块只表示底色。");
    m.link("涂装、条纹与贴花",g_paintDecal,"主层涂装、第二层图案和局部贴纸。");
    m.link("高级漆面单件",paintRawPage(),"按原始部位浏览全部车漆与装饰。",pickRawPaint);
}
int pairMode=0;
void buildPaintPresets(ui::Menu& m){
    auto v=game::vehicle();if(!game::exists(v))return;car(false);m.title="推荐配色";
    m.list("应用范围",&pairMode,{"主副色","仅主色","仅副色"},"只更换所选颜色，其他部位保留。",[]{ui::refresh();});
    for(auto& p:palettes()){
        Rgb a{p.pr,p.pg,p.pb},b{p.sr,p.sg,p.sb};
        auto plan=paletteChanges(v,p,pairMode!=2,pairMode!=1);
        std::string note=plan.chosen;for(auto& t:plan.notes)note+=t;
        if(plan.changes.empty()){m.info(p.zh,note.empty()?"本车无匹配颜色。":note,[]{return "不可用";});continue;}
        m.action(p.zh,note+" 选中试色，A 确认，再按还原。",live::pick(v,"pair"+std::string(p.key)+std::to_string(pairMode),p.zh,[changes=plan.changes]{return changes;})).val([a,b]{return colourNameZh(a)+" / "+colourNameZh(b);}).swatch([a,b]{return pairMode==2?b.swatch():a.swatch();});
    }
}
void buildPaintCurrent(ui::Menu& m){
    auto v=game::vehicle();if(!game::exists(v))return;car(false);m.title="预调漆与当前状态";
    for(auto s:{kPresetPrimary,kPresetSecondary,kPresetThird,kPresetFourth,kPresetFifth})colourLink(m,v,s);
    if(!m.items.empty())m.info("怎么看当前颜色？","色块来自各层漆料。主色看车身，副色看局部，第三色看反光。已装整套只表示对应配件吻合。");
    if(m.items.empty())m.info("暂无预调漆","本车未列出预调漆，可以尝试单色调色。");
}
void buildPaintCustom(ui::Menu& m){
    auto v=game::vehicle();if(!game::exists(v))return;car(false);m.title="单色与自定义调色";
    m.link("红绿蓝调色",g_paintColourPick,"调节目标色，查看本车最接近的可用颜色。");
    for(auto s:{kPaintPrimary,kPaintSecondary,kPaintSecondaryAlt,kPaintThird,kPaintFourthActual,kPaintFifthActual,0x607F6345u,0x7E462AECu})colourLink(m,v,s);
}
int pickR=128,pickG=128,pickB=128,pickSide=0;
void buildColourPick(ui::Menu& m){
    auto v=game::vehicle();if(!game::exists(v))return;car(false);m.title="自定义调色";
    auto refresh=[]{ui::refresh();};
    const auto top=m.items.size();
    m.list("调色部位",&pickSide,{"主色","副色","第三色"},"选定部位后调节红绿蓝，A 确认，B 放弃试色。",refresh);
    auto slot=pickSide==0?kPaintPrimary:pickSide==1?(listed(kPaintSecondary).empty()?kPaintSecondaryAlt:kPaintSecondary):kPaintThird;
    auto cur=readSlot(v,slot);
    Rgb goal{pickR,pickG,pickB};
    auto best=matchColour(slot,goal);
    auto chosen=live::pick(v,"rgb"+std::to_string(slot)+"/"+std::to_string(best.item),paintTitle(slot),[slot,best]{
        if(!best.found)return live::List{};
        return live::List{{slot,best.item,false,"自定义调色"}};
    });
    std::string msg=paintArea(slot)+" 目标："+colourNameZh(goal)+"。";
    msg+=best.found?"可装："+colourNameZh(best.actual)+"。":"无匹配颜色。";
    if(best.found&&!best.withinDelta)msg+="色差较大。";
    for(auto p:{std::make_pair("红",&pickR),std::make_pair("绿",&pickG),std::make_pair("蓝",&pickB)}){
        m.integer(p.first,p.second,0,255,1,"%d",msg+"左右试色，A 确认，再按还原。",refresh).noSave().onEnter(chosen)
         .swatch([goal]{return goal.swatch();});
    }
    m.info("已装底色",paintArea(slot),[cur]{return shortColour(cur);}).swatch([cur]{return cur>0?itemSwatch(uint32_t(cur)):0u;});
    m.info("目标色","调色滑块指定的颜色，实际使用最接近的可用漆色。",[goal]{return colourNameZh(goal);}).swatch([goal]{return goal.swatch();});
    if(!best.found)m.info("没有可用漆色","请换一个调色部位。");
    else m.action("应用匹配漆色",msg+" A 确认，再按还原。",chosen).val([best]{return colourNameZh(best.actual);}).swatch([best]{return best.actual.swatch();});
    std::rotate(m.items.begin()+top,m.items.end()-1,m.items.end());
}
std::string finishName(uint32_t id){
    switch(id){
    case 0x4810C070u:return "拉丝金属";
    case 0x8F369D73u:return "纯色哑光";
    case 0x09E4B122u:return "纯色缎光";
    case 0x0A79A368u:return "变色漆";
    case 0x31CF0D5Cu:return "中粒闪粉";
    case 0x37A61856u:return "高级金属漆";
    case 0x5B2415C6u:return "大粒闪粉变色漆";
    case 0x7B31961Fu:return "亮光";
    case 0x883B9EA9u:return "细粒闪粉";
    case 0x8B847804u:return "中粒闪粉变色漆";
    case 0xA0744CA5u:return "大粒闪粉";
    case 0xB4E88FD5u:return "纯色金属漆";
    case 0xBF6AF134u:return "细粒闪粉变色漆";
    case 0xD3DC25EAu:return "平滑亮光";
    case 0xD6911BC0u:return "镀铬";
    case 0xDAD98E49u:return "缎光金属漆";
    case 0xDF0ECBE5u:return "珠光";
    case 0xE9E1B33Au:return "哑光金属漆";
    default:return partName(id);
    }
}
void buildPaintFinish(ui::Menu& m) {
    init();
    m.title = "材质与珠光";
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info("不在车内", "先坐进一辆车。"); return; }
    m.info("说明", "材质与珠光按本车实际列出的项；色块只表示底色，不代表金属/哑光/珠光效果。未知材质不靠编号猜测。");
    bool any = false;
    // Find slots whose name contains finish/pearl/material keywords, using actual slot names and listing.
    for (uint32_t s : car(true).slots) {
        if(s==kPaintThird){colourLink(m,v,s);any=true;continue;}
        const std::string nm = slotName(s);
        if (nm.find("珠光") == std::string::npos && nm.find("材质") == std::string::npos && nm.find("珍珠") == std::string::npos) continue;
        any = true;
        for (uint32_t item : listed(s)) {
            if (!fitsModel(v, item)) continue;
            if(s==shopkit::finish&&shopkit::material(item,smart::dataOf)&&apiParts()&&readSlot(v,s)==0){
                auto name=finishName(item);
                auto key="finish"+std::to_string(item);
                bool ok=!g_locks.paint;
                for(auto child:smart::dataOf(item)->children)if(readSlot(v,child.first)<0)ok=false;
                if(!ok){m.info(name,"车漆已锁定或无法读取原材质，已保留。");continue;}
                bool fitted=kitInstalled(v,s,item,0);
                m.action(name,"改变反光和表面质感，保留底色。选中试装，A 确认，再按还原，B 取消。",
                    live::pick(v,key,name,[s,item]{return live::List{{s,item,false,"漆面材质"}};}))
                    .val([key,fitted]{return live::trial.key==key?"试装中":fitted?"已安装":"";});
            }else if(auto* part=smart::dataOf(item);part&&!part->children.empty()){
                m.action(partName(item),"包含联动件，按 A 核对明细。",[v,s,item]{smartui::g_styleNote.clear();smartui::openPreview(v,{{s,item,false,"漆面套件"}},slotName(s));});
            }else m.action(slotName(s)+" · "+partName(item),"选中试装材质。A 确认，再按还原。B 放弃。",
                live::pick(v,"finish"+std::to_string(item),slotName(s),[s,item]{return live::List{{s,item,false,"材质"}};}));
        }
    }
    if (!any) m.info("本车未列出独立材质/珠光槽", "可在“车漆与涂装”的当前配色和单色调色里选择已有漆色；本车没有单独的材质槽可以核对。");
}
int patternFilter=0,patternPage=-1;uint32_t patternSlot=0;
int patternKind(uint32_t id){
    auto name=util::lower(rawName(id));auto zh=partName(id);
    if(name.find("stripe")!=std::string::npos||name.find("pinstrip")!=std::string::npos||zh.find("条纹")!=std::string::npos)return 1;
    if(name.find("full wrap")!=std::string::npos||name.find("full body")!=std::string::npos||zh.find("全车贴膜")!=std::string::npos)return 2;
    return 3;
}
void liveryRows(ui::Menu& m,Vehicle v,uint32_t slot){
    auto cur=readSlot(v,slot);
    bool hasFull=false;
    for(auto id:listed(slot))if(patternKind(id)==2){hasFull=true;break;}
    std::vector<std::string> filters={"全部","条纹","其他图案"};
    if(hasFull)filters.push_back("全车覆盖");
    if(patternFilter>=int(filters.size()))patternFilter=0;
    if(slot==0x805D8F10u||slot==0x46268FEEu)m.list("图案筛选",&patternFilter,filters,"左右切换。只有名称能确认覆盖范围的才单独归类。",[]{ui::refresh();}).noSave();
    int count=0;
    for(auto id:listed(slot)){
        auto kind=patternKind(id);
        if((patternFilter&&patternFilter!=(kind==2?3:kind==3?2:1))||!fitsModel(v,id))continue;
        ++count;
        auto title=std::string(kind==1?"条纹 · ":kind==2?"全车 · ":"")+partName(id);
        auto* d=smart::dataOf(id);
        if(slot!=0x805D8F10u&&slot!=0x46268FEEu&&kind!=1)continue;
        if(!d||!d->children.empty()||d->hasGrip()||d->hasHeight||d->hasGeo||cur<0||g_locks.paint){
            m.info(title,"无法确认独立试装或车漆锁定，保持原样。");continue;
        }
        auto key="wrap"+std::to_string(id);
        m.action(title,"按实际车身效果判断覆盖范围。选中试装，A 确认，再按恢复，B 取消。",
            live::pick(v,key,title,[slot,id]{return live::List{{slot,id,false,"涂装"}};}))
          .val([cur,id,key]{return live::trial.key==key?"试装中":cur==id?"已安装":"";});
    }
    if(!count)m.info("没有匹配项","换到全部图案查看，本车可能只提供编号。");
    if((slot==0x805D8F10u||slot==0x46268FEEu)&&cur>0&&!g_locks.paint)m.action("卸下这一层","只卸下选中的涂装层，露出下方漆面或图案。",[v,slot,cur]{
        if(game::vehicle()==v&&!hasPending(v)&&readSlot(v,slot)==cur)fit(v,slot,0,false);
    });
}
void buildPaintDecal(ui::Menu& m){
    init();m.title="涂装、条纹与贴花";
    if(!game::exists(car(true).v))return;
    for(auto slot:g_car.slots){
        if(slot==0x805D8F10u||slot==0x46268FEEu||isPaint(slot)||groupOf(slot)==0||groupOf(slot)==::vshop::kWheels)continue;
        int stripes=0;
        for(auto id:listed(slot))if(patternKind(id)==1&&partSlot(id)==slot)++stripes;
        if(stripes&&groupOf(slot)!=0&&groupOf(slot)!=::vshop::kWheels&&slot!=kWheelsSlot&&slot!=0xBCBDA116u)m.link("条纹 · "+slotName(slot),patternPage,"本车实际列出的条纹图案。可左右试装，A 确认，B 取消。",[slot]{patternSlot=slot;patternFilter=1;});
    }
    for(auto s:{0x805D8F10u,0x46268FEEu,0xCA4AD6F8u,0x22C10B34u,0xB341236Fu,0x574AC2CDu,0x12E67559u,0x24976C6Bu,0x90F3C780u,0x9D8534A4u,0x9128A436u}){
        if(listed(s).empty())continue;
        auto name=s==0x805D8F10u?std::string("主层涂装与条纹"):s==0x46268FEEu?std::string("第二层图案"):slotName(s);
        m.link(name,slotPageId(),s==0x805D8F10u?"可按条纹或全车覆盖筛选。主层不一定覆盖全车。":"具体位置取决于车型，部分图案可叠加。",[s]{g_slot=s;patternFilter=0;});
    }
    if(m.items.empty())m.info("暂无图案","本车没有列出兼容涂装。");
}
#include "shop_quick.inl"
// ---- stance page ----
void buildStance(ui::Menu& m) {
    init();
    m.title = "姿态与车轮";
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info("不在车内", "先坐进一辆车再打开姿态。"); return; }
    if (g_locks.suspension) {
        m.info("悬挂/几何已锁定", "车高、轮距、胎宽、倾角与偏距均被保留。你可以在本页解除锁定。",
               [] { return std::string("已锁定"); });
        m.action("解除悬挂/几何锁", "只解除你明确设置的悬挂锁；不影响其他锁定项。", [] { unlockSuspensionForPage(); ui::refresh(); });
    }
    m.link("推荐姿态",g_stancePresets,"日常轻低、宽体、拉力和越野等十种姿态。");
    m.link("整车风格",smartui::g_style,"按风格调整车高、车轮、胎质和配色。");
    if(!g_locks.suspension)sliders(m,false,true);
    m.link("逐档预览与前后分调", g_stanceAxle, "前轴与后轴分别选择车高、轮距、胎宽、倾角与偏距；只取本车真实可用档位。");
}
void buildStancePresets(ui::Menu& m) {
    init();
    m.title = "推荐姿态";
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info("不在车内", "先坐进一辆车。"); return; }

    for (const auto& d : vehgeom::stancePresets()) {
        const std::string key = d.key;
        m.action(d.zh, std::string(d.zhGoal) + " 按本车可用件选择；过坎可能蹭底，转向手感可能变化。保留胎质和动力。", [v, key]() {
            const vehgeom::StancePresetDef* sp = nullptr;
            for (const auto& x : vehgeom::stancePresets()) if (key == x.key) { sp = &x; break; }
            if (!sp) return;
            const vehgeom::StancePlan plan = vehgeom::buildStance(smart::g_table, currentStanceCar(v), vehgeom::specOf(*sp));
            std::vector<std::string> notes;
            std::vector<Change> changes = stanceChanges(v, plan, &notes);
            ensureStanceHeight(v,*sp,changes,notes);
            smartui::g_styleNote.clear();
            if (!notes.empty()) { std::string n; for (const auto& x : notes) n += (n.empty() ? "" : " ") + x; smartui::g_styleNote = n; }
            if (changes.empty()) { util::notify("%s", smart::zh() ? "本车没有可用且未锁定的姿态件。" : "No usable unlocked stance part."); ui::refresh(); return; }
            smartui::openPreview(v, changes, "推荐姿态 · " + std::string(sp->zh));
        });
    }
}

int axleMode=0;
void buildStanceAxle(ui::Menu& m){
    m.title="前后分调";
    auto v=game::vehicle();if(!game::exists(v))return;
    if(g_locks.suspension){m.action("解除悬挂锁","解除后可分开调车头和车尾。",[]{unlockSuspensionForPage();ui::refresh();});return;}
    m.list("调整范围",&axleMode,{"前后同步","只调前轮","只调后轮"},"左右切换。只提供全车件时，不能单改前轮或后轮。",[]{ui::refresh();});
    auto sc=currentStanceCar(v);
    using P=vehgeom::Part;
    for(P type:{P::Height,P::Track,P::Width,P::Camber,P::Offset,P::Spacer}){
        auto av=vehgeom::availability(smart::g_table,type,sc.listedSlots,sc.fits);
        const std::string key=vehgeom::partNameZh(type);
        std::vector<const std::vector<vehgeom::Entry>*> groups;
        if(axleMode==0){
            if(av.hasFront()&&av.hasRear())groups={&av.front,&av.rear};
            else if(av.hasAll())groups={&av.all};
        }else if(axleMode==1&&av.hasFront())groups={&av.front};
        else if(axleMode==2&&av.hasRear())groups={&av.rear};
        if(groups.empty()){
            m.info(key,av.hasAll()?"这辆车只能同步调"+key+"，请切到前后同步。":av.any()?"这辆车只能调整其中一端，请切换范围。":"本车没有可核对的"+key+"配件，保持原样。");continue;
        }
        for(int dir:{1,-1}){
            std::string op=type==P::Height?(dir>0?"升高":"降低"):type==P::Track||type==P::Width?(dir>0?"加宽":"收窄"):type==P::Camber?(dir>0?"向正值调":"向负值调"):(dir>0?"向外调":"向内调");
            auto title=std::string(axleMode==1?"前轮":axleMode==2?"后轮":"前后")+key+" · "+op;
            std::vector<Change> list;std::string desc;bool ok=true;
            for(auto group:groups){
                auto slot=group->front().slot;auto cur=readSlot(v,slot);
                auto* old=cur>0?smart::dataOf(uint32_t(cur)):nullptr;
                auto val=old?vehgeom::valueOf(*old,type):vehgeom::Val{cur==0,0.f};
                if(!val.ok){ok=false;desc="读不到当前"+key+"，为避免覆盖暂不调整。";break;}
                const vehgeom::Entry* next=nullptr;
                for(auto& e:*group)if((e.value-val.v)*dir>0.00001f && (!next||std::abs(e.value-val.v)<std::abs(next->value-val.v)))next=&e;
                if(!next){ok=false;desc=slotName(slot)+"在这个方向已无下一档。";break;}
                desc+=slotName(slot)+(cur==0?"从原厂位置":std::string("从 ")+smart::fmtNum(val.v))+" 调至 "+smart::fmtNum(next->value)+"。";
                list.push_back({slot,next->item,false,title});
            }
            if(!ok){m.info(title,desc);continue;}
            desc+=type==P::Height?"过低容易蹭底。":type==P::Width?"单条轮胎的宽度，胎质不变。":type==P::Track?"左右车轮之间的距离，过宽可能蹭轮拱。":type==P::Camber?"改变轮顶倾斜，可能影响转向手感。":"车轮相对安装位置变化，注意轮拱间隙。";
            m.action(title,desc,[list,title,v]{smartui::g_styleNote.clear();smartui::openPreview(v,list,title);});
        }
    }
}
void buildStanceRims(ui::Menu& m) {
    init();
    m.title = "轮毂造型";
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info("不在车内", "先坐进一辆车。"); return; }
    if (g_locks.rim) { m.info("轮毂已锁定", "解锁后才能换轮毂造型。"); return; }
    const auto currentRim=readSlot(v,kRims);
    std::set<uint32_t> seen;
    std::vector<std::pair<int,uint32_t>> rows;
    auto add=[&](uint32_t id){
        if(!id||!seen.insert(id).second)return;
        int fits=api().fits?api().fits(v,id):-1;
        int rank=apiParts()&&api().fits&&currentRim>=0&&fits==1?1:fits==0?3:2;
        rows.emplace_back(rank,id);
    };
    for(auto id:listed(kRims))add(id);
    for(auto id:kRimStyles)add(id);
    std::stable_sort(rows.begin(),rows.end(),[](auto a,auto b){return std::max(1,a.first)<std::max(1,b.first);});
    if(rows.empty())m.info("暂无轮毂","本车没有可核对的款式。");
    for(auto entry:rows){
        auto id=entry.second;int rank=entry.first;
        if(currentRim==id)rank=0;
        if(rank>=2){
            m.info(partName(id),rank==2?"未确认本车型适配情况，不自动试装。":"此款式不适配当前车型，已跳过。",
                  [rank]{return rank==2?"未确认":"不适配";});continue;
        }
        auto key="rim"+std::to_string(id);
        m.action(partName(id),"左右或上下试装，A 确认，再按 A 还原。B 放弃试装。",live::pick(v,key,"轮毂款式",[id]{
            return live::List{{kRims,id,false,"轮毂造型"}};
        })).val([rank,key]{return live::trial.key==key?"试装中":rank==0?"已安装":"可用";});
    }
}
// ---- recommendations & whole style page ----

int styleMode=0,randomMode=1;
bool keepPaint=false,keepStance=false,keepRims=false;
std::string lastStyle;
void offer(Vehicle v,const std::string& title,const std::vector<Change>& list,const std::vector<std::string>& notes,int kind){
    smartui::g_styleNote.clear();
    for(auto& n:notes){if(smartui::g_styleNote.size()>200){smartui::g_styleNote+=" 其他不可用项目也已保留。";break;}smartui::g_styleNote+=n;}
    smartui::openPreview(v,list,title,kind);
}
void reroll(int kind){
    auto v=game::vehicle();if(!game::exists(v)||hasPending(v))return;
    car(false);seedRandom();
    std::vector<Change> changes;std::vector<std::string> notes;std::string title,signature;
    static std::map<int,std::string> previous;
    for(int i=0;i<12;i++){
        changes.clear();notes.clear();signature.clear();
        if(kind==1){
            auto& p=palettes()[size_t(rngPick(int(palettes().size())))];
            auto cp=paletteChanges(v,p);changes=cp.changes;notes=cp.notes;title=std::string("随机配色 · ")+p.zh;
        }else if(kind==2){
            const auto& mode=randStances()[size_t(std::clamp(randomMode,0,3))];
            auto spec=randomStanceSpec(mode.key,g_rng);
            auto sc=currentStanceCar(v);
            auto plan=vehgeom::buildStance(smart::g_table,sc,spec);
            changes=stanceChanges(v,plan,&notes);title=std::string("随机姿态 · ")+mode.zh;
        }else if(kind==3){
            auto old=readSlot(v,kRims);auto id=g_locks.rim?0:randomRimChoice(v,old>0?uint32_t(old):0);
            if(id)changes.push_back({kRims,id,false,"只换轮毂造型"});title="随机轮毂";
        }else{
            auto p=randomStylePlan(v,lastStyle,keepPaint,keepStance,keepRims);
            changes=p.changes;notes=p.notes;lastStyle=p.styleKey;title="随机整车 · "+p.styleZh;
        }
        for(auto& c:changes)if(readSlot(v,c.slot)!=int64_t(c.item))signature+=util::fmt("%08X",c.item);
        if(!signature.empty()&&signature!=previous[kind])break;
        if(g_locks.suspension&&kind==2)break;
    }
    if(signature.empty())notes.push_back("没有可替换的项目，请检查部件锁和本车支持范围。");
    else if(signature==previous[kind])notes.push_back("未抽到其他可用搭配。");
    previous[kind]=signature;
    offer(v,title,changes,notes,kind);
}
void modeRow(ui::Menu& m){
    m.list("套用范围",&styleMode,{"整车搭配","仅外观","仅姿态","仅配色","仅轮毂"},"整车会调整车漆、姿态、轮胎和轮毂，可能影响驾驶。仅外观保留车高、轮距与胎宽。",[]{ui::refresh();});
}
void styleRow(ui::Menu& m,const StyleRecDef& sd){
    auto pd=paletteByKey(sd.paletteKey);auto st=stanceByKey(sd.stanceKey);
    std::string desc;
    if(pd&&(styleMode==0||styleMode==1||styleMode==3))desc+=pd->zhDesc;
    if(st&&(styleMode==0||styleMode==2))desc+=std::string(st->zhGoal)+" 注意离地间隙。";
    if(styleMode==0)desc+="按用途匹配轮胎。";
    if(styleMode==0||styleMode==1||styleMode==4)desc+="按风格选适配轮毂。";
    m.action(sd.zh,desc,[sd]{
        auto v=game::vehicle();if(!game::exists(v))return;
        auto plan=randomStylePlan(v,"",styleMode==2||styleMode==4,styleMode!=0&&styleMode!=2,styleMode==2||styleMode==3,&sd);
        offer(v,sd.zh,plan.changes,plan.notes,0);
    }).swatch([pd]{return pd&&styleMode!=2&&styleMode!=4?Rgb{pd->pr,pd->pg,pd->pb}.swatch():0u;});
}
void buildStylePage(ui::Menu& m){
    m.title="本车推荐与整车风格";if(!game::exists(game::vehicle()))return;car(false);
    modeRow(m);m.link("全部搭配",g_styleAll,"按风格查看全部搭配，按 A 看实际清单。");
    auto cls=vehsmart::carClassOf(categoryOf());using C=vehsmart::CarClass;
    std::vector<int> order={0,1,3};
    if(cls==C::SportsClassic)order={4,5,6};
    else if(cls==C::Sports||cls==C::Super)order={2,8,9};
    else if(cls==C::Muscle)order={7,0,3};
    else if(cls==C::SuvPickup||cls==C::Offroad)order={11,10,4};
    else m.info("通用搭配","按本车支持的部件筛选，具体变化请看预览。");
    for(int i:order)styleRow(m,styleRecs().at(i));
}
void buildStyleAll(ui::Menu& m){
    m.title="全部搭配";modeRow(m);
    int i=0;for(auto& d:styleRecs()){
        if(i==0||i==4||i==7||i==10)m.info(i==0?"街头":i==4?"复古与豪华":i==7?"运动与竞技":"拉力与越野","按 A 查看本车能实现的搭配。");
        styleRow(m,d);++i;
    }
}
void buildRandom(ui::Menu& m){
    m.title="随机改装";
    m.action("随机配色","更换主副色，不动贴花、姿态和动力。",[]{reroll(1);});
    m.action("随机姿态","随机车高、轮距、胎宽等。可能影响操控，保留轮胎抓地配置、轮毂与车漆。",[]{reroll(2);});
    m.list("姿态幅度",&randomMode,{"轻微","街道","展示","越野"},"影响随机姿态。展示容易蹭底，越野侧重升高。",[]{});
    m.action("随机轮毂","仅更换本车可用轮毂造型。",[]{reroll(3);});
    m.action("随机整车风格","搭配车漆、轮毂与姿态。下方三项只影响随机整车。",[]{reroll(4);});
    m.toggle("保留车漆",&keepPaint,"随机整车时不改漆色。",[]{});
    m.toggle("保留姿态",&keepStance,"随机整车时保留高度和车轮位置。",[]{});
    m.toggle("保留轮毂",&keepRims,"随机整车时沿用现有轮毂。",[]{});
    m.action("随机外观（仅装饰）","直接换漆色、贴纸和涂装，保留轮胎、动力与车高。",[]{cosmeticOnly();});
    m.action("随机外观（原版）","直接更换车身、轮毂、轮胎等，可能改变抓地和操控。",[]{randomLook();});
}
void createPages() {
    init();
    migrateLocksOnce();
    quickPage=ui::create("尺寸微调","vehicle_shop");
    ui::get(quickPage).remember=false;
    ui::get(quickPage).rebuild=[](ui::Menu& m){sliders(m,true);};
    g_paintPage = ui::create("Paint & finishes", "vehicle_shop");
    g_paintPresets = ui::create("Recommended colours", "vehicle_shop");
    g_paintCurrent = ui::create("Current colours", "vehicle_shop");
    g_paintCustom = ui::create("Custom paint", "vehicle_shop");
    g_paintColourPick = ui::create("Colour picker", "vehicle_shop");
    g_paintFinish = ui::create("Finish & pearl", "vehicle_shop");
    patternPage=ui::create("车身条纹","vehicle_shop");
    ui::get(patternPage).remember=false;
    ui::get(patternPage).rebuild=[](ui::Menu& m){
        auto v=car(true).v;if(game::exists(v)&&patternSlot)liveryRows(m,v,patternSlot);
    };
    g_paintDecal = ui::create("Decals & liveries", "vehicle_shop");
    g_stancePage = ui::create("Stance & wheels", "vehicle_shop");
    g_stancePresets = ui::create("Stance presets", "vehicle_shop");
    g_stanceAxle = ui::create("Front & rear", "vehicle_shop");
    g_stanceRims = ui::create("Rim styles", "vehicle_shop");
    g_stylePage = ui::create("Recommendations & styles", "vehicle_shop");
    g_styleAll = ui::create("All styles", "vehicle_shop");
    g_randomPage = ui::create("Random tuning", "vehicle_shop");
    ui::get(g_paintPage).rebuild = buildPaint;
    ui::get(g_paintPresets).rebuild = buildPaintPresets;
    ui::get(g_paintCurrent).rebuild = buildPaintCurrent;
    ui::get(g_paintCustom).rebuild = buildPaintCustom;
    ui::get(g_paintColourPick).rebuild = buildColourPick;
    ui::get(g_paintFinish).rebuild = buildPaintFinish;
    ui::get(g_paintDecal).rebuild = buildPaintDecal;
    ui::get(g_stancePage).rebuild = buildStance;
    ui::get(g_stancePresets).rebuild = buildStancePresets;
    ui::get(g_stanceAxle).rebuild = buildStanceAxle;
    ui::get(g_stanceRims).rebuild = buildStanceRims;
    ui::get(g_stylePage).rebuild = buildStylePage;
    ui::get(g_styleAll).rebuild = buildStyleAll;
    ui::get(g_randomPage).rebuild = buildRandom;
    for (int id : {g_paintPage, g_paintPresets, g_paintCurrent, g_paintCustom, g_paintColourPick, g_paintFinish, g_paintDecal,
                   g_stancePage, g_stancePresets, g_stanceAxle, g_stanceRims, g_stylePage, g_styleAll, g_randomPage})
        ui::get(id).remember = false;
}
}  // namespace rework
