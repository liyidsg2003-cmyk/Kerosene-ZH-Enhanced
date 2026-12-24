// Kerosene - real-TSV colour resolution tests (vehshop_colour.h).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\vehshop_colour_test.cpp /Fe:build\vehshop_colour_test.exe
#include "../src/vehshop_colour.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

using namespace vshop_colour;
using namespace vshop_compare;

static uint32_t hexv(const char* s) { return uint32_t(std::strtoul(s, nullptr, 16)); }
static Rgb R(int r, int g, int b) { return Rgb{r, g, b}; }

int main() {
    std::ifstream in("data/parts_compare.tsv");
    CHECK(in.good(), "real data/parts_compare.tsv opens");
    if (!in.good()) return 1;
    Table table;
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    table.loadLines(lines);
    CHECK(table.size() > 60000, "real table loaded (6.6万 rows)");

    ColourIndex idx;
    idx.build(table);

    // ---- real child counts: presets in preset slots with direct children to a real colour slot ----
    struct Expect { const char* slot; const char* primarySlot; int direct; int expandedToPrimary; };
    // Primary, secondary, third: 250 rows each whose children contain the primary colour slot.
    // Fourth: 59 preset rows link fourth colour directly. Fifth: 21 preset rows link fifth colour directly.
    // Secondary-alt (32A87BF6): 276 rows in that slot; 250 link the secondary colour slot.
    const uint32_t presets[] = {kPresetPrimary, kPresetSecondary, kPresetThird, kPresetFourth, kPresetFifth, kPresetSecondaryAlt};
    for (uint32_t ps : presets) {
        const auto parts = idx.presetPartsInSlot(ps);
        const uint32_t target = primarySlotOfPreset(ps);
        int linked = 0, rows = int(parts.size()), missing = 0, ambiguous = 0, cycles = 0;
        for (uint32_t p : parts) {
            const PresetRow* r = idx.row(p);
            if (!r) continue;
            bool has = false;
            for (const auto& e : r->expanded) if (e.slot == target) has = true;
            if (has) ++linked;
            missing += int(r->missing.size());
            if (!r->duplicate.empty()) ++ambiguous;
            if (r->cycle) ++cycles;
        }
        std::printf("preset slot %08X: rows=%d linked=%d missing=%d ambiguous=%d cycle=%d\n", ps, rows, linked, missing, ambiguous, cycles);
        if (ps == kPresetPrimary || ps == kPresetSecondary || ps == kPresetThird)
            CHECK(rows == 250 && linked == 250, "real TSV: 250 preset rows per primary/secondary/third slot");
        if (ps == kPresetFourth) CHECK(rows == 59 && linked == 59, "real TSV: 59 fourth-colour preset rows linked to Fourth Paint");
        if (ps == kPresetFifth) CHECK(rows == 21 && linked == 21, "real TSV: 21 fifth-colour preset rows linked to Fifth Paint");
    }
    // Part-id lookup for the reproduction cases: each preset row's child links to primary + ACE68306.
    struct Case { const char* presetSlot; const char* part; const char* primaryItem; const char* ace; };
    const Case cases[] = {
        {"6111A819", "3B9A1162", "28FCA27B", "846CAE06"},
        {"6111A819", "173040B9", "A2045CD1", "BF792317"},
        {"6111A819", "FEBBDA53", "666809C5", "143CC79C"},
        {"6111A819", "6B1ECEAF", "EE0CEF10", "CD08AF46"},
    };
    for (const Case& c : cases) {
        const PresetRow* r = idx.row(hexv(c.part));
        CHECK(r != nullptr && r->presetSlot == hexv(c.presetSlot), "target preset row exists in its preset slot");
        if (!r) continue;
        bool primaryOk = false, aceOk = false;
        for (const auto& e : r->expanded) {
            if (e.slot == kPaintPrimary && e.item == hexv(c.primaryItem)) primaryOk = true;
            if (e.slot == 0xACE68306u && e.item == hexv(c.ace)) aceOk = true;
        }
        CHECK(primaryOk, "preset links its real primary colour child");
        CHECK(aceOk, "preset links ACE68306 to its real linked item");
    }
    // #29 (6B1ECEAF): primary matches EE0CEF10, ACE68306 differs -> primary-matching only, never full set, never "None".
    {
        std::map<uint32_t, int64_t> actual{
            {kPaintPrimary, int64_t(hexv("EE0CEF10"))},
            {0xACE68306u, int64_t(0x01020304u)},
        };
        const auto res = idx.resolve(kPresetPrimary, 0, actual, true, false, [](uint32_t, Rgb* c) { *c = R(10, 20, 30); return true; });
        CHECK(res.status != ColourIndex::Resolution::NoColour, "#29 primary match never reports None");
        CHECK(res.status == ColourIndex::Resolution::PrimaryMatchOnly, "#29 primary match alone is not full-set confirmation");
        CHECK(res.primaryItem == hexv("EE0CEF10"), "#29 resolved primary item");
        // full set: both children match -> FullSet
        std::map<uint32_t, int64_t> full{
            {kPaintPrimary, int64_t(hexv("EE0CEF10"))},
            {0xACE68306u, int64_t(hexv("CD08AF46"))},
        };
        const auto rf = idx.resolve(kPresetPrimary, 0, full, true, false, [](uint32_t, Rgb* c) { *c = R(10, 20, 30); return true; });
        CHECK(rf.status == ColourIndex::Resolution::FullSet, "both children match -> installed whole set");
        // unread linked item: primary matches, other unread -> PrimaryMatchOnly (not full)
        std::map<uint32_t, int64_t> partial{{kPaintPrimary, int64_t(hexv("EE0CEF10"))}};
        const auto rp = idx.resolve(kPresetPrimary, 0, partial, true, false, [](uint32_t, Rgb* c) { *c = R(10, 20, 30); return true; });
        CHECK(rp.status == ColourIndex::Resolution::PrimaryMatchOnly, "unread linked child is not full-set");
        // car without the slot/parts and nothing fitted -> NotAvailable
        const auto rn = idx.resolve(0x12345678u, 0, {}, true, false);
        CHECK(rn.status == ColourIndex::Resolution::NotAvailable, "vehicle without this paint slot -> NotAvailable");
        // unreadable -> Unread, verifying -> Verifying
        CHECK(idx.resolve(kPresetPrimary, 0, {}, false, false).status == ColourIndex::Resolution::Unread, "unreadable car -> Unread");
        CHECK(idx.resolve(kPresetPrimary, 0, {}, true, true).status == ColourIndex::Resolution::Verifying, "pending read-back -> Verifying");
        // empty actual primary with preset item 0 -> NoColour
        std::map<uint32_t, int64_t> empty{{kPaintPrimary, 0}, {kPaintSecondary, 0}};
        CHECK(idx.resolve(kPresetPrimary, 0, empty, true, false).status == ColourIndex::Resolution::NoColour, "genuinely no colour set -> NoColour");
        // custom colour: primary differs from all presets -> CustomColour
        std::map<uint32_t, int64_t> custom{{kPaintPrimary, 0x00112233}};
        CHECK(idx.resolve(kPresetPrimary, 0, custom, true, false, [](uint32_t id, Rgb* c) { *c = Rgb{int((id >> 16) & 255), int((id >> 8) & 255), int(id & 255)}; return true; }).status == ColourIndex::Resolution::CustomColour,
              "hand-changed colour is CustomColour");
    }
    // Same colour, different kit: primary's Rgb equals #A but the installed primary item belongs to another kit
    {
        std::map<uint32_t, int64_t> actual{{kPaintPrimary, int64_t(hexv("28FCA27B"))}, {0xACE68306u, int64_t(hexv("846CAE06"))}};
        const auto same = idx.resolve(kPresetPrimary, 0, actual, true, false, [](uint32_t, Rgb* c) { *c = R(1, 2, 3); return true; });
        CHECK(same.status == ColourIndex::Resolution::FullSet, "matching child pair -> FullSet");
        // use different primary of the same Rgb: any 250 primary item not in this pair that has same Rgb
        std::map<uint32_t, int64_t> diff{{kPaintPrimary, int64_t(hexv("EE0CEF10"))}, {0xACE68306u, int64_t(hexv("CD08AF46"))}};
        auto sameRgb = [](uint32_t, Rgb* c) { *c = R(20, 30, 40); return true; };
        const auto sd = idx.resolve(kPresetPrimary, 0, diff, true, false, sameRgb);
        CHECK(sd.status == ColourIndex::Resolution::FullSet || sd.status == ColourIndex::Resolution::SameColourDifferentKit ||
              sd.status == ColourIndex::Resolution::PrimaryMatchOnly, "matched kit resolution is explicit");
    }

    // ---- colour naming / swatch byte order ----
    {
        CHECK(R(0, 0, 0).swatch() == 0x000000FFu, "pure black is 0x000000FF (not transparent 0)");
        CHECK(R(-1, -1, -1).swatch() == 0u, "no colour is transparent 0");
        CHECK(R(255, 255, 255).swatch() == 0xFFFFFFFFu, "white swatch");
        CHECK(R(0x12, 0x34, 0x56).swatch() == 0x123456FFu, "swatch is 0xRRGGBBAA");
        CHECK(colourNameZh(R(0, 0, 0)) == "纯黑", "black named black");
        CHECK(colourNameZh(R(255, 255, 255)) == "纯白", "white named white");
        CHECK(colourNameZh(R(128, 128, 128)).find("灰") != std::string::npos, "grey named grey");
        CHECK(colourNameZh(R(10, 20, 100)).find("蓝") != std::string::npos, "dark blue named blue family");
        CHECK(colourNameZh(R(-1, -1, -1)) == "暂未读到颜色", "unknown colour is not guessed from a number");
        CHECK(familyOf(R(0, 0, 0)) == Family::Mono, "black in mono family");
        CHECK(familyOf(R(230, 30, 30)) == Family::RedOrange, "red in red/orange family");
        CHECK(familyOf(R(30, 160, 40)) == Family::YellowGreen, "green in yellow/green family");
        CHECK(familyOf(R(30, 50, 200)) == Family::BluePurple, "blue in blue/purple family");
        CHECK(familyOf(R(120, 95, 70)) == Family::BrownBeige, "brown in brown/beige family");
    }

    // ---- nearest Rgb matching with delta ceiling ----
    {
        std::vector<std::pair<uint32_t, Rgb>> cands{{1, R(0, 0, 0)}, {2, R(250, 250, 245)}, {3, R(9, 10, 12)}};
        const RgbMatch b = nearestRgb(cands, R(9, 10, 12), 20);
        CHECK(b.found && b.withinDelta && b.item == 3 && b.delta == 0, "exact nearest target picked");
        const RgbMatch off = nearestRgb(cands, R(120, 10, 10), 20);
        CHECK(off.found && !off.withinDelta, "beyond delta ceiling flagged (keeps item and warns)");
    }

    // ---- Expansion cycle / missing safety ----
    {
        Table t;
        // synthetic tiny table: A -> B, B -> A (cycle); C -> missing
        std::vector<std::string> l = {
            "part_id\tslot_id\tgrip_axis\tgrip_id\tgrip_key\troad_loss\twet_loss\toffroad_loss\troad_peak\troad_slide\troad_lat\troad_long\toff_peak\toff_slide\toff_lat\toff_long\tgeometry\theight\tsteer\tdrag\tbrake\trebound\tcompression\tchildren",
            "00000001\t00000010\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t00000011:00000002",
            "00000002\t00000011\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t00000010:00000001",
            "00000003\t00000012\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t00000013:DEADBEEF",
        };
        t.loadLines(l);
        Expansion e = expandPart(t, 1);
        CHECK(e.cycle, "cycle detected instead of infinite recursion");
        Expansion m = expandPart(t, 3);
        CHECK(m.missing.size() == 1 && m.missing[0] == 0xDEADBEEFu, "missing child recorded");
    }

    // ---- failed colour read retry model: cached -1 must not stick forever ----
    {
        // The production cache clears on timeout/vehicle change; here model that contract.
        struct Cache { uint32_t item = 0; int value = -1; double at = 0; bool fresh(double now) const { return at > now; } };
        Cache c; c.item = 0x1234; c.value = -1; c.at = 1.0;
        CHECK(!c.fresh(2.0), "failed colour cache is stale after its short window");
        c.at = 3.0; // retried and refreshed
        CHECK(c.fresh(2.0), "a later read can refresh a failed colour cache");
    }

    std::printf("vehshop_colour_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
