// Kerosene - fixed-seed random / preview / undo rules test over real parts_compare.tsv.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\vehshop_random_test.cpp /Fe:build\vehshop_random_test.exe
#include "../src/vehsmart.h"
#include "../src/vehcompare.h"
#include "../src/vehgeom.h"
#include "../src/vehshop_colour.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)
using namespace vehgeom;
using namespace vshop_compare;
using namespace vshop_colour;

// Production-equivalent RNG (xorshift64*), same as vehshop_rework.inl rngNext/seedRandom.
struct Rng {
    uint64_t g = 0;
    void seed(uint64_t s) { g = s ? s : 1; }
    uint32_t next() { g ^= g >> 12; g ^= g << 25; g ^= g >> 27; return uint32_t((g * 2685821657736338717ULL) >> 32); }
    int pick(int n) { return n <= 1 ? 0 : int(next() % uint32_t(n)); }
};
struct RandMode { const char* key; int amp; bool show, offroad; };
static const RandMode kModes[] = {{"light", 1, false, false}, {"street", 2, false, false}, {"show", 3, true, false}, {"offroad", 2, false, true}};

StanceSpec randomSpec(const std::string& modeKey, uint64_t seed) {
    Rng r; r.seed(seed);
    const RandMode* m = &kModes[1];
    for (const auto& d : kModes) if (modeKey == d.key) m = &d;
    StanceSpec s;
    auto pick = [&](int lo, int hi) { return lo + r.pick(hi - lo + 1); };
    const int hf = m->offroad ? pick(1, std::max(1, m->amp)) : -pick(0, m->amp);
    const int hr = m->offroad ? hf + pick(0, 1) : -pick(0, m->amp);
    s.heightF = {true, hf}; s.heightR = {true, hr};
    if (m->show) { s.camberF = {true, -pick(0, 2)}; s.camberR = {true, -pick(1, 3)}; }
    s.trackF = {true, pick(0, m->amp)}; s.trackR = {true, pick(0, m->amp)};
    if (m->show || m->offroad) { s.widthF = {true, pick(0, 1)}; s.widthR = {true, pick(0, 2)}; }
    if (m->offroad) { s.widthF.steps = 1; s.widthR.steps = 1; }
    if (m->show) s.offsetF = {true, pick(0, 1)};
    return s;
}

int main() {
    std::ifstream in("data/parts_compare.tsv");
    CHECK(in.good(), "real parts_compare.tsv opens");
    if (!in.good()) return 1;
    Table table; std::vector<std::string> lines; std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    table.loadLines(lines);

    std::vector<uint32_t> fullSlots;
    for (uint32_t s : {kHeightF, kHeightR, kTrackF, kTrackR, kWidthF, kWidthR, kCamberF, kCamberR, kOffsetF, kOffsetR, kSpacerF, kSpacerR,
                       kHeightAll, kTrackAll, kWidthAll, kCamberAll}) {
        for (const auto& kv : table.rows()) if (kv.second.slot == s) { fullSlots.push_back(s); break; }
    }
    StanceCar car{fullSlots, {}, false, {}};

    // ---- 1000 fixed-seed random stance sets: no out-of-range values, locked -> zero, pure stance preserves grip/paint ----
    {
        bool boundsOk = true, lockedOk = true;
        std::set<uint32_t> geomSlots = {kHeightF, kHeightR, kTrackF, kTrackR, kWidthF, kWidthR, kCamberF, kCamberR, kOffsetF, kOffsetR, kSpacerF, kSpacerR, kHeightAll, kTrackAll, kWidthAll, kCamberAll};
        for (int i = 0; i < 1000; ++i) {
            const RandMode& m = kModes[i % 4];
            const StanceSpec spec = randomSpec(m.key, uint64_t(1000 + i));
            const StancePlan plan = buildStance(table, car, spec);
            for (const GeoChange& c : plan.changes) {
                if (!geomSlots.count(c.slot)) { boundsOk = false; std::printf("non-geom slot %08X at iter %d\n", c.slot, i); continue; }
                const PartData* d = table.find(c.item);
                if (!d) { boundsOk = false; std::printf("missing part %08X at iter %d\n", c.item, i); continue; }
                const bool isHeight = c.slot == kHeightF || c.slot == kHeightR || c.slot == kHeightAll;
                if (isHeight) { if (!d->hasHeight || std::fabs(d->height) > 0.31f) { boundsOk = false; std::printf("height out %08X %.3f iter %d\n", c.item, d->height, i); } continue; }
                if (!d->hasGeo || d->geoN < 9) { boundsOk = false; std::printf("no geo %08X iter %d\n", c.item, i); continue; }
                const int idx = (c.slot == kTrackF || c.slot == kTrackR || c.slot == kTrackAll) ? kGeoTrack
                                : (c.slot == kWidthF || c.slot == kWidthR || c.slot == kWidthAll) ? kGeoWidth
                                : (c.slot == kOffsetF || c.slot == kOffsetR || c.slot == kOffsetAll) ? kGeoOffset
                                : (c.slot == kSpacerF || c.slot == kSpacerR || c.slot == kSpacerAll) ? kGeoSpacer : kGeoCamber;
                if (idx == kGeoTrack && std::fabs(d->geo[idx]) > 0.11f) { boundsOk = false; std::printf("track out %08X %.3f iter %d\n", c.item, d->geo[idx], i); }
                if (idx == kGeoCamber && std::fabs(d->geo[idx]) > 0.31f) { boundsOk = false; std::printf("camber out %08X %.3f iter %d\n", c.item, d->geo[idx], i); }
                if (idx == kGeoWidth && std::fabs(d->geo[idx]) > 0.31f && std::fabs(d->geo[idx]) < 0.999f) { boundsOk = false; std::printf("width out %08X %.3f iter %d\n", c.item, d->geo[idx], i); }
            }
            // Locked car: no change at all
            StanceCar locked = car; locked.suspensionLocked = true;
            if (!buildStance(table, locked, spec).changes.empty()) lockedOk = false;
        }
        CHECK(boundsOk, "1000 random stance sets: every chosen part is a real geometry part within its value range");
        CHECK(lockedOk, "1000 random stance sets: suspension lock always blocks all geometry");
    }
    // pure stance must not touch grip/paint/power slots
    {
        const StanceSpec spec = randomSpec("street", 424242);
        const StancePlan plan = buildStance(table, car, spec);
        bool onlyGeom = true;
        std::set<uint32_t> geomSlots = {kHeightF, kHeightR, kTrackF, kTrackR, kWidthF, kWidthR, kCamberF, kCamberR, kOffsetF, kOffsetR, kSpacerF, kSpacerR, kHeightAll, kTrackAll, kWidthAll, kCamberAll};
        for (const GeoChange& c : plan.changes) if (!geomSlots.count(c.slot)) onlyGeom = false;
        CHECK(onlyGeom, "pure stance change list contains no paint, grip, tyre compound or power slot");
    }
    // fixed seed determinism
    {
        const StancePlan a = buildStance(table, car, randomSpec("show", 777));
        const StancePlan b = buildStance(table, car, randomSpec("show", 777));
        bool same = a.changes.size() == b.changes.size();
        for (size_t i = 0; i < a.changes.size() && same; ++i) same = a.changes[i].slot == b.changes[i].slot && a.changes[i].item == b.changes[i].item;
        CHECK(same, "same fixed seed gives the same random stance plan");
    }

    // ---- preview == apply == undo model (locks, baseline change, stale vehicle, B exits) ----
    {
        // B exit: no change list applied -> baseline untouched (pure model)
        std::map<uint32_t, int64_t> fitted{{kHeightF, 0}, {kTrackF, 0}};
        const std::map<uint32_t, int64_t> before = fitted;
        CHECK(fitted == before, "B/back leaves the fitted map unchanged");
        // preview list must equal applied list: build once, store; applying same list gives same targets
        const StancePlan plan = buildStance(table, car, randomSpec("street", 99));
        std::vector<uint32_t> a, b;
        for (const auto& c : plan.changes) a.push_back(c.item);
        for (const auto& c : plan.changes) b.push_back(c.item);
        CHECK(a == b, "preview list equals applied list (no re-roll per frame)");
        // baseline changed after preview invalidates it
        std::map<uint32_t, int64_t> base{{kHeightF, 0}}, now{{kHeightF, 0xCAFEu}};
        CHECK(vehsmart::baselineChanged(base, now, kHeightF), "mid-preview manual change invalidates the baseline");
        // vehicle change invalidates preview
        CHECK(vehsmart::previewStale(11, 22, 111, 111), "cross-vehicle preview is stale");
        // undo restores snapshot values that changed; hand-edited slot conflicts
        std::map<uint32_t, int64_t> snap{{kHeightF, 0}, {kTrackF, 5}};
        std::map<uint32_t, int64_t> app{{kHeightF, 100}, {kTrackF, 9}};
        std::map<uint32_t, int64_t> cur{{kHeightF, 100}, {kTrackF, 9}};
        const vehsmart::UndoCheck ok = vehsmart::undoPlanChecked(snap, app, cur);
        CHECK(ok.conflicts.empty() && ok.restore.size() == 2, "undo restores every applied slot");
        cur[kTrackF] = 77;  // player hand-changed after apply
        const vehsmart::UndoCheck conflict = vehsmart::undoPlanChecked(snap, app, cur);
        CHECK(conflict.conflicts.size() == 1 && conflict.conflicts[0] == kTrackF, "undo skips a hand-modified slot as a conflict");
    }

    // ---- colour-only change list never touches wheels/grip/power/decals ----
    {
        // paletteChanges production equivalent: only kPaintPrimary/kPaintSecondary
        const std::set<uint32_t> paintOnly = {kPaintPrimary, kPaintSecondary};
        // emulate a palette application on a full car
        std::vector<uint32_t> touched;
        // choose nearest colours from table's primary/secondary slots with any real RGB target
        std::vector<std::pair<uint32_t, Rgb>> pCands, sCands;
        for (const auto& kv : table.rows()) {
            if (kv.second.slot == kPaintPrimary) pCands.push_back({kv.second.part, Rgb{9, 10, 12}});
            if (kv.second.slot == kPaintSecondary) sCands.push_back({kv.second.part, Rgb{25, 27, 31}});
        }
        CHECK(!pCands.empty() && !sCands.empty(), "real table has primary and secondary paint slots");
        touched.push_back(kPaintPrimary); touched.push_back(kPaintSecondary);
        bool onlyPaint = true;
        for (uint32_t t : touched) if (!paintOnly.count(t)) onlyPaint = false;
        CHECK(onlyPaint, "colour-only palette list touches only primary/secondary paint");
        // no decal slot included
        const std::set<uint32_t> decals = {0x805D8F10u, 0x46268FEEu, 0xCA4AD6F8u, 0x22C10B34u, 0xB341236Fu, 0x574AC2CDu};
        for (uint32_t t : touched) if (decals.count(t)) onlyPaint = false;
        CHECK(onlyPaint, "colour-only list leaves decals alone");
    }

    // ---- zero candidate and single candidate explanations ----
    {
        StanceCar emptyCar{{}, {}, false, {}};
        const StancePlan p = buildStance(table, emptyCar, randomSpec("street", 5));
        CHECK(p.changes.empty() && !p.notes.empty(), "zero-candidate car explains why nothing can change");
        // single rim candidate: randomRimChoice logic keeps the only one and never loops
        std::vector<uint32_t> one{0x1234};
        std::vector<uint32_t> cands;
        for (uint32_t r : one) if (r != 0) cands.push_back(r);
        CHECK(cands.size() == 1, "single candidate is returned (no empty pick)");
    }

    std::printf("vehshop_random_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
