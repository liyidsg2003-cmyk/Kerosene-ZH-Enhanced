// Kerosene - smart tuning suite: one-press presets, stance/styles, preview and undo (0.15.0).
// Included by vehshop.cpp inside namespace vshop { namespace { ... } } after smartshop.inl.
//
// Every action goes through the same change list (Change): the page shows it, "应用" applies exactly it.
// Hovering never writes.  Every apply first saves a recoverable snapshot (slots, empty slots, linked parts
// and the Performance extras) for the vehicle it was applied to, and Undo restores that same vehicle only.

namespace smartsuite {

using namespace vshop_compare;

// ---- slot hashes (data\vehicle_parts.txt) ----
constexpr uint32_t kRims = 0x5FBD8E4Du, kTires = 0x90C4FF07u, kTiresRear = 0x113E14BBu,
                   kGrip = 0x40665BB5u, kSusp = 0xE6DE018Fu, kRideFront = 0x5DABD1FEu, kRideRear = 0xD2BA6A19u,
                   kCamber = 0x22102152u, kCamberF = 0xF75A745Au, kCamberR = 0x96C92330u,
                   kTrack = 0x2709D15Cu, kOffset = 0x6132676Bu, kWheelWidth = 0xAFF34718u, kRimSize = 0x39D5E253u,
                   kSteer = 0x4C41A65Eu, kEngine = 0x1324C9DAu, kBrakes = 0x3A25339Au, kTrans = 0x03BC4FB4u,
                   kAero = 0xF6A0EA1Cu, kSpoiler = 0x8CB81681u, kRacePrep = 0x8A4A3454u, kProBuilds = 0x46E7A30Fu,
                   kTune = 0xFB1F80FFu, kPaint = 0xFDB508CBu, kLivery = 0x805D8F10u, kTrim = 0xD2D6ADDCu,
                   kInterior = 0x216993EAu, kHeadlights = 0x1E614435u, kWheels = 0x975AC445u;

struct Change {
    uint32_t slot = 0, item = 0;   // target: the part to fit in this slot (0: keep)
    bool anyPart = false;          // needs the game's add (cross-kit)
    std::string why;               // what this does for the player ("换赛道胎", ...)
};

struct Snapshot {
    Vehicle v{};
    bool valid = false, readable = false, extraOnly=false;
    int64_t model = 0;
    std::map<uint32_t, int64_t> slots;   // slot -> part read before the change (0 empty, -1 unreadable)
    std::map<uint32_t, int64_t> appliedTo;  // slot -> value this smart change set (for undo conflict check)
    std::vector<uint32_t> parts;         // the car's whole fitted list before, when readable
    vehicles::ExtraState extra{};        // power/topSpeed/brake/grip before
    std::string what;
};

struct LockState {
    bool paint = false, rim = false, grip = false, suspension = false, power = false;
};

Snapshot g_undo;      // the last applied smart change (one level; replaced on the next apply)
LockState g_locks;
bool g_perfProtect = false;    // performance protection is separate from stance (default off; old g_perfProtect=true no longer gates stance)
bool g_allowSusp = true;       // stance/geometry allowed by default; an explicit suspension lock still wins
bool g_locksLoaded = false;
Vehicle g_extraVehicle{};      // the car the last "extra" tier boosted
bool g_extraActive = false;    // extras set by smart tuning (leaving the car restores stock)
vehicles::ExtraState g_extraBefore{};  // the values before extra, restored on leaving the car

std::wstring locksPath() { return util::dataDir() + L"smart_locks.ini"; }
void readSmartIni(util::Ini& ini,const std::wstring& path){
    util::Ini raw;raw.load(path);
    for(auto kv:raw.kv){
        for(std::string prefix:{"Kerosene smart tuning locks","Kerosene smart tuning plans"})
            while(kv.first.compare(0,prefix.size(),prefix)==0)kv.first.erase(0,prefix.size());
        if(!kv.first.empty())ini.set(kv.first,kv.second);
    }
}
void loadLocks() {
    if (g_locksLoaded) return;
    g_locksLoaded = true;
    util::Ini ini;
    readSmartIni(ini,locksPath());
    g_locks.paint = ini.geti("paint", 0) != 0;
    g_locks.rim = ini.geti("rim", 0) != 0;
    g_locks.grip = ini.geti("grip", 0) != 0;
    g_locks.suspension = ini.geti("suspension", 0) != 0;
    g_locks.power = ini.geti("power", 0) != 0;
    g_perfProtect = ini.geti("perf_protect", 0) != 0;
    g_allowSusp = ini.geti("allow_susp", 1) != 0;
}
void saveLocks() {
    util::Ini ini;
    readSmartIni(ini,locksPath());
    ini.seti("schema",2);
    ini.seti("paint", g_locks.paint ? 1 : 0);
    ini.seti("rim", g_locks.rim ? 1 : 0);
    ini.seti("grip", g_locks.grip ? 1 : 0);
    ini.seti("suspension", g_locks.suspension ? 1 : 0);
    ini.seti("power", g_locks.power ? 1 : 0);
    ini.seti("perf_protect", g_perfProtect ? 1 : 0);
    ini.seti("allow_susp", g_allowSusp ? 1 : 0);
    if (!ini.save(locksPath(), "# Kerosene smart tuning locks\n")) util::notify("Couldn't write smart_locks.ini");
}

// ---- adapter to the pure rules (src/vehsmart.h) ----
vehsmart::Locks ruleLocks(const LockState& l) { return vehsmart::Locks{l.paint, l.rim, l.grip, l.suspension, l.power}; }
vehsmart::Change ruleChange(const Change& c) {
    vehsmart::Change r{c.slot, c.item, 1, c.anyPart, c.why};
    // a kit/whole set also changes its linked sub-parts' slots: locks must see those too
    if (const PartData* d = smart::dataOf(c.item)) {
        for (const auto& kv : d->children) r.linkedSlots.push_back(kv.first);
    }
    return r;
}
Change fromRule(const vehsmart::Change& c) { return Change{c.slot, c.item, c.anyPart, c.why}; }
std::vector<Change> lockFilter(const std::vector<Change>& in) {
    std::vector<vehsmart::Change> v;
    for (const Change& c : in) {
        auto rule=ruleChange(c);
        auto protect=[&](uint32_t slot){
            return (slot==kTune||slot==kSteer||slot==kRacePrep)&&(g_locks.power||g_locks.suspension);
        };
        if(protect(c.slot)||std::any_of(rule.linkedSlots.begin(),rule.linkedSlots.end(),protect))continue;
        const auto* d=smart::dataOf(c.item);
        if(d && (d->hasRebound||d->hasCompression))rule.linkedSlots.push_back(kSusp);
        if(d && d->hasBrake)rule.linkedSlots.push_back(kBrakes);
        v.push_back(rule);
    }
    std::vector<Change> out;
    for (const vehsmart::Change& c : vehsmart::applyLocks(v, ruleLocks(g_locks))) out.push_back(fromRule(c));
    return out;
}
// Tier selection through the pure rule: 0 mild, 1 full, 2 full (the caller adds extras).
std::vector<Change> tierFilter(const std::vector<Change>& in, int tier) {
    std::vector<vehsmart::Change> v;
    for (const Change& c : in) v.push_back(ruleChange(c));
    std::vector<Change> out;
    for (const vehsmart::Change& c : vehsmart::tierSelect(v, tier)) out.push_back(fromRule(c));
    return out;
}


// ---- the current vehicle's readable state (one read per slot, cached while the page is open) ----
bool canRead(const Vehicle& v) {
    const Car& c = car(true);
    if (!game::exists(v)) return false;
    return c.readable && game::nativeOk(kItemSlot);
}

uint32_t pick(const Vehicle& v, uint32_t slot, int wanted) {
    // "normal limit": the best listed part by name rank, like Full Upgrade; any part the car accepts.
    if (slot == kRims) {
        const std::vector<uint32_t> rims = rimChoices(v);
        return rims.empty() ? 0 : rims[size_t(std::max(0, wanted)) % rims.size()];
    }
    const std::vector<uint32_t>& l = listed(slot);
    if (l.empty()) return 0;
    // Prefer the car's own listed parts whose model check passes.
    std::vector<uint32_t> ok;
    for (uint32_t id : l) if (fitsModel(v, id)) ok.push_back(id);
    const std::vector<uint32_t>& use = ok.empty() ? l : ok;
    return use[size_t(std::max(0, wanted)) % use.size()];
}

uint32_t gripIdFromNumber(int n) {
    smart::loadTable();
    // The 32 grip parts in data: each has "Grip N" in the name; find the listed grip whose resolved id is n.
    for (const auto& kv : smart::g_table.rows()) {
        const PartData& d = kv.second;
        if (d.slot == kGrip && d.gripId == n) return d.part;
    }
    return 0;
}

// Score-based pick for performance slots (normal limit) from *verified* decoded fields: brake modifier, steering
// lock and drag.  Engine / Transmission / Race Prep / Engine Tune have NO verified power field (the old
// "boost"/"split" data was rebound/compression damping), so they are never scored and never picked by list
// order — keep the current part and say why.
uint32_t bestPart(const Vehicle& v, uint32_t slot) {
    if (slot == kEngine || slot == kTrans) {
        const std::string prefix = slot == kEngine ? "Engine Upgrade Stage " : "Transmission Upgrade Level ";
        uint32_t result=0;
        int rank=0;
        for(auto id:listed(slot)){
            const auto name=rawName(id);
            if(name.size()!=prefix.size()+1 || name.compare(0,prefix.size(),prefix)!=0 || !fitsModel(v,id)) continue;
            int n=name.back()-'0';
            if(n>0 && n<=9 && (n>rank || (n==rank && id<result))) { rank=n; result=id; }
        }
        return result;
    }
    if(slot==kRacePrep || slot==kTune) return 0;  // no verified field: keep current
    const std::vector<uint32_t>& l = listed(slot);
    std::vector<uint32_t> ok;
    for (uint32_t id : l) if (fitsModel(v, id)) ok.push_back(id);
    const std::vector<uint32_t>& use = ok.empty() ? l : ok;
    if (use.empty()) return 0;
    uint32_t picked = 0;
    const bool any = vehsmart::bestByScore(use, [slot](uint32_t id) {
        const PartData* d = smart::dataOf(id);
        if (!d) return -1e9f;
        if (slot == kBrakes) return d->hasBrake ? d->brake : -1e9f;
        if (slot == kSteer) return d->hasSteer ? d->steer : -1e9f;
        if (slot == kAero) return d->hasDrag ? -d->drag : -1e9f;  // lower drag is a small benefit; never sold as downforce
        return -1e9f;
    }, &picked);
    return any ? picked : 0;   // no scorable field: keep the current part, never pick list order
}

// Human note for a preset slot that was skipped because no verified data exists (shown in the preset/preview).
std::string noBasisNote(uint32_t slot) {
    const bool ch = smart::zh();
    if (slot == kEngine || slot == kTrans || slot == kRacePrep || slot == kTune) {
        if (slot == kTune) return ch ? "无法确认哪套综合调校更好，保留当前调校。" : "Tuning/damping is not a verified gain; keeps the current part instead of picking by number.";
        return ch ? "没有明确标出升级阶段，保留原件。" : "No verified power field here; keeps the current part instead of picking by list order.";
    }
    return ch ? "没有可评分字段，保留当前件。" : "No scorable field; keeps the current part.";
}

// A Race Prep kit verifies as a drift kit only when it is listed for this car and its linked children include
// the drift tyre grip #22 (and a linked steering rack or steering-related part).  No such kit: keep the current
// part and explain (never "any race prep").
uint32_t bestDriftKit(const Vehicle& v) {
    const uint32_t drift = gripIdFromNumber(22);
    if (!drift) return 0;
    for (uint32_t id : listed(kRacePrep)) {
        if (!fitsModel(v, id)) continue;
        const PartData* d = smart::dataOf(id);
        if (!d) continue;
        bool hasDriftGrip = false;
        bool hasSteer = false;
        for (const auto& kv : d->children) {
            if (kv.first == kGrip) {
                const PartData* c = smart::dataOf(kv.second);
                if (c && c->gripId == 22) hasDriftGrip = true;
            }
            if (kv.first == kSteer) hasSteer = true;
        }
        if (hasDriftGrip && hasSteer) return id;   // linked grip #22: the verified drift kit
    }
    return 0;
}

// The part is genuinely listed for this car's slot (the game's own list), not just "fitsModel" (which can
// default to pass when the native is missing).  Rims use the verified rim list.
bool listedFor(const Vehicle& v, uint32_t slot, uint32_t item) {
    if (!item) return false;
    if (slot == kRims) {
        if(!apiParts() || !api().fits)return false;
        const auto rims = rimChoices(v);
        return std::find(rims.begin(), rims.end(), item) != rims.end();
    }
    const auto& l = listed(slot);
    return std::find(l.begin(), l.end(), item) != l.end();
}

// ---- recommendations by model category (classification lives in vehsmart.h, exact category match) ----
struct Rec { std::string name, reason; int gripId; bool track; };
std::string categoryOf() {
    const models::Model* m = models::find(models::VEHICLES, g_car.model);
    return m ? m->category : std::string();
}

std::vector<Rec> recommendations() {
    std::vector<Rec> out;
    const bool ch = smart::zh();
    car(false);
    const std::string cat = categoryOf();
    const std::vector<vehsmart::Recommend> recs = vehsmart::recommendForCategory(cat);
    const bool generic = vehsmart::recommendationIsGeneric(recs);
    // only recommend parts this car actually lists in the grip slot (plan: 按可用配件筛选); the first
    // listed recommendation (or its alternative) is offered, otherwise keep the current setup and say so.
    int firstListed = -1, alternativeOf = -1;
    for (size_t i = 0; i < recs.size(); ++i) {
        if (recs[i].gripId <= 0) continue;
        const uint32_t gid = gripIdFromNumber(recs[i].gripId);
        if (gid && listedFor(g_car.v, kGrip, gid)) { firstListed = int(i); break; }
    }
    for(size_t i=0;i<recs.size();++i){
        if(recs[i].gripId>0){
            auto id=gripIdFromNumber(recs[i].gripId);
            if(!id||!listedFor(g_car.v,kGrip,id)||!fitsModel(g_car.v,id))continue;
            if(int(i)!=firstListed)alternativeOf=int(i);
        }
        const vehsmart::Recommend& r = recs[i];
        if (ch) {
            std::string name = r.name, reason = r.reason;
            // Chinese copy for the known English names from the rule table
            if (r.name == "Track") { name = "赛道取向"; reason = "超级跑车偏赛道：干地制动和连续转向优先。"; }
            else if (r.name == "Street alternative") { name = "街道备选"; reason = "日常街道也顺手的运动胎。"; }
            else if (r.name == "Street") { name = "街头取向"; reason = "日常加速与山路连续转向，偏街头或跑山。"; }
            else if (r.name == "Dry track alternative") { name = "干地赛道备选"; reason = "更偏赛道时用赛道胎。"; }
            else if (r.name == "Straight-line") { name = "直线取向"; reason = "肌肉车偏直线：看传动和动力，区分起步与极速。"; }
            else if (r.name == "Balanced alternative") { name = "均衡备选"; reason = "想兼顾弯道时用运动胎。"; }
            else if (r.name == "Light off-road") { name = "轻度越野"; reason = "SUV/皮卡/越野偏通过性：全地形胎，升高要逐步加。"; }
            else if (r.name == "Extreme off-road alternative") { name = "极限越野备选"; reason = "更偏土路时试越野泥地胎。"; }
            else if (r.name == "Daily balance") { name = "日常均衡"; reason = "轿车/面包车偏均衡：保留标准胎与车高。"; }
            else if (r.name == "Wet alternative") { name = "雨天备选"; reason = "常下雨时试全地形胎。"; }
            else if (r.name == "Bike: keep stock grip") { name = "摩托：保留原厂抓地"; reason = "摩托专用件单独筛选，先别套汽车胎。"; }
            else if (r.name == "Classic / retro") { name = "经典复古"; reason = "经典车偏复古：保留均衡抓地，不追极端赛道胎。"; }
            else if (r.name == "Daily balance alternative") { name = "日常均衡备选"; reason = "日常舒适用标准胎。"; }
            else if (r.name == "Daily balance (generic)") { name = "通用推荐：日常均衡"; reason = generic ? "车型分类识别不足，给通用推荐，不宣称车型最优。" : reason; }
            else if (r.name == "Wet alternative (generic)") { name = "通用推荐：雨天备选"; reason = generic ? "车型分类识别不足，给通用推荐，不宣称车型最优。" : reason; }
            if (alternativeOf == int(i)) name += "（备选）";
            if (r.gripId > 0 && firstListed >= 0 && int(i) != firstListed && int(i) != alternativeOf) continue;
            out.push_back({name, reason, r.gripId, false});
        } else {
            if (r.gripId > 0 && firstListed >= 0 && int(i) != firstListed && int(i) != alternativeOf) continue;
            out.push_back({r.name, r.reason, r.gripId, false});
        }
    }
    // if this car lists none of the recommended grip parts (firstListed < 0), only the keep-factory entry
    // (if any, e.g. a bike) survives; otherwise offer the explicit "keep current setup" note, never unlisted parts
    const bool hasKeepFactory = [&] {
        for (const vehsmart::Recommend& r : recs) if (r.gripId <= 0) return true;
        return false;
    }();
    if (firstListed < 0 && !hasKeepFactory) {
        out.clear();
        out.push_back({ch ? "保留当前配置" : "Keep current setup",
                       ch ? "本车配件列表没有这些推荐抓地件，保留原配置，不强行换件。" : "This car lists no part for these grip recommendations; keeps the current setup.",
                       0, true});
    }
    return out;
}

// ---- extra tier: power/grip aids on this car only, restored when leaving it ----
void restoreExtra() {
    if (!g_extraActive) return;
    auto currentExtra=vehicles::extraGet();
    vehicles::extraSet(g_extraBefore.power,g_extraBefore.topSpeed,currentExtra.brake,currentExtra.grip);
    if(g_undo.extraOnly)g_undo.valid=false;
    g_extraActive = false;
}
void setExtra(const Vehicle& v, int power, int topSpeed, int brake, float grip) {
    if (!game::exists(v)) return;
    if (!g_extraActive) {
        g_extraBefore = vehicles::extraGet();
        g_extraVehicle = v;
        g_extraActive = true;
    } else if (g_extraVehicle != v) {
        restoreExtra();
        g_extraBefore = vehicles::extraGet();
        g_extraVehicle = v;
        g_extraActive = true;
    }
    vehicles::extraSet(power, topSpeed, brake, grip);
}
// Called from vshop::tick: leaving the boosted car or the car becoming invalid restores the old values.
int g_tier=1;
void tickExtra() {
    if (!g_extraActive) return;
    const Vehicle v = game::vehicle();
    if (!game::exists(v) || v != g_extraVehicle || g_tier!=2) restoreExtra();
}

// ---- presets: daily / street / track / straight / wet / off-road / drift / luxury ---- (the user's picked D/C/C)
struct PresetDef {
    const char* key; const char* zhName; const char* enName;
    const char* zhWhy; const char* enWhy;
    int grip; int altGrip;            // 首选抓地编号 + 备选（0 无）；本车没有首选时用备选
    const char* zhNot; const char* enNot;  // 不适用条件
    bool raise; bool lower; bool tune; bool drift;
};
const PresetDef kPresets[] = {
    {"daily", "日常均衡", "Daily balance", "首选标准胎，兼顾晴雨天，保留当前车高。", "Standard tyre, keep height, mild tune.", 10, 13,
     "更偏干地过弯时选街头；没有标准胎时尝试运动胎。", "Pick Street for dry cornering; keeps the original tyre if standard is not listed.",
     false, false, false, false},
    {"street", "街头跑车", "Street sports", "运动胎 #13，偏日常加速与山路连续转向。", "Sport #13 for daily acceleration and mountain roads.", 13, 19,
     "只跑直线时选极速直线；雨天慎用。", "Pick Top speed for straight lines; avoid in heavy rain.",
     false, false, false, false},
    {"track", "专业赛道", "Track", "赛道胎 #19，干地制动和连续转向，雨天慎选。", "Race #19: dry braking and cornering.", 19, 13,
     "雨天或土路不要用；本车不兼容时改用运动胎备选或保留。", "Not for wet or dirt; falls back to Sport or keeps the current tyre.",
     false, false, false, false},
    {"straight", "极速直线", "Top speed", "直线胎 #16，并核对传动和动力；起步与极速分开看。", "Drag #16 with gearbox and power checks.", 16, 13,
     "常跑弯道时选街头或赛道；仅换胎不改齿比。", "Pick Street or Track if you mostly corner; tyres alone do not change gearing.", false, false, false, false},
    {"wet", "雨天稳定", "Wet / rally", "全地形胎 #4，湿地损失低；拉力可兼顾砂石。", "All-terrain #4 for wet and gravel.", 4, 7,
     "干地极限赛道不适用；需要更高离地间隙选轻度越野。", "Not for dry track limits; pick Light off-road for clearance.", false, false, false, false},
    {"offroad", "轻度越野", "Light off-road", "全地形胎 #4 并适度升高，提升通过性。", "All-terrain #4 with a moderate lift.", 4, 1,
     "纯公路或低趴风格不适用；升高前确认悬挂锁已解锁。", "Not for pure street or slammed stance; unlock suspension first.", true, false, false, false},
    {"drift", "专业漂移", "Drift", "先核对转向、调校与完整漂移套件，不靠单换 #22。", "Check steering, tuning and the full drift kit.", 22, 19,
     "没有完整套件或转向件时不强改；日常代步不建议选。", "Keeps what it has without the full kit or steering part; not for daily driving.",
     false, true, true, true},
    {"luxury", "豪华巡航", "Luxury cruise", "优先标准胎，备选全地形胎。保留原有车高与动力。", "Keep standard tyre and height; smooth tune.", 10, 4,
     "需要激烈过弯或越野时改选其他用途。", "Pick another use for hard cornering or off-road.", false, false, false, false},
    // --- independent uses on review request: each its own name/rules/alternatives/not-suitable ---
    {"super", "超级跑车", "Supercar", "赛道胎偏干地。正常极限档还尝试升级发动机、变速箱和制动。", "Race #19 with tune; high speed and dry braking.", 19, 13,
     "日常代步或雨天多时改选街头/雨天；不需要强改。", "For daily driving or heavy rain pick Street/Wet; no forced change.", false, false, true, false},
    {"mountain", "山路跑山", "Mountain roads", "运动胎 #13，偏连续转向和出弯响应。", "Sport #13 for continuous cornering and exit response.", 13, 19,
     "只跑直线时选极速直线；极干赛道再换赛道胎。", "Pick Top speed for straight lines; Race for dry track.", false, false, false, false},
    {"rally", "拉力赛车", "Rally", "全地形胎 #4 并适度升高，兼顾砂石与坏路。", "All-terrain #4 with a moderate lift for gravel.", 4, 7,
     "纯公路直线加速不适用；升高前确认悬挂锁已解锁。", "Not for pure street drag; unlock suspension before lifting.", true, false, true, false},
    {"extreme", "极限越野", "Extreme off-road", "越野泥地胎 #1 并升高，偏重土路通过性。", "Mud #1 with lift for tough off-road.", 1, 4,
     "公路与湿地表现更差；日常代步不适用。", "Worse on road and wet; not for daily driving.", true, false, false, false},
    {"muscle", "美式肌肉", "Muscle", "直线胎 #16，偏起步与直线；弯道另选。", "Drag #16 for launch and straight line.", 16, 13,
     "常跑弯道时选街头或赛道；雨天慎用。", "Pick Street or Track if you corner; avoid in rain.", false, false, false, false},
    {"stockplus", "原厂强化", "Stock+", "保留当前轮胎与车高，只按游戏标明的升级阶段选发动机和变速箱。", "Keep factory grip and height; mild tune only.", 0, 0,
     "想换胎或改姿态时选其他用途；没有明确升级阶段时保留原件。", "Pick other uses for tyres/stance; skipped if the car lists no tune.", false, false, true, false},
};

// Build the change list for a preset on the current vehicle, honouring locks, compatibility and the tier.
// Tier 0 (原厂强化) is the mild subset; tier 1 (正常极限) the full list; tier 2 (额外增强) the full list plus extras.

vehsmart::Use useOf(const PresetDef& p) {
    const std::string k = p.key ? p.key : "";
    if (k == "street") return vehsmart::Use::Street;
    if (k == "track") return vehsmart::Use::Track;
    if (k == "straight") return vehsmart::Use::Straight;
    if (k == "wet") return vehsmart::Use::Wet;
    if (k == "offroad") return vehsmart::Use::Offroad;
    if (k == "drift") return vehsmart::Use::Drift;
    if (k == "luxury") return vehsmart::Use::Luxury;
    if (k == "super") return vehsmart::Use::Super;
    if (k == "mountain") return vehsmart::Use::Mountain;
    if (k == "rally") return vehsmart::Use::Rally;
    if (k == "extreme") return vehsmart::Use::ExtremeOffroad;
    if (k == "muscle") return vehsmart::Use::Muscle;
    if (k == "stockplus") return vehsmart::Use::StockPlus;
    return vehsmart::Use::Daily;
}

#include "shop_courses.inl"
#include "shop_event.inl"
std::vector<Change> buildPreset(const Vehicle& v, const PresetDef& p, std::vector<std::string>* notesOut = nullptr) {
    std::vector<Change> out;
    std::vector<std::string> notes;   // "kept current part" explanations for unverified slots (review P0-2)
    const Car& c = car(true);
    if (!c.readable) return out;
    const vehsmart::PresetPlan plan = vehsmart::presetPlan(useOf(p), g_tier);
    auto add = [&](uint32_t slot, uint32_t item, bool any, const std::string& why) {
        if (!item) return;
        // lock priority (same five groups as the lock rules)
        if (slot == kGrip && g_locks.grip) return;
        if (slot == kSusp || slot == kRideFront || slot == kRideRear) {
            if (g_locks.suspension) return;
        }
        if (slot == kEngine || slot == kBrakes || slot == kTrans) {
            if (g_locks.power) return;
        }
        if (slot == kRims && g_locks.rim) return;
        if (slot == kPaint && g_locks.paint) return;
        // the car must list the part in that slot (game's list), plus the model check for normal parts
        if (!listedFor(v, slot, item)) return;
        if (!any && !fitsModel(v, item)) return;
        out.push_back({slot, item, any, why});
    };
    // grip: primary if listed, else the alternative, else keep the current tyre (never invent a part)
    // ordinary car presets never pick motorcycle/bicycle-only tyres (#23-29) or the special #32
    // drift: only a verified kit linking drift grip #22 counts; without it do not fall back to a single #22/#19
    // tyre change (review: 漂移须验证具体套件和联动，不能随便装一个赛车方案 / 不靠单换 #22)
    const bool driftUse = useOf(p) == vehsmart::Use::Drift;
    uint32_t driftPrep = 0;
    if (driftUse) {
        driftPrep=bestDriftKit(v);
        if(!plan.driftKit) notes.push_back("完整漂移会改车高和转向，请先把档位调到正常极限。");
        else if(!driftPrep) notes.push_back("本车没有可核对的完整漂移套件，保留当前配置。");
        else add(kRacePrep,driftPrep,false,"漂移套件：降低车身、增加反打范围，同时更换轮胎和调校");
        if(notesOut) *notesOut=notes;
        return lockFilter(out);
    }
    addTyre(v,plan.grip,plan.altGrip,g_tier>=1,out,notes);
    auto use=useOf(p);
    if(plan.raise)targetHeight(v,use==vehsmart::Use::ExtremeOffroad?.15f:use==vehsmart::Use::Rally?.045f:.06f,out,notes);
    else if(g_tier>=1&&(use==vehsmart::Use::Track||use==vehsmart::Use::Super||use==vehsmart::Use::Street||use==vehsmart::Use::Mountain))
        targetHeight(v,use==vehsmart::Use::Track?-.045f:-.025f,out,notes);
    if(g_tier>=1&&use!=vehsmart::Use::Luxury&&use!=vehsmart::Use::StockPlus)coursePower(v,out);
    if (plan.tune && useOf(p)!=vehsmart::Use::StockPlus) {
        const uint32_t t = bestPart(v, kTune);
        if (t) add(kTune, t, false, std::string(p.zhName) + "·综合调校");
        else notes.push_back(noBasisNote(kTune));
    }
    if(useOf(p)==vehsmart::Use::StockPlus) {
        add(kEngine,bestPart(v,kEngine),false,"原厂强化·本车可装的最高明确升级阶段");
        add(kTrans,bestPart(v,kTrans),false,"原厂强化·变速箱升级");
    }
    // de-duplicate keeping the first per slot, then the tier's own rule (mild subset / full / full+extras)
    std::vector<Change> uniq;
    std::set<uint32_t> seen;
    for (const Change& ch : out) if (seen.insert(ch.slot).second) uniq.push_back(ch);
    if (notesOut) *notesOut = notes;
    return lockFilter(tierFilter(uniq, g_tier));
}

// Clear caches that depend on the current vehicle after apply, undo or a vehicle change (plan: 安装/换车/应用/
// 撤销后清缓存).  The comparison table itself stays loaded (static game data).
void clearSmartCache() {
    forgetCar();
    g_cur = Cur{};
}

// Plan: after applying, wait for the game's delayed read-back before reporting success; if a key item fails,
// try to roll back and list what could not be restored.  Jobs are checked from vshop::tick (0.4 s after apply).
struct Expected { uint32_t slot = 0, item = 0; int64_t before = -1; };
struct VerifyJob {
    Vehicle v{};
    std::string what;
    std::vector<Expected> expect;
    double at = 0;
    int64_t model=0;
    bool rollbackTried = false;
    int waits = 0;
    bool isUndo = false;      // true when this job verifies an undo restore (its success clears g_undo)
    bool active = false;
};
std::vector<VerifyJob> g_verify;

void queueVerify(const Vehicle& v, const std::vector<Expected>& ex, const std::string& what, bool isUndo = false) {
    if (!game::exists(v) || ex.empty()) return;
    VerifyJob j;
    j.v = v; j.model=int64_t(game::modelOf(v));
    j.what = what;
    j.expect = ex;
    j.at = util::now() + 0.5;
    j.isUndo = isUndo;
    j.active = true;
    g_verify.push_back(j);
}

bool verifyBusy(const Vehicle& v) {
    for (const VerifyJob& j : g_verify)
        if (j.active && j.v == v) return true;
    return false;
}

// Check one job.  Returns: 1 all key items in place, -1 some failed (after trying rollback), 0 still pending.
int checkVerify(VerifyJob& j, double now) {
    if (!j.active || now < j.at || busyWith(j.v)) return 0;
    if (!game::exists(j.v)||int64_t(game::modelOf(j.v))!=j.model) { j.active = false; return -1; }
    // read the car again (cache cleared)
    forgetNowParts();
    std::map<uint32_t, int64_t> rb;
    for (const Expected& e : j.expect) {
        const int64_t got = readSlot(j.v, e.slot);
        bool expanded=!j.isUndo&&!j.rollbackTried&&kitInstalled(j.v,e.slot,e.item,got);
        if(expanded){
            util::log("shop kit %08X: parent empty, all installed children matched",e.item);
            if(e.before==0&&g_undo.v==j.v&&g_undo.appliedTo.count(e.slot)&&g_undo.appliedTo.at(e.slot)==int64_t(e.item)){
                g_undo.slots.erase(e.slot);g_undo.appliedTo.erase(e.slot);
            }
        }
        rb[e.slot]=(expanded||got==int64_t(e.item)||(e.item&&onCar(j.v,e.item))||(e.item&&got==0&&onCar(j.v,e.item)))?int64_t(e.item):got;
    }
    std::vector<vehsmart::Expect> ex;
    for (const Expected& e : j.expect) ex.push_back({e.slot, e.item, e.before});
    const auto failedRule = vehsmart::verifyFailed(ex, rb);
    std::vector<Expected> failed;
    for (const auto& e : failedRule) failed.push_back({e.slot, e.item, e.before});
    if (failed.empty()) {
        j.active = false;
        // read-back confirmed: only an UNDO clears the snapshot; an applied change keeps g_undo so the player can
        // still undo it afterwards (review: 快照清理条件写反了)
        if ((j.isUndo || j.rollbackTried) && g_undo.v==j.v) g_undo = Snapshot{};
        util::notify(smart::zh() ? "%s：延迟读回核对通过。" : "%s: delayed read-back verified.",
                     j.what.c_str());
        return 1;
    }
    if(j.isUndo || j.rollbackTried){
        std::string missing;
        for(const auto& e:failed)missing+=(missing.empty()?"":"、")+slotName(e.slot);
        util::notify("未能恢复：%s。可重试撤销。",missing.c_str());
        j.active=false;return -1;
    }
    // 跨槽位/强制件槽位读数可能为 0，但整车部件列表包含它；整车列表确认在位即判成功，不触发自动恢复。
    forgetNowParts();
    bool allOnCar=true;
    for(const auto& e:j.expect){
        if(!e.item||!onCar(j.v,e.item)){allOnCar=false;break;}
    }
    if(allOnCar){
        j.active=false;
        util::notify("%s","整车部件列表已确认安装（槽位读数可能为 0），不触发恢复。");
        return 1;
    }
    // 安装调用已接受但整车列表尚未刷新：等待，不立即恢复；只有调用被拒且列表也没有时才恢复。
    bool everyAccepted=true;
    for(const auto& e:j.expect){ if(!e.item||!installAccepted(j.v,e.item)){everyAccepted=false;break;} }
    if(everyAccepted){
        if(j.waits<8){ ++j.waits; j.at=now+0.4; return 0; }
        // 游戏已接受安装但扩展列表暂时未刷新：按5 的要求保留，不回滚。
        j.active=false; return 1;
    }
    j.rollbackTried=true;
    j.what="自动恢复原配置";
    j.at=now+0.75;
    // A third value may be another tool's edit. Neither force the old part nor
    // reapply a parent kit over the edited child.
    std::vector<uint32_t> foreign;
    for(auto& e:j.expect){
        auto current=rb.at(e.slot);
        if(current<0||(current>0&&current!=e.before&&current!=int64_t(e.item)))foreign.push_back(e.slot);
    }
    if(!foreign.empty()){
        std::string names;
        for(auto slot:foreign)names+=(names.empty()?"":"、")+slotName(slot);
        util::notify("读数变化，保留当前配置：%s。请检查后再撤销。",names.c_str());
        j.active=false;return -1;
    }
    beginBatch(j.what);openBatchNoForce();
    for(int phase=0;phase<2;++phase)for(auto& e:j.expect){
        if(e.before<0)continue;
        bool parent=e.slot==kRacePrep||e.slot==kTires||e.slot==kTiresRear;
        if(parent!=(phase==0))continue;
        e.item=uint32_t(e.before);
        fit(j.v,e.slot,e.item,false);
    }
    endBatch();
    util::notify("%s","部分配件未装好，正在恢复原配置。");
    return 0;
}

// Called from vshop::tick.
void verifyTick(double now) {
    for (size_t i = 0; i < g_verify.size();) {
        if (!g_verify[i].active) { g_verify.erase(g_verify.begin() + long(i)); continue; }
        const int r = checkVerify(g_verify[i], now);
        if (r != 0) g_verify.erase(g_verify.begin() + long(i));
        else ++i;
    }
}

// ---- snapshot and apply ----
// A smart apply/undo waits while either a fit is being checked (busyWith) or a delayed read-back is queued.
bool hasPending(const Vehicle& v) { return outstanding(v) || verifyBusy(v); }

bool capture(const Vehicle& v, const std::string& what, Snapshot* s) {
    *s = Snapshot{};
    if (!game::exists(v)) return false;
    s->v = v;
    s->model = int64_t(game::modelOf(v));
    s->what = what;
    s->extra = vehicles::extraGet();
    const Car& c = car(true);
    if (!c.readable) return false;
    s->readable = true;
    // every slot the smart changes touch plus every slot the car reports (for undo of linked/empty slots)
    for (uint32_t slot : c.slots) s->slots[slot] = readSlot(v, slot);
    for (uint32_t slot : knownSlots()) if (!s->slots.count(slot)) s->slots[slot] = readSlot(v, slot);
    if (apiParts()) allParts(v, &s->parts);
    s->valid = true;
    return true;
}

// Extra page apply: saves a recoverable snapshot (slots + extras) then sets the chosen columns, merged with
// the current values so untouched columns keep their prior setting.  Undo restores the snapshot same as any apply.
bool applyExtra(const Vehicle& v, const vehsmart::ExtraChoice& c) {
    if (!game::exists(v) || shopPending(v)) return false;
    Snapshot snap;
    if (!capture(v, smart::zh() ? "额外增强" : "Extra tier", &snap)) {
        util::notify("%s", smart::zh() ? "读不到本车配置，未应用" : "Can't read this vehicle; nothing applied");
        return false;
    }
    if(g_locks.power || v!=game::vehicle() || g_tier!=2){util::notify("%s","动力已锁定或预览已失效");return false;}
    snap.slots.clear(); snap.extraOnly=true;
    if(g_extraActive) snap.extra=g_extraBefore;
    g_undo = snap;
    const vehicles::ExtraState before = vehicles::extraGet();
    setExtra(v, c.power, c.topSpeed, before.brake, before.grip);
    return true;
}

// Preview and application share this list: apply only when the player confirms.  Returns how many fits were queued;
// `applied` (optional) receives exactly the changes that were queued (already-fitted, unlisted and incompatible
// changes are skipped and must not be verified or rolled back later).
int applyChanges(const Vehicle& v, const std::vector<Change>& list, const std::string& what,
                 std::vector<Change>* applied = nullptr) {
    if (applied) applied->clear();
    if (!game::exists(v) || hasPending(v)) return -1;
    if (list.empty()) return 0;
    // plan: apply whole kits/sets first, then single parts (先整套后单件)
    std::vector<vehsmart::Change> ruleList;
    for (const Change& c : list) ruleList.push_back(ruleChange(c));
    std::vector<Change> ordered;
    for (const vehsmart::Change& c : vehsmart::orderWholeFirst(ruleList)) ordered.push_back(fromRule(c));
    beginBatch(what);
    openBatchNoForce();
    int n = 0;
    for (const Change& ch : ordered) {
        if (!ch.item) continue;
        if (!listedFor(v, ch.slot, ch.item)) continue;
        if (!fitsModel(v, ch.item)) continue;
        auto current=readSlot(v,ch.slot);
        if(current==int64_t(ch.item)||kitInstalled(v,ch.slot,ch.item,current))continue;
        fit(v, ch.slot, ch.item, false);
        if (applied) applied->push_back(ch);
        ++n;
    }
    endBatch();
    return n;
}

bool applySmart(const Vehicle& v, const std::vector<Change>& list, const std::string& what) {
    if (!game::exists(v)) return false;
    if (shopPending(v)) { util::notify("%s", smart::zh() ? "正在核对，稍后再试" : "Still checking; try again in a moment"); return false; }
    Snapshot snap;
    if (!capture(v, what, &snap)) {
        util::notify("%s", smart::zh() ? "读不到本车配置，未应用" : "Can't read this vehicle; nothing applied");
        return false;
    }
    // locks: drop a change that would break a lock (the list was built with locks, this re-checks on apply)
    std::vector<Change> use;
    for(const auto& ch:lockFilter(list)){
        bool safe=snap.slots.count(ch.slot)&&snap.slots.at(ch.slot)>=0;
        for(auto slot:ruleChange(ch).linkedSlots){
            if(!snap.slots.count(slot))snap.slots[slot]=readSlot(v,slot);
            if(snap.slots.at(slot)<0)safe=false;
        }
        if(safe)use.push_back(ch);
    }
    if(use.size()!=list.size()){util::notify("%s","锁定状态或原配置已变化，请重新预览。");return false;}
    if (use.empty()) {
        util::notify("%s", smart::zh() ? "没有可改的项目（可能被锁定或已装好）" : "Nothing to change (locked or already fitted)");
        return false;
    }
    clearSmartCache();
    std::vector<Change> applied;
    const int n = applyChanges(v, use, what, &applied);
    if (n <= 0) {
        util::notify(smart::zh() ? "%s：没有实际要改的项目（可能已装好或不兼容）。" : "%s: nothing was actually changed (already fitted or incompatible).", what.c_str());
        return false;
    }
    // Undo snapshot: track ONLY the slots this change actually touched plus their linked sub-part slots
    // (never the whole car — the player may change other parts later).  Original unknown (-1) is kept as unknown
    // so undo skips it; empty (0) is a real target.
    Snapshot trimmed;
    trimmed.v = snap.v;
    trimmed.model = snap.model;
    trimmed.what = snap.what;
    trimmed.extra = snap.extra;
    trimmed.readable = snap.readable;
    auto track = [&](uint32_t slot) {
        if (trimmed.slots.count(slot)) return;
        auto it = snap.slots.find(slot);
        trimmed.slots[slot] = it == snap.slots.end() ? -1 : it->second;
    };
    std::vector<Expected> ex;
    for (const Change& ch : applied) {
        track(ch.slot);
        auto it = snap.slots.find(ch.slot);
        ex.push_back({ch.slot, ch.item, it == snap.slots.end() ? -1 : it->second});
        trimmed.appliedTo[ch.slot] = int64_t(ch.item);
        if (const PartData* d = smart::dataOf(ch.item)) {
            for (const auto& kv : d->children) {
                track(kv.first);
                // a kit links a concrete child part for that slot: that is the expected after-value
                trimmed.appliedTo[kv.first] = int64_t(kv.second);
            }
        }
    }
    ex.clear();
    for(auto& kv:trimmed.appliedTo)ex.push_back({kv.first,uint32_t(kv.second),trimmed.slots.at(kv.first)});
    trimmed.valid = true;
    g_undo = trimmed;
    queueVerify(v, ex, what);
    util::log("smart shop: %s: %d change(s) requested on %s", what.c_str(), n, models::vehicleName(uint64_t(snap.model)).c_str());
    return true;
}

// Undo restores the last smart change on the same vehicle: parts back and extras back.  Never "Back to Stock".
bool undoSmart() {
    if (!g_undo.valid) { util::notify("%s", smart::zh() ? "没有可撤销的智能改装" : "No smart change to undo"); return false; }
    const Vehicle v = game::vehicle();
    if (!game::exists(v) || v != g_undo.v || int64_t(game::modelOf(v))!=g_undo.model) { util::notify("%s", smart::zh() ? "已换车，不能撤销上一辆车的改动" : "Vehicle changed; undo belongs to the previous car"); return false; }
    if (shopPending(v)) { util::notify("%s", smart::zh() ? "正在核对，稍后再撤销" : "Still checking; try again in a moment"); return false; }
    if (!g_undo.readable) { util::notify("%s", smart::zh() ? "这份快照读不到原配置，无法可靠恢复" : "Snapshot unreadable; cannot restore reliably"); return false; }
    // Undo safety: only the slots this smart change actually touched are tracked; if the player changed a slot
    // by hand after the smart change (current value is neither the original nor what we set), report a conflict
    // and skip that slot instead of overwriting it.  Unknown original values are skipped too.
    std::map<uint32_t, int64_t> now;
    for (const auto& kv : g_undo.slots) now[kv.first] = readSlot(v, kv.first);
    const vehsmart::UndoCheck plan = vehsmart::undoPlanChecked(g_undo.slots, g_undo.appliedTo, now);
    if (!plan.conflicts.empty()) {
        std::string list;
        for (uint32_t s : plan.conflicts) list += (list.empty() ? "" : "、") + slotName(s);
        util::notify(smart::zh() ? "以下槽位在智能改装后又被手动改动，已跳过以免覆盖：%s。可先恢复原值再撤销。"
                                 : "These slots changed by hand after the smart change; skipped to avoid overwriting: %s.", list.c_str());
    }
    if(!plan.unknown.empty()){
        util::notify("%s","部分原件暂时读不到，已保留撤销记录，请稍后重试。");return false;
    }
    auto parentSlot=[](uint32_t slot,int64_t item){
        auto* d=item>0?smart::dataOf(uint32_t(item)):nullptr;
        return slot==kRacePrep||slot==kTires||slot==kTiresRear||(d&&!d->children.empty());
    };
    bool linked=false;
    for(const auto& kv:g_undo.slots)linked|=parentSlot(kv.first,kv.second);
    for(const auto& kv:g_undo.appliedTo)linked|=parentSlot(kv.first,kv.second);
    if(linked && !plan.conflicts.empty()){
        util::notify("%s","套件里有手动改过的部件，已停止整套撤销。");return false;
    }
    if(plan.restore.empty()&&!plan.conflicts.empty())return false;
    beginBatch(smart::zh() ? "撤销上次改装" : "Undo smart tuning");
    int n = 0;
    openBatchNoForce();
    for(int phase=0;phase<2;++phase)for(const auto& kv:plan.restore){
        if(parentSlot(kv.first,kv.second)!=(phase==0))continue;
        if (kv.second == 0) {
            // empty before: take the part off again (never guess)
            if (readSlot(v, kv.first) > 0) { fit(v, kv.first, 0, true); ++n; }
        } else {
            fit(v, kv.first, uint32_t(kv.second), false);
            ++n;
        }
    }
    endBatch();
    const vehicles::ExtraState cur = vehicles::extraGet();
    if (g_undo.extraOnly) {
        g_extraActive = false;
        vehicles::extraSet(g_undo.extra.power, g_undo.extra.topSpeed, cur.brake, cur.grip);
    }
    // keep the snapshot valid until the delayed read-back confirms the restore (cleared in checkVerify on success)
    clearSmartCache();
    util::log("smart shop: undo: %d slot(s) restored; verifying", n);
    if (plan.restore.empty()) g_undo.valid = false;
    else {
        std::vector<Expected> ex;
        for (const auto& kv : plan.restore) ex.push_back({kv.first, uint32_t(kv.second < 0 ? 0 : kv.second), kv.second});
        queueVerify(v, ex, smart::zh() ? "撤销核对" : "Undo verify", true);
    }
    return true;
}

// ---- stance and full styling (two modes) ----
struct StyleDef { const char* zh; const char* en; int kind; };
// kind: 0 stock-refined, 1 mild-low, 2 extreme-low, 3 wide, 4 jdm, 5 bosozoku, 6 german, 7 american-retro, 8 muscle,
//       9 black-knight, 10 luxury-business, 11 high-stance, 12 offroad-expedition, 13 rally, 14 track
const StyleDef kStyles[] = {
    {"轻度低趴", "Mild low", 1}, {"极限低趴", "Extreme low", 2}, {"日系 JDM", "JDM", 4},
    {"复古老爷车", "American retro", 7}, {"美式肌肉", "American muscle", 8}, {"黑武士", "Black knight", 9},
    {"豪华商务", "Luxury business", 10}, {"越野探险", "Off-road expedition", 12}, {"英伦复古", "British retro", 13},
};

std::vector<Change> buildStance(const Vehicle& v, bool fullStyle, const StyleDef& s,
                                std::vector<std::string>* skippedOut = nullptr) {
    std::vector<Change> out;
    std::vector<std::string> skipped;   // explicit notes for rules that could not match (shown in the style page)
    const Car& c = car(true);
    if (!c.readable) return out;
    auto add = [&](uint32_t slot, uint32_t item, const std::string& why) {
        if (!item || !listedFor(v, slot, item) || !fitsModel(v, item)) return;
        // with performance protection on, only parts verified to carry no performance linkage may be picked
        if (g_perfProtect) {
            const PartData* d = smart::dataOf(item);
            if (!d || !vshop_compare::isCosmeticOnly(*d, smart::g_table)) return;
        }
        out.push_back({slot, item, false, why});
    };
    // suspension/geometry changes need BOTH protections unlocked: performance protection off AND allow-suspension on
    // Stance geometry is allowed by default; only an explicit suspension lock (g_locks.suspension) stops it.
    const bool geom = !g_locks.suspension&&g_allowSusp&&!g_perfProtect;
    // Explicit style rules (review: no "index % count" picking).  Height comes from the style's target range;
    // geometry follows the style direction; paint/rims are only chosen when a verified rule matches, otherwise
    // skipped with a note (never a random index pick).
    const vehsmart::StyleRule rule = vehsmart::styleRule(s.kind);
    static const char* const rimWord[]={"classic","sport","mesh","split","sakiyama","wire","multispoke","classic","muscle","sport","high-end","off-road","rugged","off-road","race"};
    const int kind=s.kind;
    if(!g_locks.rim && apiParts() && api().fits){
        uint32_t chosen=0;
        for(auto id:rimChoices(v)){
            const auto* d=smart::dataOf(id);
            if(!d || d->slot!=kRims || !isCosmeticOnly(*d,smart::g_table))continue;
            const auto name=util::lower(rawName(id));
            if(name.find(rimWord[kind])!=std::string::npos && (!chosen||id<chosen)) chosen=id;
        }
        if(chosen)add(kRims,chosen,"按本车兼容的轮毂款式匹配，只换造型");
        else skipped.push_back("没有匹配的轮毂，沿用当前款式");
    } else skipped.push_back("轮毂已锁定或无法核对适配，保持不变");
    if(!geom && (rule.wantsLow||rule.wantsHigh||kind==3)) skipped.push_back("车高与轮距未改。想调整姿态，请关闭性能保护并允许改变悬挂与轮距");
    if (geom && !g_locks.suspension && tyreFamily()==1) {
        static constexpr float heights[]={0,-.03f,-.09f,-.045f,-.06f,-.09f,-.035f,-.015f,-.025f,-.03f,-.015f,.075f,.15f,.045f,-.045f};
        if(kind>=0&&kind<15)targetHeight(v,heights[kind],out,skipped);
        if(fullStyle&&kind!=0){
            int tyre=kind==12?1:kind==11||kind==13?4:kind==14?19:kind==8?16:kind==10||kind==7?10:13;
            addTyre(v,tyre,tyre==1?4:tyre==4?7:13,true,out,skipped);
        }
        auto geometry=[&](uint32_t slot,int index,float target,const char* why){
            uint32_t match=0; float diff=.011f;
            for(auto id:listed(slot)){
                const auto* d=smart::dataOf(id);
                if(!d || d->geoN<=index || !fitsModel(v,id) || d->geo[index]*target<=0)continue;
                const float delta=std::abs(d->geo[index]-target);
                if(delta<diff){match=id;diff=delta;}
            }
            if(match)add(slot,match,why);else skipped.push_back(std::string(why)+"没有合适配件，保留现状");
        };
        if(kind==2||kind==4||kind==5||kind==14)geometry(kCamber,6,kind==5?-.09f:kind==2?-.06f:-.03f,"调整轮顶倾斜，留意轮拱间隙");
        if(kind==3||kind==8||kind==12)geometry(kTrack,4,kind==3?.06f:.03f,"加宽左右轮距，车轮可能突出");
        if(kind==3)geometry(kOffset,8,.02f,"轮圈向外移，可能擦到轮拱");
    }
    if(fullStyle && !g_locks.paint){
        // Target palettes are design choices. Only use colours read from the game.
        static const int rgb[]={0x9a9fa3,0x485566,0x59246c,0xa82820,0xe9e9df,0xb43576,0x303941,0x337975,0x9f2d1d,0x050505,0x142438,0x6d7564,0x545a33,0x184593,0xca2616};
        auto matchColor=[&](uint32_t slot,int goal,const char* why){
            uint32_t chosen=0; int best=kind==9?1200:6000;
            for(auto id:listed(slot)){
                const auto* d=smart::dataOf(id);
                if(!d || d->slot!=slot || !isCosmeticOnly(*d,smart::g_table) || !fitsModel(v,id))continue;
                const int c=colourOf(id);
                if(c<0)continue;
                int cost=0;
                for(int shift:{0,8,16}){int delta=((c>>shift)&255)-((goal>>shift)&255);cost+=delta*delta;}
                if(cost<best || (chosen && cost==best && id<chosen)){best=cost;chosen=id;}
            }
            if(chosen)add(slot,chosen,std::string(why)+" · "+colourWords((colourOf(chosen)>>16)&255,(colourOf(chosen)>>8)&255,colourOf(chosen)&255));
            else skipped.push_back(std::string(why)+"未找到接近的颜色，保留原色");
        };
        matchColor(kPaint,rgb[kind],"车身主色");
        if(kind==9||kind==7||kind==10)matchColor(0x7E462AECu,kind==7?0x855633:kind==10?0x422e22:0x080808,"内饰颜色");
        if(kind==9&&!g_locks.rim)matchColor(0x607F6345u,0x080808,"轮毂颜色");
        matchColor(0x96853611u,kind==7?0xe6d6b5:kind==13?0xf0eada:0x101010,"车身副色");
    }
    std::vector<Change> uniq;
    std::set<uint32_t> seen;
    for (const Change& ch : out) if (seen.insert(ch.slot).second) uniq.push_back(ch);
    if (skippedOut) *skippedOut = skipped;
    return lockFilter(uniq);
}

// ---- my plans: named saves in Kerosene\smart_plans.ini ----
struct Plan {
    std::string name, model;
    std::vector<Change> changes;
};
std::vector<Plan> g_plans;
bool g_plansLoaded = false;

std::wstring plansPath() { return util::dataDir() + L"smart_plans.ini"; }

void loadPlans() {
    if (g_plansLoaded) return;
    g_plansLoaded = true;
    g_plans.clear();
    util::Ini ini;
    readSmartIni(ini,plansPath());
    const int count = ini.geti("plans", 0);
    for (int i = 0; i < std::min(count, 200); ++i) {
        const std::string key = util::fmt("plan%d", i);
        const std::string raw = ini.get((key + ".changes").c_str());
        if (raw.empty()) continue;
        Plan p;
        p.name = ini.get((key + ".name").c_str());
        p.model = ini.get((key + ".model").c_str());
        for (const std::string& part : util::split(raw, ';')) {
            const std::vector<std::string> f = util::split(part, ':');
            if (f.size() < 2) continue;
            Change ch;
            ch.slot = uint32_t(std::strtoul(f[0].c_str(), nullptr, 16));
            ch.item = uint32_t(std::strtoul(f[1].c_str(), nullptr, 16));
            ch.anyPart = f.size() > 2 && f[2] == "1";
            p.changes.push_back(ch);
        }
        if (!p.changes.empty()) g_plans.push_back(p);
    }
}

bool savePlans() {
    util::Ini ini;
    readSmartIni(ini,plansPath());
    ini.seti("plans", int(g_plans.size()));
    for (size_t i = 0; i < g_plans.size(); ++i) {
        const Plan& p = g_plans[i];
        const std::string key = util::fmt("plan%d", int(i));
        ini.set((key + ".name").c_str(), p.name);
        ini.set((key + ".model").c_str(), p.model);
        std::string raw;
        for (const Change& ch : p.changes) {
            if (!raw.empty()) raw += ";";
            raw += util::fmt("%08X:%08X:%d", ch.slot, ch.item, ch.anyPart ? 1 : 0);
        }
        ini.set((key + ".changes").c_str(), raw);
    }
    return ini.save(plansPath(), "# Kerosene smart tuning plans\n");
}

bool saveCurrentPlan(const Vehicle& v, const std::vector<Change>& list, const std::string& name) {
    loadPlans();
    if(list.empty()||g_plans.size()>=200||v!=game::vehicle())return false;
    Plan p;
    p.name = name.empty() ? util::fmt("Plan %d", int(g_plans.size()) + 1) : name;
    p.model = models::vehicleName(g_car.model);
    p.changes = list;
    g_plans.push_back(p);
    if(savePlans())return true;
    g_plans.pop_back();return false;
}

// A plan may come from another model: re-check against this vehicle — the part must be listed for this car
// in that slot and pass the model check; locked slots are skipped by the lock filter at preview/apply time.
std::vector<Change> compatible(const Vehicle& v, const Plan& p) {
    std::vector<Change> out;
    for (const Change& ch : p.changes) {
        if (ch.slot == kGrip) continue;  // old plans may still hold a Tire Grip recipe; presets no longer use it
        if (!ch.item || !listedFor(v, ch.slot, ch.item)) continue;
        if (!fitsModel(v, ch.item)) continue;
        out.push_back(ch);
    }
    return out;
}

}  // namespace smartsuite
