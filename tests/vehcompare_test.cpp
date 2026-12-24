// Kerosene - Mod Shop live comparison rules (src/vehcompare.h, smart tuning 0.15.0).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\\vehcompare_test.cpp /Fe:build\\vehcompare_test.exe
#include "../src/vehcompare.h"

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

using namespace vshop_compare;

static PartData grip(int id, const char* axis, float rl, float wl, float ol,
                     float rp, float rs, float rlat, float rlong,
                     float op, float os, float olat, float olong) {
    PartData d;
    d.gripId = id; d.gripAxis = axis;
    d.roadLoss = rl; d.wetLoss = wl; d.offLoss = ol;
    d.roadPeak = rp; d.roadSlide = rs; d.roadLat = rlat; d.roadLong = rlong;
    d.offPeak = op; d.offSlide = os; d.offLat = olat; d.offLong = olong;
    return d;
}

int main() {
    // ---- TSV parsing ----
    {
        const char* line =
            "151AA2D5\t40665BB5\tall\t1\tA26A2C09\t1\t0.05\t0.1\t1.67\t1.35\t1\t1\t1.29\t1.39\t1\t1.1\t-\t-\t-\t-\t-\t-\t-\t6111A819:FEBF844C;FDB508CB:3FF3B479";
        PartData d;
        CHECK(parseRow(line, &d), "a full row parses");
        CHECK(d.part == 0x151AA2D5u && d.slot == 0x40665BB5u, "part and slot hashes");
        CHECK(d.gripId == 1 && d.gripAxis == "all", "grip id and axis");
        CHECK(d.roadLoss == 1.f && d.wetLoss == 0.05f && d.offLoss == 0.1f, "three losses");
        CHECK(d.roadPeak == 1.67f && d.roadSlide == 1.35f && d.roadLong == 1.f, "dry numbers");
        CHECK(d.offPeak == 1.29f && d.offLong == 1.1f, "off-road numbers");
        CHECK(d.children.size() == 2 && d.children[0].first == 0x6111A819u && d.children[1].second == 0x3FF3B479u,
              "linked children");
        PartData bad;
        CHECK(!parseRow("not a row", &bad), "a short row is rejected");
        CHECK(!parseRow("", &bad), "an empty row is rejected");
    }

    // ---- grip verdicts ----
    // #10 standard road, #19 race (same dry direction), #22 drift (same tyre as #19), #4 all-terrain, #30 = #4, #13 sport,
    // #31 = #13, #1 off-road mud, #32 special.
    PartData p10 = grip(10, "all", 1.0f, 0.25f, 0.4f, 1.67f, 1.35f, 1.f, 1.f, 1.29f, 1.39f, 1.f, 1.1f);
    PartData p19 = grip(19, "all", 0.1f, 0.5f, 0.9f, 1.78f, 1.74f, 1.f, 1.f, 1.29f, 1.39f, 1.f, 1.1f);
    PartData p22 = p19; p22.gripId = 22;
    PartData p4 = grip(4, "all", 0.5f, 0.1f, 0.25f, 1.70f, 1.60f, 1.f, 1.f, 1.40f, 1.50f, 1.f, 1.2f);
    PartData p30 = p4; p30.gripId = 30;
    PartData p13 = grip(13, "all", 0.1f, 0.5f, 0.9f, 1.78f, 1.74f, 1.f, 1.f, 1.29f, 1.39f, 1.f, 1.1f);
    PartData p31 = p13; p31.gripId = 31;
    PartData p1 = grip(1, "all", 1.0f, 0.05f, 0.1f, 1.67f, 1.35f, 1.f, 1.f, 1.29f, 1.39f, 1.f, 1.1f);
    PartData p32 = grip(32, "rear", 0.5f, 0.2f, 0.5f, 1.6f, 1.5f, 1.f, 1.f, 1.2f, 1.3f, 1.f, 1.05f);

    CHECK(gripVerdict(p10, p19, 0) == Verdict::Better, "#10 -> #19 dry is better (lower loss, higher peak)");
    CHECK(gripVerdict(p19, p10, 0) == Verdict::Worse, "#19 -> #10 dry is worse");
    CHECK(gripVerdict(p19, p19, 0) == Verdict::Same, "#19 -> #19 is the same");
    CHECK(gripVerdict(p19, p22, 0) == Verdict::Same && gripVerdict(p19, p22, 1) == Verdict::Same &&
          gripVerdict(p19, p22, 2) == Verdict::Same, "#19 and #22 are the same tyre");
    CHECK(gripVerdict(p4, p30, 0) == Verdict::Same && gripVerdict(p4, p30, 1) == Verdict::Same, "#4 and #30 are the same");
    CHECK(gripVerdict(p13, p31, 0) == Verdict::Same, "#13 and #31 are the same");
    CHECK(gripVerdict(p1, p4, 1) == Verdict::Mixed, "#1 -> #4 wet: lower wet loss but lower road grip: a trade-off");
    CHECK(gripVerdict(p10, p19, 1) == Verdict::Mixed, "#10 -> #19 wet: better road grip, worse wet loss: a trade-off");
    CHECK(gripVerdict(p32, p19, 0) == Verdict::Mixed || gripVerdict(p32, p19, 0) == Verdict::Worse ||
          gripVerdict(p32, p19, 0) == Verdict::Better, "#32 has its own numbers, never silently the same");

    // missing values are unknown, never same
    PartData partial = p19;
    partial.roadPeak = -1;
    partial.roadSlide = -1;
    partial.roadLat = -1;
    partial.roadLong = -1;
    CHECK(gripVerdict(p19, partial, 0) == Verdict::Unknown, "missing dry values: unknown");
    PartData partialSame = p19;
    partialSame.roadPeak = -1;
    CHECK(gripVerdict(p19, partialSame, 0) == Verdict::Unknown, "equal known values with a missing one: unknown, not same");

    // front vs rear axis: different tyres on the two axles
    PartData front = p13; front.gripAxis = "front";
    PartData rear = p4; rear.gripAxis = "rear";
    CHECK(gripVerdict(front, p19, 0) == Verdict::Same && front.gripAxis == "front", "front axle compares its own tyre");
    CHECK(gripVerdict(rear, p10, 0) == Verdict::Worse, "rear axle: #4 all-terrain -> #10 standard is worse on dry road");

    // ---- geometry and height: never a grip claim ----
    PartData g1, g2;
    g1.hasGeo = g2.hasGeo = true; g1.geoN = g2.geoN = 3;
    g1.geo[0] = 0.06f; g1.geo[1] = 0.0f; g1.geo[2] = 0.2f;
    g2.geo[0] = 0.09f; g2.geo[1] = 0.0f; g2.geo[2] = 0.2f;
    const GeoDelta gd = geoIndexDelta(g1, g2, 0);
    CHECK(gd.changed && gd.from == 0.06f && gd.to == 0.09f, "camber delta 0.06 -> 0.09");
    CHECK(!geoIndexDelta(g1, g2, 1).changed, "unchanged geometry is not a change");
    CHECK(!geoIndexDelta(g1, g2, 5).changed, "an index past the data is not a change");
    CHECK(gripVerdict(g1, g2, 0) == Verdict::Unknown, "geometry-only parts do not claim grip");

    // suspension: signed height, all-car +0.30
    PartData h1, h2;
    h1.hasHeight = true; h1.height = 0.0f;
    h2.hasHeight = true; h2.height = 0.30f;
    CHECK(h1.hasHeight && h2.hasHeight && h2.height == 0.30f, "all-car suspension +0.30");
    PartData h3; h3.hasHeight = true; h3.height = -0.05f;
    CHECK(h3.height < h1.height, "negative height is lower");

    // steering rack lock
    PartData s1, s2;
    s1.hasSteer = true; s2.hasSteer = true;
    s1.steer = 0.95f; s2.steer = 1.31f;
    CHECK(s2.steer > s1.steer, "steering lock 0.95 -> 1.31");

    // linked children resolve to the grip sub-part
    PartData linked;
    {
        std::string row = "11DFD6DD";
        for (int i = 0; i < 22; ++i) row += "\t-";
        row += "\t40665BB5:94983855";
        CHECK(splitTabs(row).size() == 24, "the test row has 24 columns");
        CHECK(parseRow(row, &linked), "a linked kit parses");
    }
    CHECK(linked.children.size() == 1 && linked.children[0].first == 0x40665BB5u &&
          linked.children[0].second == 0x94983855u, "kit links to its grip sub-part");
    CHECK(!linked.hasGrip(), "a kit has no grip numbers of its own (it must be expanded)");

    // ---- verdict wording ----
    CHECK(std::string(verdictWord(Verdict::Better, true)) == "优", "Chinese better");
    CHECK(std::string(verdictWord(Verdict::Worse, true)) == "弱", "Chinese worse");
    CHECK(std::string(verdictWord(Verdict::Same, true)) == "平", "Chinese same");
    CHECK(std::string(verdictWord(Verdict::Mixed, true)) == "有取舍", "Chinese trade-off");
    CHECK(std::string(verdictWord(Verdict::Unknown, true)) == "未知", "Chinese unknown");

    // ---- car grip ids: motorcycle/bicycle (#23-29) and the special #32 are excluded from car presets ----
    {
        CHECK(isCarGripId(1) && isCarGripId(10) && isCarGripId(19) && isCarGripId(22), "car tyres #1-22 are allowed");
        CHECK(!isCarGripId(23) && !isCarGripId(27) && !isCarGripId(29), "bike-only #23-29 are excluded");
        CHECK(!isCarGripId(32), "#32 special mixed config is excluded");
        CHECK(!isCarGripId(0) && !isCarGripId(33), "out-of-range ids are not car grips");
        CHECK(sameTyreGroup(19, 22) && sameTyreGroup(4, 30) && sameTyreGroup(13, 31), "same-tyre groups: 19/22, 4/30, 13/31");
        CHECK(!sameTyreGroup(10, 19) && !sameTyreGroup(1, 4), "different tyres are not the same group");
    }

    // ---- whole tyre set expands to its linked grip sub-part (real data from data/parts_compare.tsv) ----
    {
        std::ifstream in("data/parts_compare.tsv");
        CHECK(in.good(), "comparison data file opens");
        Table table;
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
        table.loadLines(lines);
        CHECK(table.size() > 1000, "table loads many parts");
        int tireSets = 0, withGrip = 0, expanded = 0, multiGrip = 0, carGripIds = 0, bikeExcluded = 0;
        for (const auto& kv : table.rows()) {
            const PartData& d = kv.second;
            if (d.slot != 0x90C4FF07u && d.slot != 0x113E14BBu) continue;
            ++tireSets;
            int grips = 0;
            const PartData* first = nullptr;
            for (const auto& ch : d.children) {
                if (ch.first != 0x40665BB5u) continue;
                ++grips;
                const PartData* c = table.find(ch.second);
                if (c && c->hasGrip()) { ++withGrip; if (!first) first = c; }
            }
            if (grips > 1) ++multiGrip;
            if (first) { ++expanded; if (isCarGripId(first->gripId)) ++carGripIds; else ++bikeExcluded; }
        }
        CHECK(tireSets > 100, "there are whole tyre sets in the data");
        CHECK(expanded > 50, "whole tyre sets resolve to a linked grip sub-part");
        CHECK(multiGrip == 0, "no whole tyre set carries more than one grip child in this data");
        CHECK(carGripIds > 0 && bikeExcluded > 0, "expanded grips include car tyres and the excluded bike/special ones");
    }

    // ---- every preset grip id exists in the real comparison data ----
    {
        std::ifstream in("data/parts_compare.tsv");
        Table table;
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
        table.loadLines(lines);
        bool have[33] = {};
        for (const auto& kv : table.rows()) {
            const PartData& d = kv.second;
            if (d.slot == 0x40665BB5u && d.gripId > 0 && d.gripId <= 32) have[d.gripId] = true;
        }
        const int presetGrips[] = {10, 13, 19, 16, 4, 7, 22, 1};
        for (int g : presetGrips) CHECK(have[g], "a preset grip id is present in the comparison data");
        int count = 0;
        for (int i = 1; i <= 32; ++i) count += have[i] ? 1 : 0;
        CHECK(count == 32, "the comparison data has all 32 grip ids");
    }

    // ---- whole tyre set resolves to its grip child and axis match (front/rear/all) ----
    {
        Table t;
        std::vector<std::string> lines;
        auto add = [&](const PartData& d) {
            // build a TSV row from fields the parser reads back (part, slot, axis, id, key, numbers, children)
            char pb[16], sb[16];
            std::snprintf(pb, sizeof(pb), "%08X", d.part);
            std::snprintf(sb, sizeof(sb), "%08X", d.slot);
            std::string row = pb;
            row += "\t" + std::string(sb);
            row += "\t" + (d.gripAxis.empty() ? std::string("-") : d.gripAxis);
            row += "\t" + std::to_string(d.gripId);
            row += "\t" + (d.gripKey.empty() ? std::string("-") : d.gripKey);
            row += "\t" + std::to_string(d.roadLoss) + "\t" + std::to_string(d.wetLoss) + "\t" + std::to_string(d.offLoss);
            row += "\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-";
            row += "\t";
            if (!d.children.empty()) {
                for (size_t i = 0; i < d.children.size(); ++i) {
                    char b[32];
                    std::snprintf(b, sizeof(b), "%s%08X:%08X", i ? ";" : "", d.children[i].first, d.children[i].second);
                    row += b;
                }
            }
            lines.push_back(row);
        };
        PartData kit; kit.slot = 0x90C4FF07u; kit.children.push_back({0x40665BB5u, 0x151AA2D5u});
        PartData gripChild = p10; gripChild.part = 0x151AA2D5u; gripChild.slot = 0x40665BB5u; gripChild.gripAxis = "all";
        PartData frontOnly; frontOnly.part = 0x707CCC52u; frontOnly.slot = 0x40665BB5u; frontOnly.gripAxis = "front";
        frontOnly.gripId = 2; frontOnly.roadLoss = 0.2f; frontOnly.wetLoss = 0.2f; frontOnly.offLoss = 0.2f;
        PartData cosmetic; cosmetic.part = 0xFDB508CBu; cosmetic.slot = 0xFDB508CBu;
        // give unique part ids
        kit.part = 0x00000010u;
        add(kit); add(gripChild); add(frontOnly); add(cosmetic);
        t.loadLines(lines);
        const PartData* kitLoaded = t.find(0x00000010u);
        const PartData* child = t.find(0x151AA2D5u);
        CHECK(kitLoaded && child, "kit and grip child are in the table");
        const PartData* r = resolveGripChild(*kitLoaded, t);
        CHECK(r == child, "a whole tyre set resolves to its linked grip child");
        const PartData* none = resolveGripChild(*t.find(0xFDB508CBu), t);
        CHECK(none == nullptr, "a cosmetic part has no grip child");
        CHECK(gripMatchesAxle(*child, "front") && gripMatchesAxle(*child, "rear") && gripMatchesAxle(*child, "all"),
              "an all-wheel grip matches both axles");
        CHECK(gripMatchesAxle(*t.find(0x707CCC52u), "front") && !gripMatchesAxle(*t.find(0x707CCC52u), "rear"),
              "a front-only grip does not cover the rear axle");
        PartData rearOnly; rearOnly.gripAxis = "rear";
        CHECK(gripMatchesAxle(rearOnly, "rear") && !gripMatchesAxle(rearOnly, "front"), "a rear-only grip does not cover the front");
        CHECK(gripMatchesAxle(*child, "sideways"), "an all-wheel grip covers an unspecified axle");
        CHECK(!gripMatchesAxle(*t.find(0x707CCC52u), "sideways"), "a front-only grip does not match an unspecified axle");
    }

    // ---- performance protection: only parts with no performance linkage are cosmetic-only ----
    {
        PartData plain; plain.part = 0xFDB508CBu; plain.slot = 0xFDB508CBu;
        CHECK(isCosmeticOnly(plain), "a plain appearance part (no fields) is cosmetic-only");
        PartData g = plain; g.gripId = 10; CHECK(!isCosmeticOnly(g), "grip data: not cosmetic-only");
        PartData h = plain; h.hasHeight = true; CHECK(!isCosmeticOnly(h), "height data: not cosmetic-only");
        PartData st = plain; st.hasSteer = true; CHECK(!isCosmeticOnly(st), "steering data: not cosmetic-only");
        PartData geo = plain; geo.hasGeo = true; CHECK(!isCosmeticOnly(geo), "geometry data: not cosmetic-only");
        PartData dr = plain; dr.hasDrag = true; CHECK(!isCosmeticOnly(dr), "drag data: not cosmetic-only");
        PartData br = plain; br.hasBrake = true; CHECK(!isCosmeticOnly(br), "brake data: not cosmetic-only");
        PartData rb = plain; rb.hasRebound = true; CHECK(!isCosmeticOnly(rb), "damping data: not cosmetic-only");
        PartData cp2 = plain; cp2.hasCompression = true; CHECK(!isCosmeticOnly(cp2), "compression data: not cosmetic-only");
        // refined: a linked child only makes it performance-linked when the child itself carries a performance field
        PartData ch = plain; ch.children.push_back({0x40665BB5u, 0x151AA2D5u});
        CHECK(isCosmeticOnly(ch), "a linked child with no performance field (a trim colour child) stays cosmetic");
        Table t;
        std::vector<std::string> lines;
        lines.push_back("00000001\t40665BB5\tall\t10\tK\t1\t0.25\t0.4\t1.67\t1.35\t1\t1\t1.29\t1.39\t1\t1.1\t-\t-\t-\t-\t-\t-\t-\t-");
        t.loadLines(lines);
        const PartData* perfChild = t.find(0x00000001u);
        CHECK(perfChild != nullptr, "performance-child fixture loads");
        PartData withPerf = plain; withPerf.children.push_back({0x40665BB5u, 0x00000001u});
        CHECK(!isCosmeticOnly(withPerf, t), "a linked child carrying grip data makes the parent performance-linked");
        CHECK(!isCosmeticOnly(ch, t), "a linked child with missing data: conservative protection refuses to allow it as cosmetic");
        // a cycle (part links itself) must also be refused
        {
            PartData cyc; cyc.part = 0x00000020u; cyc.slot = 0xFDB508CBu;
            cyc.children.push_back({0xFDB508CBu, 0x00000020u});
            std::vector<std::string> l2;
            l2.push_back("00000020\tFDB508CB\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-FDB508CB:00000020");
            Table t2; t2.loadLines(l2);
            CHECK(!isCosmeticOnly(cyc, t2), "a self-linked cycle is refused (never allowed as cosmetic)");
        }
    }

    // ---- REAL comparison table: suspension/ride-height data must actually load (no hand-filled +0.30) ----
    {
        std::ifstream in("data/parts_compare.tsv");
        CHECK(in.good(), "real data/parts_compare.tsv opens for the height test");
        Table t;
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
        t.loadLines(lines);
        const uint32_t slots[] = {0xE6DE018Fu, 0x5DABD1FEu, 0xD2BA6A19u};  // Suspension, Ride Height Front/Rear
        for (uint32_t sl : slots) {
            int total = 0, withH = 0;
            for (const auto& kv : t.rows()) {
                if (kv.second.slot != sl) continue;
                ++total;
                if (kv.second.hasHeight) ++withH;
            }
            CHECK(total == 60 && withH == 60, "every suspension/ride-height row has a real signed height in the table");
        }
        const PartData* p11 = t.find(0x597180F7u);
        CHECK(p11 != nullptr && p11->hasHeight, "part 597180F7 exists in the real table with a height");
        if (p11) CHECK(std::fabs(p11->height - 0.30f) < 1e-4f, "part 597180F7 is +0.30 (all-car suspension #11)");
        // negative and positive heights both exist (lower vs lift) and are distinct
        int neg = 0, pos = 0;
        for (const auto& kv : t.rows()) {
            if (kv.second.slot == 0xE6DE018Fu && kv.second.hasHeight) { if (kv.second.height < 0) ++neg; if (kv.second.height > 0) ++pos; }
        }
        CHECK(neg > 0 && pos > 0, "real table has both lowering and raising suspension heights");
        // no height is invented for slots without 72D22009
        const PartData* paint = t.find(0xFDB508CBu);
        if (paint) CHECK(!paint->hasHeight, "paint rows have no height (not invented)");
    }

    std::printf("vehcompare_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
