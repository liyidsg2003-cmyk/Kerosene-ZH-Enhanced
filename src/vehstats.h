// Kerosene - vehicle rating / stats display rules (mod shop rework). Pure data + maths, no game calls.
#pragma once
#include "vehcompare.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace vehstats {

using vshop_compare::PartData;
using vshop_compare::Table;

struct Rating {
    bool known = false;
    int score = 0;         // 0..100
    std::string basis;     // short source note
};

struct VehicleRatings {
    bool readable = false;
    int categoryCount = 0;   // how many of the five categories are known
    std::string modelName, category;
    int overall = 0;
    Rating grip, brakes, steering, aero, stance;
    std::vector<std::string> notes;
};

inline int clamp100(float v) { return int(std::lround(std::max(0.f, std::min(100.f, v)))); }

// Score a fitted grip part: lower road/wet/off losses are better; higher peak/slide/friction are better.
// The formula maps the real decoded values into 0..100 and never calls it a measured lap time.
inline Rating rateGrip(const PartData* d) {
    Rating r;
    if (!d || !d->hasGrip()) return r;
    // Composite use: mostly dry road, with wet and off-road as secondary factors.  Each factor is normalised
    // from the observed ranges of the decoded data (loss 0..1.3; peak ~1.2..2.0; slide ~1.0..1.9).
    auto normLoss = [](float x) { return std::max(0.f, std::min(1.f, x < 0 ? 0.6f : x / 1.3f)); };
    auto normPeak = [](float x) { return x < 0 ? 0.6f : std::max(0.f, std::min(1.f, (x - 1.2f) / 0.7f)); };
    auto normSlide = [](float x) { return x < 0 ? 0.6f : std::max(0.f, std::min(1.f, (x - 1.0f) / 0.9f)); };
    const float g = 0.55f * (1.f - normLoss(d->roadLoss)) + 0.30f * normPeak(d->roadPeak) + 0.15f * normSlide(d->roadSlide);
    const float w = 0.45f * (1.f - normLoss(d->wetLoss)) + 0.35f * normPeak(d->roadPeak) + 0.20f * normSlide(d->roadSlide);
    const float o = 0.45f * (1.f - normLoss(d->offLoss)) + 0.35f * normPeak(d->offPeak) + 0.20f * normSlide(d->offSlide);
    r.score = clamp100((g * 0.6f + w * 0.25f + o * 0.15f) * 100.f);
    r.known = true;
    r.basis = "由已装轮胎的干地/湿地/越野数据换算";
    return r;
}

// Brake: the game has no independent brake upgrade (Brakes slot rows are 0 or unset in the real table).
// The only real brake modifier is on overall tune parts (Engine Tune slot 0xFB1F80FF, range 0.02..0.12).
// Accept both slots: take a non-zero brake from either; if neither has one, the rating is unknown (not a constant).
inline Rating rateBrake(const PartData* brakes, const PartData* tune) {
    Rating r;
    float brake = 0.f; bool known = false;
    if (brakes && brakes->hasBrake && brakes->brake > 0.f) { brake = brakes->brake; known = true; }
    if (tune && tune->hasBrake && tune->brake > 0.f) { brake = std::max(brake, tune->brake); known = true; }
    if (!known) return r;
    r.score = clamp100(30.f + (brake / 0.12f) * 70.f);
    r.known = true;
    r.basis = "由已装综合调校/制动件的 brake 修正值换算（无独立制动升级件）";
    return r;
}
inline Rating rateSteer(const PartData* d, bool hasFitted) {
    Rating r;
    if (!d || !d->hasSteer) return r;
    // Real Steer slot only offers 0.95 and 1.31 rad (and a -0.12 row); map the two real locks to 70 / 100.
    const float v = std::max(0.f, d->steer);
    r.score = clamp100(v >= 1.25f ? 100.f : v >= 0.9f ? 70.f : 40.f + v * 20.f);
    r.known = hasFitted;
    r.basis = "由已装转向齿条的最大打角换算（0.95 档 / 1.31 档；不是抓地）";
    return r;
}
inline Rating rateAero(const PartData* d, bool hasFitted) {
    Rating r;
    if (!d || !d->hasDrag) return r;
    // Real Aero slot values are 0 / 0.02 / 0.03; lower drag is slightly better for speed stability.
    r.score = clamp100(d->drag <= 0.001f ? 80.f : d->drag <= 0.025f ? 65.f : 55.f);
    r.known = hasFitted;
    r.basis = "由已装空气动力件的风阻修正换算（0/0.02/0.03 档；不等于下压力）";
    return r;
}
inline Rating rateStance(const std::map<uint32_t, int64_t>& current, const Table& table) {
    Rating r;
    // Prefer per-axle ride-height slots when present (Front/Rear), else the whole-car suspension height;
    // never mix both sets into one average (they can be fitted together and mean different offsets).
    float sum = 0; int n = 0;
    auto collect = [&](std::initializer_list<uint32_t> slots) -> bool {
        float s = 0; int k = 0;
        for (uint32_t slot : slots) {
            const auto it = current.find(slot);
            if (it == current.end() || it->second <= 0) continue;
            const PartData* d = table.find(uint32_t(it->second));
            if (!d || !d->hasHeight) continue;
            s += d->height; ++k;
        }
        if (k) { sum = s; n = k; return true; }
        return false;
    };
    if (!collect({0x5DABD1FEu, 0xD2BA6A19u})) collect({0xE6DE018Fu});
    if (!n) return r;
    const float h = sum / float(n);
    // -0.30..0.30 map: neutral (0) ~ 72, lower is slightly higher until scraping penalty below -0.20
    float sc = 72.f - h * 60.f;
    if (h < -0.18f) sc -= (-h - 0.18f) * 220.f;   // too low: scrape / arch penalty
    if (h > 0.12f) sc -= (h - 0.12f) * 120.f;     // too high: stability penalty
    r.score = clamp100(sc);
    r.known = true;
    r.basis = "由已装车高的有符号偏移换算（过低/过高都有扣分）";
    return r;
}

// Compose the vehicle display from fitted parts.  Missing data stays unknown (never invented).
inline VehicleRatings rateVehicle(const Table& table, const std::map<uint32_t, int64_t>& current,
                                  const std::string& modelName, const std::string& category) {
    VehicleRatings out;
    out.modelName = modelName; out.category = category;
    auto dOf = [&](uint32_t slot) -> const PartData* {
        const auto it = current.find(slot);
        if (it == current.end() || it->second <= 0) return nullptr;
        return table.find(uint32_t(it->second));
    };
    const PartData* grip = dOf(0x40665BB5u);
    if (!grip || !grip->hasGrip()) {
        // whole tyre set: resolve its linked grip child
        for (uint32_t s : {0x90C4FF07u, 0x113E14BBu}) {
            if (const PartData* t = dOf(s)) { if (const PartData* g = vshop_compare::resolveGripChild(*t, table)) { grip = g; break; } }
        }
    }
    out.grip = rateGrip(grip);
    const PartData* br = dOf(0x3A25339Au);
    const PartData* tune = dOf(0xFB1F80FFu);
    out.brakes = rateBrake(br, tune);
    const PartData* st = dOf(0x4C41A65Eu);
    out.steering = rateSteer(st, st != nullptr && st->hasSteer);
    const PartData* ae = dOf(0xF6A0EA1Cu);
    out.aero = rateAero(ae, ae != nullptr && ae->hasDrag);
    out.stance = rateStance(current, table);

    std::vector<std::pair<int, int>> known;   // score, weight
    if (out.grip.known) known.push_back({out.grip.score, 35});
    if (out.brakes.known) known.push_back({out.brakes.score, 20});
    if (out.steering.known) known.push_back({out.steering.score, 15});
    if (out.aero.known) known.push_back({out.aero.score, 10});
    if (out.stance.known) known.push_back({out.stance.score, 10});
    out.categoryCount = int(known.size());
    // At least two categories are needed before an overall score is shown: a single stance score must not
    // look like a full vehicle rating.
    if (known.size() >= 2) {
        int sum = 0, wsum = 0;
        for (const auto& p : known) { sum += p.first * p.second; wsum += p.second; }
        out.overall = wsum ? int(std::lround(float(sum) / float(wsum))) : 0;
        out.readable = true;
    }
    if (!out.grip.known) out.notes.push_back("未读到已装轮胎的抓地数据：抓地评分留空。");
    if (!out.brakes.known) out.notes.push_back("未读到综合调校/制动件的 brake 修正值：制动评分留空。");
    if (!out.steering.known) out.notes.push_back("未读到已装转向齿条的数据：转向评分留空。");
    if (!out.aero.known) out.notes.push_back("未读到已装空气动力件的数据：气动评分留空。");
    if (!out.stance.known) out.notes.push_back("未读到已装车高数据：姿态评分留空。");
    out.notes.push_back("评分来自本车已装配件的解码参数换算，用于同车前后比较，不能跨车型对比，也不代表赛事准入评级或实测圈速。");
    return out;
}

// Drivetrain & sound warning: the user observed enabling them can markedly lower the vehicle rating for an
// unknown reason.  The menu shows this as an explicit caution, not a claim of measured cause.
inline const char* drivetrainWarningZh() {
    return "注意：开启传动与声音（Drivetrain & Sound）后，车辆评分可能大幅下降，具体原因未知，实测会出现这种情况；"
           "想保持原评分可在使用后关闭它并复查车辆评分。";
}

}  // namespace vehstats
