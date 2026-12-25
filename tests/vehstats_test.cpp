// Kerosene - vehicle rating rules test over real data/parts_compare.tsv (vehstats.h).
#include "../src/vehstats.h"
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)
using namespace vshop_compare;

int main() {
    std::ifstream in("data/parts_compare.tsv");
    CHECK(in.good(), "real parts_compare.tsv opens");
    if (!in.good()) return 1;
    Table table; std::vector<std::string> lines; std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    table.loadLines(lines);
    // real grip part #13: values come from the table, score known
    uint32_t grip13 = 0, brake = 0, tune = 0, steer = 0, drag = 0, height = 0;
    for (const auto& kv : table.rows()) {
        const PartData& d = kv.second;
        if (d.slot == 0x40665BB5u && d.gripId == 13) grip13 = d.part;
        if (d.slot == 0xFB1F80FFu && d.hasBrake && d.brake > 0.05f && !tune) tune = d.part;
        if (d.slot == 0x4C41A65Eu && d.hasSteer && d.steer > 1.0f && !steer) steer = d.part;
        if (d.slot == 0xF6A0EA1Cu && d.hasDrag && !drag) drag = d.part;
        if (d.slot == 0x5DABD1FEu && d.hasHeight && d.height < -0.05f && !height) height = d.part;
    }
    CHECK(grip13 && tune && steer && drag && height, "real table supplies each rated part (brake via tune)");
    std::map<uint32_t, int64_t> fitted{{0x40665BB5u, (int64_t)(grip13)}, {0xFB1F80FFu, (int64_t)(tune)},
                                       {0x4C41A65Eu, (int64_t)(steer)}, {0xF6A0EA1Cu, (int64_t)(drag)},
                                       {0x5DABD1FEu, (int64_t)(height)}};
    const vehstats::VehicleRatings r = vehstats::rateVehicle(table, fitted, "Test Car", "Sports");
    CHECK(r.readable && r.overall >= 0 && r.overall <= 100, "overall rating within 0..100 from real parts");
    CHECK(r.grip.known && r.grip.score >= 0 && r.grip.score <= 100, "grip rating known and bounded");
    CHECK(r.brakes.known && r.steering.known && r.aero.known && r.stance.known, "all five categories known with real parts");
    CHECK(r.brakes.score > 30, "brake score reflects real tune brake field (not constant 35)");
    // empty car: no invented ratings
    const vehstats::VehicleRatings empty = vehstats::rateVehicle(table, {}, "Empty", "");
    CHECK(!empty.readable, "no fitted data: readable false");
    CHECK(!empty.grip.known && !empty.brakes.known, "no fitted data: individual ratings stay unknown");
    CHECK(!empty.notes.empty(), "unreadable car explains why");
    // warning mentions score drop and unknown cause
    const std::string warn = vehstats::drivetrainWarningZh();
    CHECK(warn.find("评分") != std::string::npos && warn.find("下降") != std::string::npos && warn.find("未知") != std::string::npos,
          "drivetrain warning states score drop with unknown cause");
    // pure black etc unaffected; scores deterministic
    CHECK(vehstats::rateVehicle(table, fitted, "x", "").overall == r.overall, "rating deterministic");
    // brake source: Brakes slot has 0 in the real table, so no brake rating without a tune brake value
    {
        std::map<uint32_t, int64_t> onlyBrake{{0x3A25339Au, int64_t(brake)}};
        const vehstats::VehicleRatings b = vehstats::rateVehicle(table, onlyBrake, "x", "");
        CHECK(!b.brakes.known, "Brakes slot alone (0 modifier) gives no brake rating");
        // tune values map to different scores: pick two real tunes with different brake values
        uint32_t t1 = 0, t2 = 0; float b1 = 0, b2 = 0;
        for (const auto& kv : table.rows()) {
            const PartData& d = kv.second;
            if (d.slot != 0xFB1F80FFu || !d.hasBrake || d.brake <= 0) continue;
            if (!t1) { t1 = d.part; b1 = d.brake; }
            else if (d.brake != b1) { t2 = d.part; b2 = d.brake; break; }
        }
        CHECK(t1 && t2 && b1 != b2, "real table has two tunes with different brake values");
        if (t1 && t2) {
            const vehstats::VehicleRatings r1 = vehstats::rateVehicle(table, {{0xFB1F80FFu, int64_t(t1)}}, "x", "");
            const vehstats::VehicleRatings r2 = vehstats::rateVehicle(table, {{0xFB1F80FFu, int64_t(t2)}}, "x", "");
            CHECK(r1.brakes.known && r2.brakes.known && r1.brakes.score != r2.brakes.score, "different tune brake values give different brake scores");
            CHECK(!r1.readable, "a single rated category (brake only) does not produce an overall score");
        }
    }
    // steer and aero tiers from real table values
    {
        vehstats::Rating s95, s131, a0, a02;
        for (const auto& kv : table.rows()) {
            const PartData& d = kv.second;
            if (d.slot == 0x4C41A65Eu && d.hasSteer) {
                if (std::fabs(d.steer - 0.95f) < 0.01f) s95 = vehstats::rateSteer(&d, true);
                if (std::fabs(d.steer - 1.31f) < 0.01f) s131 = vehstats::rateSteer(&d, true);
            }
            if (d.slot == 0xF6A0EA1Cu && d.hasDrag) {
                if (d.drag <= 0.001f) a0 = vehstats::rateAero(&d, true);
                if (std::fabs(d.drag - 0.02f) < 0.001f) a02 = vehstats::rateAero(&d, true);
            }
        }
        CHECK(s95.known && s131.known && s131.score > s95.score, "steer 1.31 rates above 0.95");
        CHECK(a0.known && a02.known && a0.score >= a02.score, "lower drag rates >= higher drag");
    }
    // whole tyre kit resolves grip child when grip slot is empty
    {
        uint32_t kit = 0;
        for (const auto& kv : table.rows()) {
            const PartData& d = kv.second;
            if (d.slot == 0x90C4FF07u && vshop_compare::resolveGripChild(d, table)) { kit = d.part; break; }
        }
        CHECK(kit != 0, "real table has a whole tyre kit resolving to a grip child");
        if (kit) {
            const vehstats::VehicleRatings k = vehstats::rateVehicle(table, {{0x90C4FF07u, int64_t(kit)}}, "x", "");
            CHECK(k.grip.known, "whole tyre kit gives a grip rating when grip slot is empty");
        }
    }
    std::printf("vehstats_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
