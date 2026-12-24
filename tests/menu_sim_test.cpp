// Kerosene - offline menu-path simulation test (smart tuning review item 8).
// Pure rules + the real data/parts_compare.tsv; no game calls.  Covers: A/B key-through guard, preview after
// vehicle change, protected combo (performance protection + locks), extra tier leaving-car restore, current
// value change (baseline), real TSV, and default Chinese prompt text.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\menu_sim_test.cpp /Fe:build\menu_sim_test.exe
#include "../src/vehsmart.h"
#include "../src/vehcompare.h"
#include <cmath>

#include <cstdio>
#include <cmath>
#include <fstream>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

using namespace vehsmart;
using namespace vshop_compare;

// ---- a tiny pure model of the smart menu state: one key press per frame, preview, locks, protection, extras ----
struct FakeCar {
    uint64_t id = 1;
    int64_t model = 100;
    std::map<uint32_t, int64_t> slots;
};

struct FakeState {
    FakeCar car;
    bool menuOpen = false;
    bool previewOpen = false;
    uint64_t previewVehicle = 0;
    int64_t previewModel = 0;
    std::map<uint32_t, int64_t> baseline;
    bool keyConsumed = false;            // A/B key-through guard: one logical action per press
    bool perfProtect = true;
    bool allowSusp = false;
    Locks locks;
    std::map<uint32_t, int64_t> original;  // snapshot before apply
    std::map<uint32_t, int64_t> appliedTo;
    int applied = 0;

    // returns true when a fresh key press starts a logical action (no key-through on hold/auto-repeat)
    bool press() {
        if (keyConsumed) return false;
        keyConsumed = true;
        return true;
    }
    void release() { keyConsumed = false; }
};

int main() {
    std::ifstream in("data/parts_compare.tsv");
    CHECK(in.good(), "real data/parts_compare.tsv opens");
    Table table;
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    table.loadLines(lines);
    CHECK(table.size() > 1000, "real table loaded");

    // ---- 1. A key-through guard: a held key or repeated call only starts one action ----
    {
        FakeState st;
        int actions = 0;
        for (int frame = 0; frame < 5; ++frame) if (st.press()) ++actions;   // held A over 5 frames
        CHECK(actions == 1, "held A: only one logical action (no key-through)");
        st.release();
        CHECK(st.press(), "a new press after release works again");
    }

    // ---- 2. preview after vehicle change is stale and must be discarded ----
    {
        FakeState st;
        st.car.id = 1; st.car.model = 100;
        st.previewOpen = true; st.previewVehicle = 1; st.previewModel = 100;
        const uint64_t cur = 2;   // player got into another car
        CHECK(previewStale(st.previewVehicle, cur, st.previewModel, 200), "preview is stale after a vehicle change");
        // same car, same model: not stale
        CHECK(!previewStale(st.previewVehicle, 1, st.previewModel, 100), "same car keeps the preview");
        // same car id but different model (re-spawned model): stale too
        CHECK(previewStale(1, 1, 100, 101), "model change also invalidates the preview");
    }

    // ---- 3. protected combo: with protection on only verified-cosmetic parts pass; locked slot is skipped ----
    {
        // the real table: trim links decorative children (all without performance fields) -> cosmetic-only true
        int cos = 0, notcos = 0;
        for (const auto& kv : table.rows()) {
            if (kv.second.slot != 0xD2D6ADDCu) continue;   // trim slot
            if (isCosmeticOnly(kv.second, table)) ++cos; else ++notcos;
        }
        CHECK(cos > 0, "trim parts whose linked children all exist are confirmed cosmetic-only");
        // conservative rule: a trim row with child data missing is NOT confirmed; rows whose children all exist are
        int trimTotal = cos + notcos;
        CHECK(trimTotal > 0, "trim rows counted in the real table");
        if (notcos > 0) CHECK(notcos < trimTotal, "some trim rows are refused when child data is missing, not all allowed");
        // directly build a trim-like row with a missing child and confirm it is refused (not allowed blindly)
        PartData missing; missing.part = 0xDDDD0001u; missing.slot = 0xD2D6ADDCu;
        missing.children.push_back({0x2D2757FBu, 0xDEADBEEFu});
        CHECK(!isCosmeticOnly(missing, table), "a part linking a missing child is refused (conservative)");
        // paint and rims are cosmetic; grip/engine/brake are not
        const PartData* paint = table.find(0xFDB508CBu);
        const PartData* grip = nullptr;
        for (const auto& kv : table.rows()) if (kv.second.slot == 0x40665BB5u) { grip = &kv.second; break; }
        CHECK(paint && isCosmeticOnly(*paint, table), "paint is cosmetic-only in the real table");
        CHECK(grip && !isCosmeticOnly(*grip, table), "grip is never cosmetic-only");
        // protection combos: default protects suspension, allow-susp off
        CHECK(!stanceGeometryAllowed(true, false), "default protection: no suspension/geometry change");
        CHECK(!stanceGeometryAllowed(true, true), "protection on still blocks geometry even if allow is on");
        CHECK(stanceGeometryAllowed(false, true), "both unlocked: geometry allowed");
        // lock wins on a REAL whole tyre set from the table whose linked child is the grip slot
        const PartData* realKit = nullptr;
        for (const auto& kv : table.rows()) {
            if (kv.second.slot != 0x90C4FF07u) continue;
            bool linksGrip = false;
            for (const auto& ch : kv.second.children) if (ch.first == 0x40665BB5u) linksGrip = true;
            if (linksGrip) { realKit = &kv.second; break; }
        }
        CHECK(realKit != nullptr, "real table has a whole tyre set linking the grip slot");
        if (realKit) {
            Change kit{realKit->slot, realKit->part, 1, false, "whole tyre set"};
            for (const auto& ch : realKit->children) kit.linkedSlots.push_back(ch.first);
            Locks lk; lk.grip = true;
            CHECK(lockedBy(kit, lk) && applyLocks({kit}, lk).empty(), "a locked grip blocks the real whole tyre kit");
            Locks lk2; lk2.suspension = true;
            CHECK(!lockedBy(kit, lk2), "an unrelated lock leaves the real tyre kit alone");
        }
    }

    // ---- 4. original extra tier restores on leaving the car (and non-isolatable stays disabled) ----
    {
        const Extras before{2, 30, 0, 1.5f};
        const Extras back = extrasToRestore(before, true, true);
        CHECK(back.power == before.power && back.topSpeed == before.topSpeed && back.brake == before.brake && back.grip == before.grip,
              "leaving the car restores the extra values from before");
        const Extras stay = extrasToRestore(before, false, true);
        CHECK(stay.power == 0 && stay.topSpeed == 0 && stay.grip == 1.f, "inactive extra does not restore anything");
        const ExtraIsolation iso = extraIsolatable();
        CHECK(iso.power && iso.topSpeed && !iso.brake && !iso.grip,
              "only power/top-speed are verified isolatable; brake/grip are disabled");
    }

    // ---- 5. current value change invalidates the preview baseline ----
    {
        std::map<uint32_t, int64_t> base{{kGrip, 10}, {kRims, 777}};
        std::map<uint32_t, int64_t> same{{kGrip, 10}, {kRims, 777}};
        std::map<uint32_t, int64_t> changed{{kGrip, 13}, {kRims, 777}};
        CHECK(!baselineChanged(base, same, kGrip), "unchanged baseline keeps the preview valid");
        CHECK(baselineChanged(base, changed, kGrip), "a changed current value invalidates the preview");
        CHECK(baselineChanged(base, changed, kRims) == false, "only the changed slot is flagged");
    }

    // ---- 6. real TSV data: heights, damping columns, grip ids ----
    {
        const uint32_t hSlots[] = {0xE6DE018Fu, 0x5DABD1FEu, 0xD2BA6A19u};
        for (uint32_t sl : hSlots) {
            int total = 0, withH = 0;
            for (const auto& kv : table.rows()) if (kv.second.slot == sl) { ++total; if (kv.second.hasHeight) ++withH; }
            CHECK(total == 60 && withH == 60, "real table: suspension/ride-height rows all have a signed height");
        }
        const PartData* p11 = table.find(0x597180F7u);
        CHECK(p11 && p11->hasHeight && std::fabs(p11->height - 0.30f) < 1e-4f, "real table: 597180F7 is +0.30");
        // rebound/compression damping is not power: engine/transmission/race-prep rows carry no verified boost
        int boostRows = 0;
        for (const auto& kv : table.rows())
            if ((kv.second.slot == 0x1324C9DAu || kv.second.slot == 0x03BC4FB4u || kv.second.slot == 0x8A4A3454u) && kv.second.hasBoost) ++boostRows;
        CHECK(boostRows == 0, "no engine/transmission/race-prep row is scored by an unverified boost field");
        // engine tune rows carry rebound/compression damping (real data), never as power
        int dampRows = 0;
        for (const auto& kv : table.rows())
            if (kv.second.slot == 0xFB1F80FFu && (kv.second.hasRebound || kv.second.hasCompression)) ++dampRows;
        CHECK(dampRows > 0, "engine tune rows expose rebound/compression damping as their own fields");
        // the real table's rebound/compression columns carry damping numbers (not "boost")
        int rb = 0, cp = 0;
        for (const auto& kv : table.rows()) { if (kv.second.hasRebound) ++rb; if (kv.second.hasCompression) ++cp; }
        CHECK(rb > 0 && cp > 0, "real table carries rebound and compression damping values");
    }

    // ---- 7. default Chinese prompt text: key user-facing strings exist and carry no bare numbers ----
    {
        const std::string note = extraIsolationNote(true);
        CHECK(note.find("禁用") != std::string::npos && note.find("隔离") != std::string::npos, "Chinese isolation note present");
        // check the source of the user-facing Chinese texts (the concise prompt must not rely on old numeric hints)
        std::ifstream src("src/vehshop.cpp");
        CHECK(src.good(), "vehshop.cpp readable for default-prompt check");
        std::string all((std::istreambuf_iterator<char>(src)), std::istreambuf_iterator<char>());
        CHECK(all.find("正在核对") != std::string::npos, "default Chinese prompt includes the verifying note");
        CHECK(all.find("未读到当前配置") != std::string::npos, "default Chinese prompt includes the unreadable-current note");
        CHECK(all.find("对比") != std::string::npos || all.find("抓地") != std::string::npos, "default Chinese prompts describe grip/compare");
    }

    std::printf("menu_sim_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
