// Kerosene - vehicle stance / geometry rules (mod shop rework).
// Pure data + rules over data/parts_compare.tsv (no game calls): offline testable.
#pragma once
#include "vehcompare.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace vehgeom {

using vshop_compare::PartData;
using vshop_compare::Table;

// ---- slots (confirmed in data/vehicle_parts.txt) ----
constexpr uint32_t kHeightAll = 0xE6DE018Fu, kHeightF = 0x5DABD1FEu, kHeightR = 0xD2BA6A19u;
constexpr uint32_t kTrackAll = 0x2709D15Cu, kTrackF = 0x45331854u, kTrackR = 0x7C20A488u;
constexpr uint32_t kWidthAll = 0xAFF34718u, kWidthF = 0x5B3D6626u, kWidthR = 0x3E67C803u;
constexpr uint32_t kCamberAll = 0x22102152u, kCamberF = 0xF75A745Au, kCamberR = 0x96C92330u;
constexpr uint32_t kOffsetAll = 0x6132676Bu, kOffsetF = 0x53C722E4u, kOffsetR = 0x3DB98196u;
constexpr uint32_t kSpacerAll = 0x8B99C9BCu, kSpacerF = 0xE2CC7268u, kSpacerR = 0x79259AC6u;
constexpr uint32_t kRimSize = 0x39D5E253u;
constexpr uint32_t kSusp = 0xE6DE018Fu;

// geometry index: 0=?,1=?,2=?,3=width,4=track,5=spacer,6=camber,7=?,8=offset
constexpr int kGeoWidth = 3, kGeoTrack = 4, kGeoSpacer = 5, kGeoCamber = 6, kGeoOffset = 8;

struct AxisSlots {
    uint32_t all = 0, front = 0, rear = 0;
    int geoIndex = -1;   // -1: height (dedicated height column)
    bool height = false;
};
enum class Part { Height, Track, Width, Camber, Offset, Spacer, RimSize };
inline AxisSlots slotsOf(Part p) {
    switch (p) {
    case Part::Height: return {kHeightAll, kHeightF, kHeightR, -1, true};
    case Part::Track: return {kTrackAll, kTrackF, kTrackR, kGeoTrack, false};
    case Part::Width: return {kWidthAll, kWidthF, kWidthR, kGeoWidth, false};
    case Part::Camber: return {kCamberAll, kCamberF, kCamberR, kGeoCamber, false};
    case Part::Offset: return {kOffsetAll, kOffsetF, kOffsetR, kGeoOffset, false};
    case Part::Spacer: return {kSpacerAll, kSpacerF, kSpacerR, kGeoSpacer, false};
    case Part::RimSize: return {kRimSize, 0, 0, 1, false};
    }
    return {};
}
inline const char* partNameZh(Part p) {
    switch (p) {
    case Part::Height: return "车高";
    case Part::Track: return "轮距";
    case Part::Width: return "胎宽";
    case Part::Camber: return "倾角";
    case Part::Offset: return "轮毂偏距";
    case Part::Spacer: return "垫距";
    case Part::RimSize: return "轮圈尺寸";
    }
    return "";
}

// Extract a part's value for the part kind; nullopt when the row has no such value.
struct Val { bool ok = false; float v = 0; };
inline Val valueOf(const PartData& d, Part p) {
    if (p == Part::Height) return d.hasHeight ? Val{true, d.height} : Val{};
    const int idx = slotsOf(p).geoIndex;
    if (idx < 0 || !d.hasGeo || d.geoN <= idx) return Val{};
    return Val{true, d.geo[idx]};
}
inline bool rowInSlot(const PartData& d, uint32_t slot) { return d.slot == slot; }

struct Entry {
    uint32_t item = 0, slot = 0;
    float value = 0;
    bool axisAll = false, axisFront = false, axisRear = false;
};
struct Availability {
    Part part;
    std::vector<Entry> all, front, rear;   // sorted by value ascending, deduped by value
    bool hasAll() const { return !all.empty(); }
    bool hasFront() const { return !front.empty(); }
    bool hasRear() const { return !rear.empty(); }
    bool hasSplit() const { return !front.empty() || !rear.empty(); }
    bool any() const { return hasAll() || hasSplit(); }
};

inline std::string keyOf(float v) {
    char b[48];
    std::snprintf(b, sizeof(b), "%.4f", v);
    return b;
}

// Build the per-axle usable list for this car from the real table's slot membership.
// listedSlots is the set of slot hashes the game lists for this car's kit (empty: unknown/unreadable).
// fits(item) is the model-fit predicate (true when unknown).
// Cached slot -> part rows index (built once per table instance): avoids scanning 66k rows on every
// page/random call.  Keyed by table address; rebuilt when the pointer changes.
inline const std::map<uint32_t, std::vector<const PartData*>>& slotRows(const Table& table) {
    static const Table* cached = nullptr;
    static std::map<uint32_t, std::vector<const PartData*>> index;
    if (cached != &table) {
        cached = &table;
        index.clear();
        for (const auto& kv : table.rows()) index[kv.second.slot].push_back(&kv.second);
    }
    return index;
}

inline Availability availability(const Table& table, Part p, const std::vector<uint32_t>& listedSlots,
                                 const std::function<bool(uint32_t)>& fits) {
    Availability a;
    a.part = p;
    const AxisSlots sl = slotsOf(p);
    auto collect = [&](uint32_t slot, bool axisAll, bool axisF, bool axisR, std::vector<Entry>* out) {
        if (!slot) return;
        const bool isListed = std::find(listedSlots.begin(), listedSlots.end(), slot) != listedSlots.end();
        if (!isListed) return;
        std::map<std::string, Entry> byVal;
        const auto& rowsAt = slotRows(table);
        const auto itRows = rowsAt.find(slot);
        if (itRows == rowsAt.end()) return;
        for (const PartData* dp : itRows->second) {
            const PartData& d = *dp;
            if (!rowInSlot(d, slot)) continue;
            if (fits && !fits(d.part)) continue;
            const Val v = valueOf(d, p);
            if (!v.ok) continue;
            const std::string k = keyOf(v.v);
            Entry e{d.part, slot, v.v, axisAll, axisF, axisR};
            const auto it = byVal.find(k);
            if (it == byVal.end() || e.item < it->second.item) byVal[k] = e;
        }
        for (const auto& kv : byVal) out->push_back(kv.second);
        std::sort(out->begin(), out->end(), [](const Entry& x, const Entry& y) {
            if (x.value != y.value) return x.value < y.value;
            return x.item < y.item;
        });
    };
    collect(sl.all, true, false, false, &a.all);
    collect(sl.front, false, true, false, &a.front);
    collect(sl.rear, false, false, true, &a.rear);
    return a;
}

// Does this car support independent front/rear adjustment for the part?
inline bool canSplit(const Availability& a) { return a.hasSplit(); }

enum class Mode { Auto, SyncAll, FrontOnly, RearOnly };
inline const char* modeNameZh(Mode m) {
    switch (m) {
    case Mode::SyncAll: return "前后一起(全车件)";
    case Mode::FrontOnly: return "只调前轴";
    case Mode::RearOnly: return "只调后轴";
    default: return "自动(优先分轴)";
    }
}

struct Pick {
    bool found = false;
    uint32_t slot = 0, item = 0;
    float value = 0;
    bool syncAll = false;      // installed via the all-car slot
    bool needsSync = false;    // split requested but only all-car part exists -> explicit sync方案的
    std::string note;
};

// Current value of a part for an axle.  current maps slot -> fitted item (0 empty, -1 unread).
inline Val currentValue(const Table& table, const std::map<uint32_t, int64_t>& current, Part p, const std::string& axle) {
    const AxisSlots sl = slotsOf(p);
    const uint32_t slot = axle == "front" ? sl.front : axle == "rear" ? sl.rear : sl.all;
    const auto it = current.find(slot);
    if (it == current.end() || it->second <= 0) return {};
    const PartData* d = table.find(uint32_t(it->second));
    if (!d) return {};
    return valueOf(*d, p);
}
// Deltas (steps) relative to the neutral / current value.  Positive = wider / higher / more offset / more camber
// magnitude.  "step" is the nearest unique real value delta among the available parts.
inline std::vector<float> distinctValues(const Availability& a, const std::string& axle) {
    const std::vector<Entry>& v = axle == "front" ? a.front : axle == "rear" ? a.rear : a.all;
    std::vector<float> out;
    for (const Entry& e : v) if (out.empty() || out.back() != e.value) out.push_back(e.value);
    return out;
}

// Pick the entry nearest a target value, tie-break by the smaller item id.  Independent of candidate order.
inline Pick nearestEntry(const std::vector<Entry>& list, float target, uint32_t slot, bool syncAll, const std::string& note = "") {
    Pick best;
    best.slot = slot;
    best.syncAll = syncAll;
    best.note = note;
    float bestD = 0;
    for (const Entry& e : list) {
        const float d = std::fabs(e.value - target);
        if (!best.found || d < bestD || (d == bestD && e.item < best.item)) {
            best.found = true; best.item = e.item; best.value = e.value; bestD = d;
        }
    }
    return best;
}

// Resolve one axle request.  If split slots exist for the requested axle, use them (never silently substitute
// the all-car part).  If only the all-car slot exists: syncAll=true when mode allows it (Mode::SyncAll / Auto
// with no split parts), else needsSync and note explains.
// target is an absolute value if absoluteTarget, otherwise a delta from neutral (0 for height/offset/camber,
// current for track/width when neutral is unknown).
struct AxleRequest { float target = 0; bool absolute = false; bool wantSync = false; };

inline Pick resolveAxle(const Availability& a, const std::string& axle, const AxleRequest& req, float current,
                        bool currentKnown) {
    const bool front = axle == "front";
    const std::vector<Entry> splitList = front ? a.front : a.rear;
    const uint32_t splitSlot = front ? slotsOf(a.part).front : slotsOf(a.part).rear;
    const uint32_t allSlot = slotsOf(a.part).all;
    const float base = currentKnown ? current : 0.f;
    const float goal = req.absolute ? req.target : base + req.target;
    if (!splitList.empty()) {
        Pick p = nearestEntry(splitList, goal, splitSlot, false);
        if (!p.found || std::fabs(p.value - goal) > 1e-3f) {
            p.note = std::string(partNameZh(a.part)) + (front ? "前轴" : "后轴") + "没有正好到目标的档位，取最近的一档。";
        }
        return p;
    }
    if (!a.all.empty() && (req.wantSync || !a.hasSplit())) {
        bool allSplit = a.hasFront() || a.hasRear();
        if (!allSplit || req.wantSync) {
            Pick p = nearestEntry(a.all, goal, allSlot, true);
            if (p.found && allSplit && req.wantSync)
                p.note = "这辆车只提供前后一起调" + std::string(partNameZh(a.part)) + "的全车件，已按同步方案处理，另一轴也会一起变化。";
            return p;
        }
    }
    Pick none;
    none.slot = splitSlot ? splitSlot : allSlot;
    none.needsSync = !a.all.empty();
    if (none.needsSync)
        none.note = "这辆车只有前后一起调" + std::string(partNameZh(a.part)) + "的全车件；要单改" +
                    (front ? "前轴" : "后轴") + "，需要选择“前后同步”，否则保持两轴原值。";
    else
        none.note = "这辆车没有" + std::string(partNameZh(a.part)) + (front ? "的前轴" : "的后轴") + "配件，已跳过。";
    return none;
}

// ---- deterministic step targets relative to a confirmed neutral point ----
// Neutral is the 0 value when the game lists it; otherwise the boundary between negative and positive.
// step +1/-1 moves one real value away from neutral (positive side / negative side).  Targets are always
// derived from neutral, never from the current fitted value, so re-applying a plan does not keep
// lowering or widening.
inline bool stepTarget(const std::vector<Entry>& list, int steps, float* outValue) {
    if (list.empty()) return false;
    int zero = -1;
    for (size_t i = 0; i < list.size(); ++i)
        if (std::fabs(list[i].value) < 1e-4f) { zero = int(i); break; }
    if (steps == 0) {
        if (zero >= 0) { *outValue = list[size_t(zero)].value; return true; }
        return false;   // no real neutral point: keep current instead of inventing a value
    }
    int idx = 0;
    if (zero >= 0) {
        idx = zero + steps;
    } else {
        int boundary = 0;
        while (boundary < int(list.size()) && list[size_t(boundary)].value < 0) ++boundary;
        idx = steps > 0 ? boundary + (steps - 1) : boundary + steps;
    }
    if (idx < 0) idx = 0;
    if (idx >= int(list.size())) idx = int(list.size()) - 1;
    *outValue = list[size_t(idx)].value;
    return true;
}
inline const Entry* nearestValue(const std::vector<Entry>& list, float target) {
    const Entry* best = nullptr;
    float bestD = 0;
    for (const Entry& e : list) {
        const float d = std::fabs(e.value - target);
        if (!best || d < bestD || (d == bestD && e.item < best->item)) { best = &e; bestD = d; }
    }
    return best;
}

struct Opt { bool set = false; int steps = 0; };
struct StanceSpec {
    Opt heightF, heightR, trackF, trackR, widthF, widthR, camberF, camberR, offsetF, offsetR, spacerF, spacerR;
};
struct StanceCar {
    std::vector<uint32_t> listedSlots;
    std::map<uint32_t, int64_t> current;
    bool suspensionLocked = false;
    std::function<bool(uint32_t)> fits;
};
struct GeoChange { uint32_t slot = 0, item = 0; float value = 0; std::string why; };
struct StancePlan { std::vector<GeoChange> changes; std::vector<std::string> notes; };

inline void addNote(std::vector<std::string>* notes, const std::string& n) {
    if (!n.empty() && std::find(notes->begin(), notes->end(), n) == notes->end()) notes->push_back(n);
}

struct Resolved { bool ok = false, usedAll = false; Entry e; };

// Pick one axle from a step request.
// - Split part for that axle exists: use it directly.
// - Only the all-car part exists: allowed only when the caller explicitly chose sync, or when BOTH axles
//   requested the same change and the car offers no split part at all.  A single-axle request is NOT
//   silently satisfied with an all-car part; it returns needsSync in notes and leaves the value alone.
inline Resolved pickStep(const Availability& a, bool front, const Opt& opt, bool syncRequested,
                         bool otherRequested, bool otherSame, std::vector<std::string>* notes) {
    Resolved r;
    if (!opt.set) return r;
    const std::string dim = partNameZh(a.part);
    const std::vector<Entry>& split = front ? a.front : a.rear;
    if (!split.empty()) {
        float target = 0;
        if (!stepTarget(split, opt.steps, &target)) {
            if (opt.steps == 0) return r;
            target = split.front().value;
        }
        const Entry* e = nearestValue(split, target);
        if (e) { r.ok = true; r.usedAll = false; r.e = *e; }
        return r;
    }
    if (!a.all.empty()) {
        const bool bothSame = otherRequested && otherSame;
        const bool allowAll = syncRequested || (bothSame && !a.hasSplit());
        if (!allowAll) {
            addNote(notes, "这辆车只提供前后一起调" + dim + "的全车件；单改" +
                               (front ? "前轴" : "后轴") + "需要选择“前后同步”，已保留原值。");
            return r;
        }
        float target = 0;
        const bool have = stepTarget(a.all, opt.steps, &target);
        if (opt.steps == 0 && !have) return r;
        const Entry* e = have ? nearestValue(a.all, target) : nullptr;
        if (e) {
            r.ok = true; r.usedAll = true; r.e = *e;
            addNote(notes, "这辆车只提供前后一起调" + dim + "的全车件，已按同步方案处理，两轴一起变化。");
        }
        return r;
    }
    addNote(notes, "本车没有" + dim + "配件，已跳过。");
    return r;
}

inline float neutralOf(const std::vector<Entry>& list) {
    for (const Entry& e : list) if (std::fabs(e.value) < 1e-4f) return 0.f;
    for (const Entry& e : list) if (e.value > 0) return e.value;
    return list.empty() ? 0.f : list.back().value;
}

struct StancePick { bool ok = false; uint32_t slot = 0; Entry e; bool usedAll = false; };
// Resolve front/rear for one part, applying the joint outward limit across width/track/offset/spacer.
struct RawStance {
    StancePick heightF, heightR, trackF, trackR, widthF, widthR, camberF, camberR, offsetF, offsetR, spacerF, spacerR;
};
inline StancePick toPick(const Availability& a, bool front, const Resolved& r) {
    StancePick p;
    if (!r.ok) return p;
    p.ok = true;
    p.e = r.e;
    p.usedAll = r.usedAll;
    p.slot = r.usedAll ? slotsOf(a.part).all : (front ? slotsOf(a.part).front : slotsOf(a.part).rear);
    return p;
}

inline bool withinJointLimit(float widthDelta, float trackDelta, float offsetDelta, float spacerDelta) {
    int n = 0;
    if (widthDelta > 0.001f) ++n;
    if (trackDelta > 0.001f) ++n;
    if (offsetDelta > 0.001f) ++n;
    if (spacerDelta > 0.001f) ++n;
    if (n > 3) return false;
    const float push = std::max(0.f, widthDelta) / 0.18f + std::max(0.f, trackDelta) / 0.10f +
                       std::max(0.f, offsetDelta) / 0.06f + std::max(0.f, spacerDelta) / 0.10f;
    return push <= 1.5f;
}

inline float neutralDelta(const Availability& a, const StancePick& f, const StancePick& r) {
    float d = 0;
    auto one = [&](const std::vector<Entry>& list, const StancePick& p) {
        if (!p.ok) return;
        const float n = neutralOf(list);
        if (std::fabs(p.e.value - n) > std::fabs(d)) d = p.e.value - n;
    };
    one(a.all, f); one(a.all, r);
    one(a.front, f); one(a.front, r);
    one(a.rear, f); one(a.rear, r);
    return d;
}

inline StancePlan buildStance(const Table& table, const StanceCar& car, const StanceSpec& spec,
                              bool syncRequested = false) {
    StancePlan plan;
    if (car.suspensionLocked) {
        addNote(&plan.notes, "悬挂/几何已锁定，车高、轮距、胎宽、倾角与偏距均未改。可先解除锁定。");
        return plan;
    }
    struct Pair { StancePick f, r; };
    auto calc = [&](Part part, const Opt& fo, const Opt& ro) -> Pair {
        Pair p;
        if (!fo.set && !ro.set) return p;
        const Availability a = availability(table, part, car.listedSlots, car.fits);
        if (!a.any()) {
            const std::string dimName = partNameZh(part);
            addNote(&plan.notes, "本车未列出" + dimName + "配件，已跳过" + dimName + "。");
            return p;
        }
        const bool same = fo.set && ro.set && fo.steps == ro.steps;
        p.f = toPick(a, true, pickStep(a, true, fo, syncRequested, ro.set, same, &plan.notes));
        p.r = toPick(a, false, pickStep(a, false, ro, syncRequested, fo.set, same, &plan.notes));
        return p;
    };
    StanceSpec eff = spec;
    Pair h = calc(Part::Height, eff.heightF, eff.heightR);
    Pair w = calc(Part::Width, eff.widthF, eff.widthR);
    Pair tr = calc(Part::Track, eff.trackF, eff.trackR);
    Pair ca = calc(Part::Camber, eff.camberF, eff.camberR);
    Pair of = calc(Part::Offset, eff.offsetF, eff.offsetR);
    Pair sp = calc(Part::Spacer, eff.spacerF, eff.spacerR);

    auto outward = [&](Part part, const Pair& p) {
        const Availability a = availability(table, part, car.listedSlots, car.fits);
        float n = 0;
        if (!a.all.empty()) n = neutralOf(a.all);
        else if (!a.front.empty()) n = neutralOf(a.front);
        else if (!a.rear.empty()) n = neutralOf(a.rear);
        float d = 0;
        if (p.f.ok) d = std::max(d, p.f.e.value - n);
        if (p.r.ok) d = std::max(d, p.r.e.value - n);
        return d;
    };
    auto shrink = [&](Opt& fo, Opt& ro) {
        bool changed = false;
        if (fo.set && fo.steps > 0) { --fo.steps; changed = true; }
        if (ro.set && ro.steps > 0) { --ro.steps; changed = true; }
        return changed;
    };
    // Joint outward cap: width + track + offset + spacer pushing outward together could max out the arch.
    for (int iter = 0; iter < 12; ++iter) {
        const float wd = outward(Part::Width, w), td = outward(Part::Track, tr),
                    od = outward(Part::Offset, of), sd = outward(Part::Spacer, sp);
        if (withinJointLimit(wd, td, od, sd)) break;
        bool reduced = false;
        if (outward(Part::Spacer, sp) > 0.001f) reduced = shrink(eff.spacerF, eff.spacerR);
        if (!reduced && outward(Part::Offset, of) > 0.001f) reduced = shrink(eff.offsetF, eff.offsetR);
        if (!reduced && outward(Part::Track, tr) > 0.001f) reduced = shrink(eff.trackF, eff.trackR);
        if (!reduced && outward(Part::Width, w) > 0.001f) reduced = shrink(eff.widthF, eff.widthR);
        if (!reduced) break;
        addNote(&plan.notes, "宽度、轮距、偏距与垫距叠加已到联合限制，外扩档位已收回一档。");
        w = calc(Part::Width, eff.widthF, eff.widthR);
        tr = calc(Part::Track, eff.trackF, eff.trackR);
        of = calc(Part::Offset, eff.offsetF, eff.offsetR);
        sp = calc(Part::Spacer, eff.spacerF, eff.spacerR);
    }
    auto push = [&](const StancePick& p, const char* why) {
        if (!p.ok || !p.slot || !p.e.item) return;
        for (const auto& c : plan.changes) if (c.slot == p.slot) return;
        plan.changes.push_back({p.slot, p.e.item, p.e.value, why});
    };
    push(h.f, "车高·前轴"); push(h.r, "车高·后轴");
    push(tr.f, "轮距·前轴"); push(tr.r, "轮距·后轴");
    push(w.f, "胎宽·前轴"); push(w.r, "胎宽·后轴");
    push(ca.f, "倾角·前轴"); push(ca.r, "倾角·后轴");
    push(of.f, "偏距·前轴"); push(of.r, "偏距·后轴");
    push(sp.f, "垫距·前轴"); push(sp.r, "垫距·后轴");
    return plan;
}

// ---- 10 built-in stance presets ----
struct StancePresetDef {
    const char* key; const char* zh; const char* en; const char* zhGoal; const char* enGoal;
    int heightF, heightR, trackF, trackR, widthF, widthR, camberF, camberR, offsetF, offsetR;
};
// steps relative to neutral: + higher/wider/more angled, - lower/narrower.  0 = keep/stock neutral (the
// neutral entry itself is chosen when available).
inline const std::vector<StancePresetDef>& stancePresets() {
    static const std::vector<StancePresetDef> k = {
        {"factory", "原厂精致", "Factory refined", "原车高，前后微外扩，胎宽保持。", "Stock height, slight track widening, stock width.", 0, 0, 1, 1, 0, 0, 0, 0, 0, 0},
        {"mildlow", "日常轻低", "Daily mild low", "前后轻降，前后胎宽各加一档。", "Mild drop all round, one width step front and rear.", -1, -1, 0, 0, 1, 1, 0, 0, 0, 0},
        {"rake", "前低后高", "Front-low rake", "前部比后部多降一档，保留胎宽。", "Front one step lower than rear; width kept.", -2, -1, 0, 0, 0, 0, 0, 0, 0, 0},
        {"flush", "贴边齐平", "Flush fit", "适当降低并微调轮距或偏距，避免双重外扩。", "Mild drop with either track or offset, not both.", -1, -1, 0, 0, 0, 0, 0, 0, 1, 1},
        {"widebody", "宽体外扩", "Wide body", "前后轮距、胎宽均增加，后部更明显。", "Wider track and tyres, more at the rear.", 0, 0, 1, 2, 1, 2, 0, 0, 0, 0},
        {"musclerear", "美式宽后胎", "Muscle rear wide", "前胎原宽，后胎增加两档，后轮距适度增加。", "Stock front width, rear two steps wider and rear track wider.", 0, 0, 0, 1, 0, 2, 0, 0, 0, 0},
        {"jdm", "日系展示", "JDM show", "明显降车身，前后分调倾角，不选极端值。", "Noticeable drop, split camber front/rear, not extreme.", -2, -2, 0, 0, 0, 0, -1, -2, 0, 0},
        {"touge", "跑山街道", "Touge street", "轻降、前后适当加宽，保留反打空间。", "Mild drop, moderate track widening, keep steering travel.", -1, -1, 1, 1, 0, 0, 0, 0, 0, 0},
        {"rally", "拉力高姿态", "Rally high", "前后小幅升高，轮距和胎宽轻度增加。", "Slight lift, mild track and width increase.", 1, 1, 1, 1, 1, 1, 0, 0, 0, 0},
        {"expedition", "越野探险", "Off-road expedition", "比拉力更高，适度加宽，保留原胎质。", "Higher than rally, wider track, keeps tyre compound.", 2, 2, 1, 1, 0, 0, 0, 0, 0, 0},
    };
    return k;
}

inline StanceSpec specOf(const StancePresetDef& d) {
    StanceSpec s;
    s.heightF = {d.heightF != 0, d.heightF}; s.heightR = {d.heightR != 0, d.heightR};
    s.trackF = {d.trackF != 0, d.trackF}; s.trackR = {d.trackR != 0, d.trackR};
    s.widthF = {d.widthF != 0, d.widthF}; s.widthR = {d.widthR != 0, d.widthR};
    s.camberF = {d.camberF != 0, d.camberF}; s.camberR = {d.camberR != 0, d.camberR};
    s.offsetF = {d.offsetF != 0, d.offsetF}; s.offsetR = {d.offsetR != 0, d.offsetR};
    return s;
}

}  // namespace vehgeom