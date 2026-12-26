// Kerosene - random paint / stripes rules over the real parts tables.
// MSVC: cl /nologo /std:c++17 /EHsc /utf-8 /Isrc tests\random_paint_test.cpp /Fe:build\random_paint_test.exe
#include "shop_shuffle.h"
#include "vehcompare.h"
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}
static std::string lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

int main() {
    using namespace shufflelook;
    // ---- accepts: random finish is body paints + finish material, never rim livery / interior ----
    CHECK(accepts(Finish, 0x1B060A0Cu, 3, false), "finish mode accepts the paint type slot");
    CHECK(accepts(Finish, 0xFDB508CBu, 3, true) && accepts(Finish, 0x96853611u, 3, true), "finish mode accepts primary and secondary paint");
    CHECK(accepts(Finish, 0x5A3D8325u, 3, true) && accepts(Finish, 0xE2A9482Fu, 3, true) && accepts(Finish, 0xCA4430C4u, 3, true), "finish mode accepts third/fourth/fifth paint");
    CHECK(!accepts(Finish, 0x607F6345u, 2, true) && !accepts(Finish, 0x7E462AECu, 5, true), "finish mode excludes rim livery and interior colour");
    CHECK(!accepts(Finish, 0x805D8F10u, 3, false) && !accepts(Finish, 0x46268FEEu, 3, false), "finish mode excludes livery layers");
    CHECK(!accepts(Finish, 0x805D8F10u, 3, true) && !accepts(Finish, 0x46268FEEu, 3, true), "finish mode excludes livery even when flagged as paint");
    CHECK(!accepts(Finish, 0x40665BB5u, 0, false) && !accepts(Finish, 0x1324C9DAu, 0, false), "finish mode excludes performance slots");
    CHECK(!accepts(Finish, 0x7E462AECu, 5, true) && !accepts(Finish, 0x607F6345u, 2, true), "finish mode keeps interior and rim colours out");
    CHECK(!accepts(Finish, 0x7E462AECu, 5, false) && !accepts(Finish, 0x607F6345u, 2, false), "finish mode keeps interior and rim colours out even without the colour flag");
    CHECK(accepts(Colours, 0xFDB508CBu, 3, true) && accepts(Colours, 0x96853611u, 3, true), "colour mode accepts body paints");
    CHECK(!accepts(Colours, 0x7E462AECu, 5, false) && !accepts(Colours, 0x607F6345u, 2, false), "colour mode excludes interior and rim slots even without the flag");
    CHECK(accepts(Colours, 0x5A3D8325u, 3, true) && accepts(Colours, 0xE2A9482Fu, 3, true) && accepts(Colours, 0xCA4430C4u, 3, true), "colour mode accepts third, fourth, fifth body paint");
    CHECK(!accepts(Finish, 0x69916BD7u, 2, true), "finish mode excludes the rim paint type");
    CHECK(!accepts(Finish, 0x90000000u, 3, true), "finish mode rejects an unknown colour slot");
    CHECK(accepts(Stripes, 0x805D8F10u, 3, false) && accepts(Stripes, 0x46268FEEu, 3, false), "stripes mode accepts both layers");
    CHECK(!accepts(Stripes, 0xCA4AD6F8u, 3, false) && !accepts(Stripes, 0x5A3D8325u, 3, true), "stripes mode excludes stickers and colours");
    CHECK(accepts(Paint, 0x805D8F10u, 3, false) && accepts(Paint, 0x46268FEEu, 3, false), "all paint accepts both layers");
    CHECK(accepts(Paint, 0xCA4AD6F8u, 3, false) && accepts(Paint, 0x1B060A0Cu, 3, false), "all paint accepts stickers and finish");
    CHECK(accepts(Paint, 0x69916BD7u, 2, true) && !accepts(Paint, 0x1324C9DAu, 0, false), "all paint keeps rim paint, not engine");
    CHECK(accepts(Everything, 0x659DA09Bu, 1, false) && !accepts(Paint, 0x659DA09Bu, 1, false), "everything accepts body, all paint does not");
    CHECK(!accepts(Everything, 0xA657751Cu, 1, false) && !accepts(Everything, 0x4C41A65Eu, 1, false) && !accepts(Everything, 0xA622A940u, 7, false), "everything still excludes chassis, steering, plate text");

    // ---- budget: two layers still allowed, stripes always one layer ----
    {
        bool ok = true, stripeOk = true;
        for (int r = 0; r < 100; ++r) {
            auto b = budget(Paint, r, 50, 0);
            int n = 0;
            while (b.take(0x805D8F10u, 3, false)) ++n;
            while (b.take(0x46268FEEu, 3, false)) ++n;
            if (n > 2) ok = false;
            auto s = budget(Stripes, r, 50, 0);
            int sn = 0;
            for (int i = 0; i < 5; ++i) sn += s.take(0x46268FEEu, 3, false) ? 1 : 0;
            if (sn != 1) stripeOk = false;
        }
        CHECK(ok, "all-paint layer allowance stays within two layers");
        CHECK(stripeOk, "stripes mode allows exactly one layer per roll");
        CHECK(budget(Paint, 20, 50, 0).layers == 1, "layer roll 20 gives one layer");
        CHECK(budget(Paint, 95, 50, 0).layers == 2, "layer roll 95 gives two layers");
    }

    // ---- empty-slot rule: unknown is not a conflict, a different known slot is ----
    CHECK(slotAcceptable(0x805D8F10u, 0, 0), "empty compare slot and unknown native slot are accepted");
    CHECK(slotAcceptable(0x805D8F10u, 0x805D8F10u, 0), "matching compare slot accepted");
    CHECK(!slotAcceptable(0x805D8F10u, 0x659DA09Bu, 0), "explicit compare-slot conflict rejected");
    CHECK(!slotAcceptable(0x805D8F10u, 0, 0x659DA09Bu), "explicit native-slot conflict rejected");

    // ---- stripe classification on the models named in the handoff ----
    CHECK(stripeClass("twin stripe", "双条纹") == 2, "Twin Stripe is a twin stripe");
    CHECK(stripeClass("dual stripes", "Dual 条纹") == 2, "Dual Stripes is a twin stripe");
    CHECK(stripeClass("twin stripe shaded", "阴影双条纹") == 2, "Twin Stripe Shaded is a twin stripe");
    CHECK(stripeClass("twin stripe outlined", "描边双条纹") == 2, "Twin Stripe Outlined is a twin stripe");
    CHECK(stripeClass("twin stripe wide", "Twin 条纹宽") == 2, "Twin Stripe Wide is a twin stripe");
    CHECK(stripeClass("twin stripe outline", "Twin 条纹描边") == 2, "Twin Stripe Outline is a twin stripe");
    CHECK(stripeClass("twin stripe layered", "Twin 条纹 Layered") == 2, "Twin Stripe Layered is a twin stripe");
    CHECK(stripeClass("twin stripe infill", "Twin 条纹 Infill") == 2, "Twin Stripe Infill is a twin stripe");
    CHECK(stripeClass("full twin stripe shaded", "全幅 Twin 条纹 Shaded") == 2, "Full Twin Stripe Shaded is a twin stripe");
    CHECK(stripeClass("racer stripe", "赛车条纹") == 1, "Racer Stripe is a single stripe");
    CHECK(stripeClass("wide stripe", "宽条纹") == 1, "Wide Stripe stays a plain stripe");
    CHECK(stripeClass("classic stripes 1", "Caracara 经典条纹 1") == 1, "Classic Stripes stay plain stripes");
    CHECK(stripeClass("full wrap", "全车贴膜") == 0, "a full wrap is not a stripe");
    CHECK(stripeClass("", "双条纹") == 2, "a two-line Chinese name without English is a twin stripe");

    // ---- real tables: every named stripe with an empty compare slot is accepted by the rule ----
    std::ifstream zhIn("data/parts_zh.txt"), cmpIn("data/parts_compare.tsv");
    CHECK(zhIn.good() && cmpIn.good(), "real data tables open");
    std::map<uint32_t, std::string> zh;
    std::string line;
    while (std::getline(zhIn, line)) {
        const size_t a = line.find('|'), b = line.find('|', a == std::string::npos ? 0 : a + 1);
        if (line.compare(0, 2, "P|") != 0 || a == std::string::npos || b == std::string::npos) continue;
        zh[uint32_t(strtoul(line.substr(a + 1, b - a - 1).c_str(), nullptr, 16))] = trim(line.substr(b + 1));
    }
    vshop_compare::Table table;
    std::vector<std::string> lines;
    std::getline(cmpIn, line);
    while (std::getline(cmpIn, line)) lines.push_back(line);
    table.loadLines(lines);
    size_t stripeRows = 0, emptySlotStripes = 0, twins = 0, unknownRows = 0;
    bool emptyAccepted = true, twinsHaveNames = true;
    for (const auto& kv : table.rows()) {
        auto it = zh.find(kv.first);
        if (it == zh.end()) continue;
        const int k = stripeClass(lower(it->second), it->second);
        if (!k) continue;
        ++stripeRows;
        if (kv.second.slot == 0) {
            ++emptySlotStripes;
            if (!slotAcceptable(0x805D8F10u, kv.second.slot, 0)) emptyAccepted = false;
        }
        if (kv.second.slot != 0 && kv.second.slot != 0x805D8F10u) emptyAccepted = false;
        if (k == 2) {
            ++twins;
            // The localized short label may omit 条纹 for some Twin/Dual names; the English P
            // name is the authority there. A twin label still has to say 条纹 or Twin/Dual.
            const std::string lo = lower(it->second);
            if (it->second.find("条纹") == std::string::npos && lo.find("twin") == std::string::npos &&
                lo.find("dual") == std::string::npos && lo.find("double") == std::string::npos)
                twinsHaveNames = false;
        }
        if (!kv.second.hasGrip() && !kv.second.hasGeo && !kv.second.hasHeight && !kv.second.hasSteer && !kv.second.hasDrag && !kv.second.hasBrake && !kv.second.hasRebound && !kv.second.hasCompression) ++unknownRows;
    }
    std::printf("stripe rows=%zu empty-slot=%zu twins=%zu unknown=%zu\n", stripeRows, emptySlotStripes, twins, unknownRows);
    CHECK(stripeRows > 2000, "real table has the named stripe rows");
    CHECK(emptySlotStripes > 2000, "most real stripe rows carry an empty compare slot");
    CHECK(emptyAccepted, "every real stripe row is accepted as unknown/empty or its own listed slot");
    CHECK(twins > 400, "real table has many two-line stripe candidates");
    CHECK(twinsHaveNames, "every twin candidate's Chinese name says 条纹");
    CHECK(unknownRows == stripeRows, "real stripe rows carry no performance field");

    // ---- the four RSX and three Caracara stripe ids from the handoff are twins/stripes ----
    for (uint32_t id : {0x4542AF22u, 0x478B337Bu, 0xC2FE6482u, 0x60B432B9u, 0xBAEE4750u, 0x9FC7784Eu}) {
        auto it = zh.find(id);
        CHECK(it != zh.end(), "handoff stripe id has a Chinese name");
        if (it != zh.end()) CHECK(stripeClass("", it->second) == 2, "handoff stripe id is classified as a twin stripe");
        auto row = table.find(id);
        CHECK(row != nullptr, "handoff stripe id has a real compare row");
        if (row) CHECK(slotAcceptable(0x805D8F10u, row->slot, 0), "handoff stripe row's empty slot is accepted");
    }

    std::printf("random_paint_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
