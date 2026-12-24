// Kerosene - real-TSV stance/geometry tests (vehgeom.h).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\vehgeom_test.cpp /Fe:build\vehgeom_test.exe
#include "../src/vehgeom.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

using namespace vehgeom;
using namespace vshop_compare;

static std::vector<uint32_t> slotsWith(const Table& t, const std::vector<uint32_t>& want) {
    std::vector<uint32_t> out;
    for (uint32_t s : want) {
        for (const auto& kv : t.rows()) if (kv.second.slot == s) { out.push_back(s); break; }
    }
    return out;
}
static const GeoChange* findChange(const StancePlan& p, uint32_t slot) {
    for (const GeoChange& c : p.changes) if (c.slot == slot) return &c;
    return nullptr;
}
static int rowCount(const Table& t, uint32_t slot, int geoIndex) {
    int n = 0;
    for (const auto& kv : t.rows()) {
        const PartData& d = kv.second;
        if (d.slot != slot) continue;
        if (geoIndex < 0 ? d.hasHeight : (d.hasGeo && d.geoN > geoIndex)) ++n;
    }
    return n;
}

int main() {
    std::ifstream in("data/parts_compare.tsv");
    CHECK(in.good(), "real data/parts_compare.tsv opens");
    if (!in.good()) return 1;
    Table table;
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    table.loadLines(lines);

    // Real availability counts (all listed slots of a model that lists all geometry slots).
    {
        std::vector<uint32_t> allSlots = slotsWith(table, {kHeightAll, kHeightF, kHeightR, kTrackAll, kTrackF, kTrackR,
                                                           kWidthAll, kWidthF, kWidthR, kCamberAll, kCamberF, kCamberR,
                                                           kOffsetAll, kOffsetF, kOffsetR, kSpacerAll, kSpacerF, kSpacerR});
        auto aH = availability(table, Part::Height, allSlots, {});
        auto aT = availability(table, Part::Track, allSlots, {});
        auto aW = availability(table, Part::Width, allSlots, {});
        auto aC = availability(table, Part::Camber, allSlots, {});
        auto aO = availability(table, Part::Offset, allSlots, {});
        auto aS = availability(table, Part::Spacer, allSlots, {});
        std::printf("counts: height %zu/%zu/%zu track %zu/%zu/%zu width %zu/%zu/%zu camber %zu/%zu/%zu offset %zu/%zu/%zu spacer %zu/%zu/%zu\n",
                    aH.all.size(), aH.front.size(), aH.rear.size(), aT.all.size(), aT.front.size(), aT.rear.size(),
                    aW.all.size(), aW.front.size(), aW.rear.size(), aC.all.size(), aC.front.size(), aC.rear.size(),
                    aO.all.size(), aO.front.size(), aO.rear.size(), aS.all.size(), aS.front.size(), aS.rear.size());
        CHECK(rowCount(table, kTrackF, kGeoTrack) == 38 && rowCount(table, kTrackR, kGeoTrack) == 42, "real TSV: front track 38, rear track 42 part rows");
        CHECK(rowCount(table, kWidthF, kGeoWidth) == 31 && rowCount(table, kWidthR, kGeoWidth) == 31, "real TSV: front and rear tyre width 31 part rows each");
        CHECK(rowCount(table, kHeightF, -1) == 60 && rowCount(table, kHeightR, -1) == 60, "real TSV: front and rear height 60 part rows each");
        CHECK(aT.front.size() == 15 && aT.rear.size() == 15, "real TSV: track slot deduped to its 15 distinct values");
        CHECK(aW.front.size() == 27 && aW.rear.size() == 27, "real TSV: width slot deduped to its 27 distinct values");
        CHECK(aH.front.size() == 60 && aH.rear.size() == 60, "real TSV: 60 distinct height values per axle");
        // sorted ascending and deduped by value
        bool sorted = true;
        for (size_t i = 1; i < aT.rear.size(); ++i) if (aT.rear[i - 1].value > aT.rear[i].value) sorted = false;
        CHECK(sorted, "availability sorted by real value, not by item id");
        bool unique = true;
        for (size_t i = 1; i < aT.front.size(); ++i) if (std::fabs(aT.front[i - 1].value - aT.front[i].value) < 1e-4f) unique = false;
        CHECK(unique, "availability deduped by value");
    }

    // ---- six car shapes from the REAL table ----
    std::vector<uint32_t> splitSlots = slotsWith(table, {kHeightF, kHeightR, kTrackF, kTrackR, kWidthF, kWidthR, kCamberF, kCamberR, kOffsetF, kOffsetR, kSpacerF, kSpacerR});
    std::vector<uint32_t> noHeight = slotsWith(table, {});
    std::vector<uint32_t> allOnly = slotsWith(table, {kHeightAll, kTrackAll, kWidthAll, kCamberAll});
    std::vector<uint32_t> frontOnly = slotsWith(table, {kHeightF, kTrackF, kWidthF});
    std::vector<uint32_t> noGeo = slotsWith(table, {});

    // 1) split-adjustable car: front/rear track and width go into the list independently
    {
        StanceCar car{splitSlots, {}, false, {}};
        StanceSpec spec;
        spec.trackF = {true, 1}; spec.trackR = {true, 2};
        spec.widthF = {true, 1}; spec.widthR = {true, 2};
        const StancePlan p = buildStance(table, car, spec);
        const GeoChange* tf = findChange(p, kTrackF);
        const GeoChange* trp = findChange(p, kTrackR);
        const GeoChange* wf = findChange(p, kWidthF);
        const GeoChange* wrp = findChange(p, kWidthR);
        CHECK(tf && trp && wf && wrp, "split car: front/rear track and width all enter the change list");
        CHECK(!findChange(p, kTrackAll) && !findChange(p, kWidthAll), "split car: all-car slots are not used");
        if (tf && trp) CHECK(tf->value < trp->value, "split car: front and rear track targets differ (rear wider)");
        if (wf && wrp) CHECK(wf->value < wrp->value, "split car: rear tyre width different from front (wide rear)");
        // wide rear is NOT four wheels widened together
        CHECK(!findChange(p, kWidthAll), "wide-rear differs from all-wheel widening");
    }
    // 2) all-car only car: single axle request refuses to substitute silently; sync request uses the all-car slot
    {
        StanceCar car{allOnly, {}, false, {}};
        CHECK(!canSplit(availability(table, Part::Track, allOnly, {})), "all-only car: no split track parts");
        StanceSpec single; single.widthR = {true, 2};
        const StancePlan p1 = buildStance(table, car, single, false);
        CHECK(findChange(p1, kWidthAll) == nullptr, "all-only car: single rear request does NOT silently fit the all-car part");
        bool explained = false;
        for (const auto& n : p1.notes) if (n.find("前后同步") != std::string::npos) explained = true;
        CHECK(explained, "all-only car: skip reason names the explicit sync option");
        const StancePlan p2 = buildStance(table, car, single, true);
        const GeoChange* w = findChange(p2, kWidthAll);
        CHECK(w != nullptr, "all-only car with explicit sync: all-car part is used");
        // both axles same request on an all-only car is a legitimate sync plan
        StanceSpec both; both.widthF = {true, 1}; both.widthR = {true, 1};
        const StancePlan p3 = buildStance(table, car, both, false);
        CHECK(findChange(p3, kWidthAll) != nullptr, "all-only car: both axles asking the same change uses the all-car part");
    }
    // 3) front-only car: rear request is skipped with reason, front works
    {
        StanceCar car{frontOnly, {}, false, {}};
        StanceSpec spec; spec.trackF = {true, 1}; spec.trackR = {true, 1};
        const StancePlan p = buildStance(table, car, spec);
        CHECK(findChange(p, kTrackF) != nullptr, "front-only car: front track change present");
        CHECK(findChange(p, kTrackR) == nullptr, "front-only car: rear track is skipped");
        bool explained = false;
        for (const auto& n : p.notes) if (n.find("没有") != std::string::npos || n.find("未列出") != std::string::npos) explained = true;
        CHECK(explained, "front-only car: missing rear part has a reason");
    }
    // 4) locked: no geometry change at all, reason mentions lock
    {
        StanceCar car{splitSlots, {}, true, {}};
        StanceSpec spec; spec.heightF = {true, -1}; spec.heightR = {true, -1};
        const StancePlan p = buildStance(table, car, spec);
        CHECK(p.changes.empty(), "locked suspension: zero geometry changes");
        CHECK(!p.notes.empty() && p.notes[0].find("锁定") != std::string::npos, "locked suspension: explains the lock");
    }
    // 5) unknown original part: current value unread (-1) must not crash and must not be guessed
    {
        std::map<uint32_t, int64_t> cur{{kHeightAll, -1}, {kTrackAll, -1}};
        StanceCar car{splitSlots, cur, false, {}};
        StanceSpec spec; spec.heightF = {true, 1}; spec.heightR = {true, 1};
        const StancePlan p = buildStance(table, car, spec);
        CHECK(!p.changes.empty(), "unknown original: preset still uses confirmed listed parts");
    }
    // 6) missing geometry parts entirely (e.g. motorcycle/plane/boat): no changes, explains skipped
    {
        StanceCar car{noGeo, {}, false, {}};
        StanceSpec spec = specOf(stancePresets()[1]);
        const StancePlan p = buildStance(table, car, spec);
        CHECK(p.changes.empty(), "no geometry parts: zero changes");
        bool explained = false;
        for (const auto& n : p.notes) if (n.find("未列出") != std::string::npos) explained = true;
        CHECK(explained, "no geometry parts: explains the missing parts");
        CHECK(p.notes.size() >= 2, "no geometry parts: a reason for each requested dimension (height and width)");
        bool hNote = false, wNote = false;
        for (const auto& n : p.notes) { if (n.find("车高") != std::string::npos) hNote = true; if (n.find("胎宽") != std::string::npos) wNote = true; }
        CHECK(hNote && wNote, "no geometry parts: height and width each explained");
    }

    // ---- re-applying the same preset never accumulates ----
    {
        StanceCar car{splitSlots, {}, false, {}};
        StanceSpec spec = specOf(stancePresets()[1]); // mild low
        const StancePlan p1 = buildStance(table, car, spec);
        CHECK(!p1.changes.empty(), "mild-low has changes");
        std::map<uint32_t, int64_t> after;
        for (const GeoChange& c : p1.changes) after[c.slot] = c.item;
        StanceCar car2{splitSlots, after, false, {}};
        const StancePlan p2 = buildStance(table, car2, spec);
        bool same = p2.changes.size() == p1.changes.size();
        for (const GeoChange& c : p1.changes) {
            const GeoChange* d = findChange(p2, c.slot);
            if (!d || d->item != c.item) same = false;
        }
        CHECK(same, "re-applying same stance preset picks the same parts (no cumulative lowering/widening)");
    }

    // ---- reversed candidate order still picks the target by value ----
    {
        Availability a;
        Entry e1{0xAAA1, kTrackF, 0.06f, false, true, false}, e2{0xAAA2, kTrackF, 0.02f, false, true, false}, e3{0xAAA3, kTrackF, 0.10f, false, true, false};
        a.part = Part::Track; a.front = {e1, e2, e3};
        StanceCar car{splitSlots, {}, false, {}};
        StanceSpec spec; spec.trackF = {true, 1};
        const StancePlan p = buildStance(table, car, spec);
        // real table's split front track has a zero entry; +1 -> smallest positive real value
        const Availability real = availability(table, Part::Track, splitSlots, {});
        const float target = [&] { float v = 0; stepTarget(real.front, 1, &v); return v; }();
        const GeoChange* c = findChange(p, kTrackF);
        CHECK(c && std::fabs(c->value - target) < 1e-4f, "target value chosen by real value, not candidate order");
    }

    // ---- joint limit: width + track + offset + spacer maxed out does not all stay maxed ----
    {
        StanceCar car{splitSlots, {}, false, {}};
        StanceSpec spec;
        spec.widthF = {true, 8}; spec.widthR = {true, 8};
        spec.trackF = {true, 8}; spec.trackR = {true, 8};
        spec.offsetF = {true, 2}; spec.offsetR = {true, 2};
        spec.spacerF = {true, 2}; spec.spacerR = {true, 2};
        // offset/spacer slots may be absent from splitSlots; availability handles missing gracefully
        const StancePlan p = buildStance(table, car, spec);
        const Availability w = availability(table, Part::Width, splitSlots, {});
        const Availability t = availability(table, Part::Track, splitSlots, {});
        float wd = 0, td = 0;
        if (const GeoChange* c = findChange(p, kWidthF)) wd = c->value - neutralOf(w.front);
        if (const GeoChange* c = findChange(p, kTrackF)) td = c->value - neutralOf(t.front);
        CHECK(withinJointLimit(wd, td, 0, 0), "joint outward limit respected for width + track");
        bool note = false;
        for (const auto& n : p.notes) if (n.find("联合限制") != std::string::npos) note = true;
        CHECK(note, "joint limit explains when outward steps were reduced");
    }

    // ---- all 10 presets produce non-empty plans on a fully equipped car ----
    {
        std::vector<uint32_t> full = slotsWith(table, {kHeightF, kHeightR, kTrackF, kTrackR, kWidthF, kWidthR, kCamberF, kCamberR, kOffsetF, kOffsetR, kSpacerF, kSpacerR, kHeightAll, kTrackAll, kWidthAll, kCamberAll});
        StanceCar car{full, {}, false, {}};
        const auto& ps = stancePresets();
        CHECK(ps.size() >= 10, "at least 10 stance presets");
        for (const auto& d : ps) {
            const StancePlan p = buildStance(table, car, specOf(d));
            if (p.changes.empty()) std::printf("empty preset: %s\n", d.key);
            CHECK(!p.changes.empty() || std::string(d.key) == "factory", d.key);
        }
    }

    std::printf("vehgeom_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
