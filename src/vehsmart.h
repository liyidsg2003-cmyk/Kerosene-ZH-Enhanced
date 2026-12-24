// Kerosene - smart tuning pure rules (0.15.0).  No game calls: unit tested offline (tests/vehsmart_test.cpp).
// Covers: lock priority, three-tier preset differentiation, preview staleness, undo diff (including empty
// slots and unknown values), and extra-tier restore.  vehshop.cpp uses these rules.
#pragma once
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace vehsmart {

constexpr uint32_t kRims = 0x5FBD8E4Du, kGrip = 0x40665BB5u, kSusp = 0xE6DE018Fu,
                   kRideFront = 0x5DABD1FEu, kRideRear = 0xD2BA6A19u, kCamber = 0x22102152u,
                   kTrack = 0x2709D15Cu, kOffset = 0x6132676Bu, kWheelWidth = 0xAFF34718u,
                   kRimSize = 0x39D5E253u, kSteer = 0x4C41A65Eu, kEngine = 0x1324C9DAu,
                   kBrakes = 0x3A25339Au, kTrans = 0x03BC4FB4u, kAero = 0xF6A0EA1Cu,
                   kSpoiler = 0x8CB81681u, kRacePrep = 0x8A4A3454u, kProBuilds = 0x46E7A30Fu,
                   kTune = 0xFB1F80FFu, kPaint = 0xFDB508CBu, kLivery = 0x805D8F10u,
                   kTrim = 0xD2D6ADDCu, kHeadlights = 0x1E614435u;

struct Change {
    uint32_t slot = 0, item = 0;   // item 0 with op=1 keeps; op=2 removes (empty-slot restore)
    int op = 1;                    // 1 fit/keep, 2 remove
    bool anyPart = false;
    std::string why;
    std::vector<uint32_t> linkedSlots;  // slots a kit/whole set also changes (linked sub-parts)
};

struct Locks { bool paint = false, rim = false, grip = false, suspension = false, power = false; };
struct Extras { int power = 0, topSpeed = 0, brake = 0; float grip = 1.f; };

// A change touches a lock when its slot — or any slot of a kit it links (a whole tyre set also changes the
// grip, etc.) — is in a locked group.  Lock wins over every preset: a kit that links a locked slot is skipped
// as a whole (plan: 联动违反锁则跳过整件).
inline bool slotLocked(uint32_t slot, const Locks& l) {
    switch (slot) {
    case 0x607F6345u: return l.paint||l.rim;
    case 0x6111A819u: case 0x0EE0D415u: case 0xAF7C31ECu: case 0x6B7CD98Du: case 0xFCC27E2Bu:
    case 0x32A87BF6u: case 0x5A3D8325u: case 0xE2A9482Fu: case 0xCA4430C4u:
    case 0xACE68306u: case 0x7F520968u: case 0x05271C29u: case 0x68DBE4F2u: case 0x69D2023Bu:
    case kPaint: case 0x7E462AECu: case 0x96853611u: return l.paint;
    case kRims: return l.rim;
    case kGrip: return l.grip;
    case 0x45331854u: case 0x7C20A488u: case 0x5B3D6626u: case 0x3E67C803u:
    case 0xF75A745Au: case 0x96C92330u: case 0x53C722E4u: case 0x3DB98196u:
    case 0x8B99C9BCu: case 0xE2CC7268u: case 0x79259AC6u: case 0xC603838Cu: case 0x8CBB1281u:
    case 0x011A656Du: case 0xF58F0E57u: case 0x70CC453Cu:
    case kSusp: case kRideFront: case kRideRear: case kCamber: case kTrack: case kOffset: case kWheelWidth: case kRimSize: return l.suspension;
    case kEngine: case kBrakes: case kTrans: return l.power;
    default: return false;
    }
}
inline bool lockedBy(const Change& ch, const Locks& l) {
    if (slotLocked(ch.slot, l)) return true;
    for (uint32_t s : ch.linkedSlots) if (slotLocked(s, l)) return true;
    return false;
}

// Lock priority: drop any change the locks forbid.
inline std::vector<Change> applyLocks(const std::vector<Change>& in, const Locks& l) {
    std::vector<Change> out;
    for (const Change& ch : in) if (!lockedBy(ch, l)) out.push_back(ch);
    return out;
}

// Plan: apply whole kits/sets first, then single parts (先整套后单件).  A change is "whole" when its part links
// sub-parts (linkedSlots non-empty) or is a whole tyre set/Tires (Rear).
inline bool isWholeKit(const Change& ch) {
    return !ch.linkedSlots.empty() || ch.slot == 0x90C4FF07u || ch.slot == 0x113E14BBu;
}
inline std::vector<Change> orderWholeFirst(const std::vector<Change>& in) {
    std::vector<Change> whole, single;
    for (const Change& ch : in) (isWholeKit(ch) ? whole : single).push_back(ch);
    whole.insert(whole.end(), single.begin(), single.end());
    return whole;
}

// One change per slot, first wins.
inline std::vector<Change> dedupe(const std::vector<Change>& in) {
    std::vector<Change> out;
    std::map<uint32_t, bool> seen;
    for (const Change& ch : in) {
        if (seen.count(ch.slot)) continue;
        seen[ch.slot] = true;
        out.push_back(ch);
    }
    return out;
}

// Three tiers (plan: ① 原厂强化 mild, ② 正常极限 full, ③ 额外增强 opt-in extras):
//   0 = mild: keep the car's character, only mild slots (tune, brakes, transmission) plus a same-class grip;
//   1 = full: every compatible game part in the base list;
//   2 = full + extras (the caller adds the extras, never as tyre grip).
// "温和" here means no suspension/geometry/drift-package changes and no race-prep swap: only basic performance.
inline bool mildSlot(uint32_t slot) {
    return slot == kTune || slot == kBrakes || slot == kTrans || slot == kEngine;
}
inline std::vector<Change> tierSelect(const std::vector<Change>& base, int tier) {
    if (tier >= 1) return base;
    std::vector<Change> out;
    for (const Change& ch : base)
        if (mildSlot(ch.slot) || ch.slot == kGrip) out.push_back(ch);
    return dedupe(out);
}
inline bool tierHasExtras(int tier) { return tier == 2; }

// ---- recommendations by reliable model category (plan section 5) ----
// Classify a game category string exactly enough that "Sports Classics" is not treated as "Sports", and
// "SUVs & Pickups" / "Motorcycles & Bicycles" / "Off-Road" map to their own groups.  Unknown or missing
// categories fall back to a generic recommendation with the `generic` flag (never claims "best for model").
enum class CarClass { Super, Sports, SportsClassic, Muscle, SuvPickup, SedanCoupe, VanBus, Offroad, Compact, Bike, Unknown };
inline CarClass carClassOf(const std::string& category) {
    std::string c;
    for (char ch : category) c += (char)std::tolower((unsigned char)ch);
    auto has = [&](const char* s) { return c.find(s) != std::string::npos; };
    if (has("motorcycle") || has("bicycle")) return CarClass::Bike;
    if (c == "super") return CarClass::Super;
    if (c == "sports") return CarClass::Sports;
    if (c == "muscle") return CarClass::Muscle;
    if (c == "suvs & pickups" || has("suv") || has("pickup")) return CarClass::SuvPickup;
    if (c == "off-road" || has("off-road")) return CarClass::Offroad;
    if (has("coupe") || has("sedan")) return CarClass::SedanCoupe;
    if (has("van") || has("bus")) return CarClass::VanBus;
    if (has("sports classic") || has("classic")) return CarClass::SportsClassic;
    if (has("compact") || has("small") || has("mini")) return CarClass::Compact;
    return CarClass::Unknown;
}
// The 1..3 recommendations for a category: one primary and at most two alternatives, each with a one-line
// reason and a grip id (0 = keep factory).  `generic` is true when the category could not be recognized.
struct Recommend { std::string name, reason; int gripId; bool generic; };
inline std::vector<Recommend> recommendForCategory(const std::string& category) {
    std::vector<Recommend> out;
    switch (carClassOf(category)) {
    case CarClass::Super:
        out.push_back({"Track", "Supercar: dry braking and cornering first", 19, false});
        out.push_back({"Street alternative", "Sport tyre also easy on the street", 13, false});
        break;
    case CarClass::Sports:
        out.push_back({"Street", "Sports: daily acceleration and twisty roads", 13, false});
        out.push_back({"Dry track alternative", "Race tyre for dry track", 19, false});
        break;
    case CarClass::Muscle:
        out.push_back({"Straight-line", "Muscle: gearbox and power, launch vs top speed", 16, false});
        out.push_back({"Balanced alternative", "Sport tyre when corners matter", 13, false});
        break;
    case CarClass::SuvPickup:
        out.push_back({"Light off-road", "SUV/pickup: all-terrain, raise step by step", 4, false});
        break;
    case CarClass::Offroad:
        out.push_back({"Light off-road", "Off-road: all-terrain, raise step by step", 4, false});
        out.push_back({"Extreme off-road alternative", "Mud tyre for tougher ground", 1, false});
        break;
    case CarClass::SedanCoupe:
        out.push_back({"Daily balance", "Sedan/coupe: keep standard tyre and height", 10, false});
        out.push_back({"Wet alternative", "All-terrain for wet roads", 4, false});
        break;
    case CarClass::VanBus:
        out.push_back({"Daily balance", "Van/bus: keep standard tyre and height", 10, false});
        break;
    case CarClass::SportsClassic:
        out.push_back({"Classic / retro", "Sports classic: retro look, keep balanced grip", 10, false});
        out.push_back({"Street alternative", "Sport tyre for occasional spirited driving", 13, false});
        break;
    case CarClass::Compact:
        out.push_back({"Street", "Compact: sporty grip for the street", 13, false});
        out.push_back({"Daily balance alternative", "Standard tyre for daily comfort", 10, false});
        break;
    case CarClass::Bike:
        out.push_back({"Bike: keep stock grip", "Bike parts are filtered separately", 0, false});
        break;
    default:
        out.push_back({"Daily balance (generic)", "Category not recognized: general recommendation, not model-best", 10, true});
        out.push_back({"Wet alternative (generic)", "All-terrain for wet roads", 4, true});
        break;
    }
    return out;
}
inline bool recommendationIsGeneric(const std::vector<Recommend>& r) {
    for (const Recommend& x : r) if (x.generic) return true;
    return false;
}

// Style selection rules (review: no "index % count" picking; explicit style rules, target ranges and car fit).
// Height is the signed suspension offset in metres: mild low = (-0.06..-0.015], extreme low = <= -0.06,
// mild lift = (0..0.03], high/off-road = > 0.03.  Ranges are targets; the closest listed part inside the range
// wins, and when none is in range the closest overall is used with a note (never "index % count").
struct StyleRule { float heightLo = 0, heightHi = 0; bool wantsLow = false, wantsHigh = false; };
inline StyleRule styleRule(int kind) {
    StyleRule r;
    switch (kind) {
    case 1: r.wantsLow = true; r.heightLo = -0.06f; r.heightHi = -0.015f; break;      // mild low
    case 2: r.wantsLow = true; r.heightLo = -0.20f; r.heightHi = -0.0601f; break;     // extreme low
    case 3: r.wantsLow = true; r.heightLo = -0.05f; r.heightHi = -0.015f; break;      // wide body (mild drop)
    case 4: r.wantsLow = true; r.heightLo = -0.06f; r.heightHi = -0.015f; break;      // JDM
    case 5: r.wantsLow = true; r.heightLo = -0.20f; r.heightHi = -0.0601f; break;     // bosozoku (very low)
    case 6: r.wantsLow = true; r.heightLo = -0.05f; r.heightHi = -0.015f; break;      // German perf
    case 7: r.wantsLow = false; r.wantsHigh = false; break;                            // american retro: keep height
    case 8: r.wantsLow = true; r.heightLo = -0.05f; r.heightHi = -0.015f; break;      // muscle
    case 9: r.wantsLow = false; r.wantsHigh = false; break;                            // black knight: keep height
    case 10: r.wantsLow = false; r.wantsHigh = false; break;                           // luxury business: keep height
    case 11: r.wantsHigh = true; r.heightLo = 0.02f; r.heightHi = 0.08f; break;       // high stance
    case 12: r.wantsHigh = true; r.heightLo = 0.05f; r.heightHi = 0.25f; break;       // off-road expedition
    case 13: r.wantsHigh = true; r.heightLo = 0.015f; r.heightHi = 0.05f; break;      // rally
    case 14: r.wantsLow = true; r.heightLo = -0.06f; r.heightHi = -0.015f; break;     // track
    default: break;
    }
    return r;
}
// Pick the listed suspension part whose height is closest to the style's target range (0 = no pick).
// `heights` are (part id, signed height).  In-range wins over out-of-range; within the range the closest to mid.
inline uint32_t pickStyleHeight(const std::vector<std::pair<uint32_t, float>>& heights, const StyleRule& r,
                               bool* inRange = nullptr) {
    if (!r.wantsLow && !r.wantsHigh) return 0;
    const float mid = (r.heightLo + r.heightHi) * 0.5f;
    uint32_t best = 0; float bestD = 1e9f; bool bestIn = false;
    for (const auto& h : heights) {
        if (r.wantsLow && h.second >= 0) continue;
        if (r.wantsHigh && h.second <= 0) continue;
        const bool in = h.second >= r.heightLo && h.second <= r.heightHi;
        const float d = std::fabs(h.second - mid);
        if ((in && !bestIn) || (in == bestIn && d < bestD)) { best = h.first; bestD = d; bestIn = in; }
    }
    if (inRange) *inRange = bestIn;
    return best;
}

// Style previews: each of the 15 styles has a one-line preview and its own interference risk (plan 4).
struct StylePreview { const char* zh; const char* en; const char* zhRisk; const char* enRisk; };
inline StylePreview stylePreview(int kind) {
    switch (kind) {
    case 0: return {"保留原厂比例，只换成更精致的轮毂与饰面。", "Keep factory proportions; finer rims and trim.", "基本无干涉风险。", "Little interference risk."};
    case 1: return {"车身略降，配一套干净的轮毂。", "Slightly lowered, clean rims.", "过坡或减速带可能轻蹭底。", "May lightly scrape on slopes or speed bumps."};
    case 2: return {"车身大幅降低，轮拱更贴轮胎。", "Very low ride, tyres close to the arches.", "易蹭轮拱与托底；路况差时慎选。", "Rubs arches and scrapes easily; avoid rough roads."};
    case 3: return {"加宽轮距并配外移轮圈，姿态更饱满。", "Wider track and rims for a planted look.", "轮拱干涉与转向蹭胎风险高。", "High risk of arch rub and tyre scrub at full lock."};
    case 4: return {"低趴配日系风格轮毂与干净的饰件。", "Low stance with JDM-style rims and clean trim.", "降低后过坎易蹭底。", "Lowered stance may scrape on bumps."};
    case 5: return {"明显降低车身并加大车轮倾斜。", "Very low, flared rims and bold exterior parts.", "干涉风险高，仅适合平整路面展示。", "High interference risk; show use on smooth ground only."};
    case 6: return {"克制的降低与德系性能风格轮毂。", "Restrained drop with German performance rims.", "轻微降低，注意轮拱间隙。", "Mild drop; mind arch clearance."};
    case 7: return {"经典轮毂，整车模式搭配复古青绿与米色。", "Retro rims and classic chrome trim.", "基本无干涉风险。", "Little interference risk."};
    case 8: return {"肌肉车轮毂，适度加宽轮距。", "Big rims with muscle-car proportions.", "大轮毂可能蹭轮拱。", "Big rims may rub the arches."};
    case 9: return {"整车模式匹配黑色主副漆、轮毂与深色内饰。", "Black rims, dark paint and blacked trim.", "无法确认颜色时保留原色。", "Appearance only, no performance change; no interference."};
    case 10: return {"规整的豪华轮毂与商务饰面。", "Refined luxury rims and business trim.", "基本无干涉风险。", "Little interference risk."};
    case 11: return {"升高车身，换越野造型轮毂。", "Raised ride with large off-road rims.", "重心变高，稳定性下降；注意传动角度。", "Higher centre of gravity; stability drops."};
    case 12: return {"升高并配越野风格轮毂。", "Raised with all-terrain rims and protection.", "升高后高速稳定性下降。", "Stability at speed drops after raising."};
    case 13: return {"适度升高，整车模式尝试蓝白配色。", "Moderate lift with rally rims and lights.", "轻微升高，注意悬挂行程。", "Mild lift; mind suspension travel."};
    case 14: return {"低趴、赛道轮毂与车轮倾角。", "Low, track rims and competition trim.", "低车身在起伏路面易托底。", "Low stance scrapes on undulating roads."};
    default: return {"按当前风格预览。", "Preview of the current style.", "注意轮拱与离地间隙。", "Mind arch and ground clearance."};
    }
}

// Preset strategy per use and tier (plan section 3: every preset has its own selection rules, alternatives
// and "not suitable" conditions; mild = keep the car's character, normal limit = compatible game parts).
// The UI's PresetDef is the display text; this is the decision part, unit tested offline.
enum class Use { Daily, Street, Track, Straight, Wet, Offroad, Drift, Luxury,
                 Super, Mountain, Rally, ExtremeOffroad, Muscle, StockPlus };
struct PresetPlan {
    int grip = 0, altGrip = 0;   // grip ids (0 none)
    bool raise = false, lower = false, tune = false, driftKit = false;
    bool mildKeepsGrip = true;   // mild tier keeps the same grip as the normal limit for this use
    bool mildTune = false;       // mild tier applies a mild tune (daily/luxury only)
    bool mildPower = false;      // mild tier may change engine/brakes/transmission (normal limit only otherwise)
};
inline PresetPlan presetPlan(Use u, int tier) {
    // tier: 0 mild (原厂强化), 1 normal limit (正常极限), 2 extra (same parts as normal)
    PresetPlan p;
    switch (u) {
    case Use::Daily: p.grip = 10; p.altGrip = 13; break;
    case Use::Street: p.grip = 13; p.altGrip = 19; break;
    case Use::Track: p.grip = 19; p.altGrip = 13; break;
    case Use::Straight: p.grip = 16; p.altGrip = 13; break;
    case Use::Wet: p.grip = 4; p.altGrip = 7; break;
    case Use::Offroad: p.grip = 4; p.altGrip = 1; p.raise = true; break;
    case Use::Drift: p.grip = 22; p.altGrip = 19; p.lower = true; p.tune = true; p.driftKit = true; break;
    case Use::Luxury: p.grip = 10; p.altGrip = 4; break;
    // --- independent uses added on review: each has its own selection rules, not just a tier ---
    case Use::Super: p.grip = 19; p.altGrip = 13; p.tune = true; break;               // supercar: track tyre + tune
    case Use::Mountain: p.grip = 13; p.altGrip = 19; break;                          // mountain roads: sport tyre
    case Use::Rally: p.grip = 4; p.altGrip = 7; p.raise = true; p.tune = true; break; // rally: all-terrain + mild lift
    case Use::ExtremeOffroad: p.grip = 1; p.altGrip = 4; p.raise = true; break;      // extreme off-road: mud tyre + lift
    case Use::Muscle: p.grip = 16; p.altGrip = 13; break;                            // muscle: drag tyre
    case Use::StockPlus: p.grip = 0; p.altGrip = 0; p.tune = true; break;            // stock+: keep factory grip, mild tune
    }
    if (tier <= 0) {
        // 原厂强化: keep the car's character; no suspension/drift kit; tune only on daily/luxury; no raise/lower
        p.raise = false;
        p.lower = false;
        p.driftKit = false;
        p.mildTune = (u == Use::Daily || u == Use::Luxury || u == Use::StockPlus || u == Use::Super || u == Use::Rally);
        p.tune = p.mildTune;
        p.mildPower = false;
        // mild off-road keeps its grip but no lift; street/track mild keep their grip as the "character"
    } else {
        p.tune = p.tune || u == Use::Daily || u == Use::Luxury;
        p.mildPower = true;
    }
    return p;
}
// The alternative grip for a use: if the primary grip is not listed for this car, the alternative is used;
// when neither is listed the preset keeps the current tyre (never invents a part).
inline int chooseGrip(int a, int b, bool aListed, bool bListed) {
    if (aListed && a > 0) return a;
    if (bListed && b > 0) return b;
    return 0;
}
// A preset is suitable for its stated use only when at least one part can be selected; an empty result means
// the car has nothing to offer for this use (the UI keeps the current setup and says so, never a fake fit).
inline bool presetHasSomething(const PresetPlan& p, bool gripListed, bool tuneListed, bool kitListed) {
    return gripListed || (p.tune && tuneListed) || (p.driftKit && kitListed) || p.raise || p.lower;
}

// Per-part "benefit" scores for the normal-limit preset selection, from verified decoded fields (never from
// names or list order).  Higher is better; 0 means no scorable field (the caller keeps the current part and
// explains).  Engine/Transmission/RacePrep have NO verified power field in the decoded stats (the old
// "boost"/"split" columns were rebound/compression damping — a suspension setting), so they are not scored.
struct PartScore {
    float roadGrip = 0;   // lower road/wet/off losses + higher peak/slide/friction => larger
    float brake = 0;      // brake modifier field
    float aero = 0;       // drag modifier field (lower drag gains a little; never sold as downforce)
    bool any() const { return roadGrip != 0 || brake != 0 || aero != 0; }
};
// A part's score for a use: grip parts score on the dry road (street/track) or wet/off (rain/off-road);
// brake/tune/aero parts score on their own modifier field.  Missing fields score 0.
inline PartScore scorePart(int gripId, const float losses[3], float peak, float slide, float lat, float lon,
                           bool hasBrake, float brake, bool hasAero, float aero) {
    PartScore s;
    if (gripId > 0) {
        // lower loss and higher peak/slide/friction => higher score; simple monotone combination, not a percent
        const float lossGain = (losses[0] >= 0 ? (1.f - losses[0]) : 0.f) * 2.f;
        const float peakGain = peak >= 0 ? peak : 0.f;
        const float slideGain = slide >= 0 ? slide : 0.f;
        const float latGain = lat >= 0 ? lat : 0.f;
        const float lonGain = lon >= 0 ? lon : 0.f;
        s.roadGrip = lossGain + peakGain + slideGain + latGain + lonGain;
    }
    if (hasBrake) s.brake = brake;
    if (hasAero) s.aero = aero;
    return s;
}
// Pick the best of the candidate ids by score for a slot kind; returns 0 when none is scorable (caller falls
// back to list order).  `score` is supplied by the caller per candidate (from the comparison table).  Scores
// may be negative (a config field can be negative): the highest wins; `scorable` tells whether any candidate
// carried a score at all.
template <class ScoreFn>
inline bool bestByScore(const std::vector<uint32_t>& ids, ScoreFn score, uint32_t* out) {
    bool any = false;
    float best = 0.f;
    uint32_t bestId = 0;
    for (uint32_t id : ids) {
        const float s = score(id);
        if (s <= -1e8f) continue;   // the caller's "no scorable field" sentinel
        if (!any || s > best) { any = true; best = s; bestId = id; }
    }
    *out = any ? bestId : 0u;
    return any;
}

// Human-readable score summary for a picked part (used by the preview to show why it was chosen).
// `field` names the scored field, `value` its value, `unit` the meaning.  Empty when the part has no
// scorable field (the caller keeps the plain list-order description).
struct ScoreLine { bool scorable = false; float value = 0; std::string field; std::string unit; std::string why; };
inline ScoreLine describeScore(int slot, bool hasBrake, float brake, bool /*hasBoost*/, float /*boost*/,
                               bool hasSteer, float steer, bool hasDrag, float drag) {
    ScoreLine s;
    switch (slot) {
    case 0x3A25339Au:  // Brakes
        if (hasBrake) { s = {true, brake, "brake modifier", "config value", "higher is stronger braking"}; }
        break;
    case 0x4C41A65Eu:  // Steering Rack
        if (hasSteer) { s = {true, steer, "steering lock", "radian", "higher allows a wider lock, not more tyre grip"}; }
        break;
    case 0xF6A0EA1Cu:  // Aero
        if (hasDrag) { s = {true, drag, "drag modifier", "config value", "lower drag is a small benefit; never sold as downforce"}; }
        break;
    default: break;
    }
    return s;
}

// A saved plan read on another model: keep only changes whose part is listed for this car in that slot; the
// lock filter runs later (locks are checked at preview/apply).  Cross-model compatibility is re-checked, never
// assumed from the plan's stored model.
inline std::vector<Change> planCompatible(const std::vector<Change>& plan,
                                          const std::map<uint32_t, bool>& listedForCar) {
    std::vector<Change> out;
    for (const Change& ch : plan) {
        if (!ch.item) continue;
        const auto it = listedForCar.find(ch.slot);
        if (it == listedForCar.end() || !it->second) continue;
        out.push_back(ch);
    }
    return out;
}

// Plan 3: "未证实可隔离时禁用相应增强并说明" — which Performance extras are verified to stay on this one
// vehicle only.  Engine power and top speed are cleared by PerformanceOverrides when you leave the vehicle
// (vehicle != v -> clear()); brake power and the downforce grip aid are global switches that stay on for any
// car you drive, so they are NOT verified isolatable and are disabled in the smart extra tier.
struct ExtraIsolation { bool power = false, topSpeed = false, brake = false, grip = false; };
inline ExtraIsolation extraIsolatable() { return {true, true, false, false}; }
inline std::string extraIsolationNote(bool zh) {
    return zh ? "动力倍率与极速加成已验证只作用于本车（离车自动清除）；制动倍率与下压力抓地辅助为全局开关、无法确认隔离，已禁用。"
              : "Engine power and top-speed were verified to apply to this vehicle only (cleared when you leave); brake power and the downforce grip aid are global switches and not verified isolatable, so they are disabled.";
}

// One-line summary of the extra tier's current modifiers (plan 3: list the actual modifier functions and values).
// Values are driving aids, never tyre grip.  Caller passes indices as stored (power index, top-speed %, brake
// index, grip multiplier); 0/0/0/1 shows "stock".
inline std::string extraSummary(int power, int topSpeed, int brake, float grip) {
    auto fmt = [](float v) { char b[32]; std::snprintf(b, sizeof(b), "%g", v); return std::string(b); };
    auto pMul = [](int i) { if (i <= 0) return std::string("x1"); if (i == 1) return std::string("x1.5"); if (i == 2) return std::string("x2"); if (i == 3) return std::string("x3"); if (i == 4) return std::string("x5"); return std::string("x10"); };
    auto bMul = [](int i) { if (i <= 0) return std::string("x1"); if (i == 1) return std::string("x2"); if (i == 2) return std::string("x3"); if (i == 3) return std::string("x5"); if (i == 4) return std::string("x10"); return std::string("stock"); };
    if (power <= 0 && topSpeed <= 0 && brake <= 0 && grip <= 1.01f) return "stock";
    std::string s = "power " + pMul(power);
    if (topSpeed > 0) s += " + top speed " + std::to_string(topSpeed) + "%";
    if (brake > 0) s += " brake " + bMul(brake);
    if (grip > 1.01f) s += " grip aid " + fmt(grip) + "x";
    return s;
}

// Axle coverage of a grip change (plan: compare front/rear axles separately; an axle the change does not touch
// shows "unchanged").  A front/rear-only grip leaves the other axle as it was; an all-wheel grip changes both.
struct AxleEffect { bool front = false, rear = false; };
inline AxleEffect gripAxles(const std::string& axis) {
    if (axis == "front") return {true, false};
    if (axis == "rear") return {false, true};
    return {true, true};   // all (or empty) covers both
}
inline const char* axleText(bool touched, bool zh) {
    if (touched) return zh ? "本轴改动" : "changes this axle";
    return zh ? "不变" : "unchanged";
}
// True when the grip change does not affect the requested axle at all (the comparison on that axle is "unchanged").
inline bool axleUntouched(const std::string& axis, const std::string& requested) {
    const AxleEffect e = gripAxles(axis);
    if (requested == "front") return !e.front;
    if (requested == "rear") return !e.rear;
    return false;
}

// A recommendation is offered only when its grip part is listed for this car; when the primary grip is missing
// the alternative (if any) is used; when neither is listed the recommendation is skipped (keeps the current
// setup) rather than fitting an unlisted part.
struct RecommendChoice { bool usable = false; int gripId = 0; bool alternative = false; };
inline RecommendChoice recommendPick(int primary, int alternative, bool primaryListed, bool alternativeListed) {
    if (primary > 0 && primaryListed) return {true, primary, false};
    if (alternative > 0 && alternativeListed) return {true, alternative, true};
    return {false, 0, false};
}

// Stance protection: suspension/track/geometry changes need BOTH the performance protection off and the
// explicit "allow suspension & track" switch on.  With protection on, only verified no-performance-linkage
// parts (rims, paint, trim, livery, headlights) may be used; nothing is secretly unlocked.
inline bool stanceGeometryAllowed(bool perfProtect, bool allowSusp) { return !perfProtect && allowSusp; }

// Which style kinds lower / raise the car (1 mild low, 2 extreme low, 3 wide, 4 JDM, 5 bosozoku, 6 German,
// 8 muscle, 9 black knight, 14 track lower; 11 high stance, 12 off-road expedition, 13 rally raise).
inline bool styleLowers(int kind) {
    // black knight (9) keeps the height: its look is paint/rims, not stance (matches styleRule)
    switch (kind) {
    case 1: case 2: case 3: case 4: case 5: case 6: case 8: case 14: return true;
    default: return false;
    }
}
inline bool styleRaises(int kind) { return kind == 11 || kind == 12 || kind == 13; }

// Two preset results are the same when they fit exactly the same slot/item pairs (no fake renamed choices).
inline bool sameChanges(const std::vector<Change>& a, const std::vector<Change>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].slot != b[i].slot || a[i].item != b[i].item) return false;
    return true;
}

// Extra tier: values to set on this car (never claimed as tyre grip).  Three named columns the player can
// tune separately: power multiplier (kPower index), top-speed percent added, brake multiplier (kBrakeNames index),
// and the grip aid (1..5).  A value below 2/0/2/1 is stock for that column.
struct ExtraChoice {
    int power = 1;      // index: 1 = x1.5, 2 = x2, 3 = x3, 4 = x5 ... (0 = stock)
    int topSpeed = 0;   // percent added 0..100
    int brake = 0;      // index: 0 stock, 1 x2, 2 x3, 3 x5 ...
    float grip = 1.f;   // 1 = stock (aid, not tyre grip)
    bool any() const { return power > 0 || topSpeed > 0 || brake > 0 || grip > 1.01f; }
};
inline ExtraChoice defaultExtra() { return ExtraChoice{2, 0, 0, 1.5f}; }
inline Extras toExtras(const ExtraChoice& c) { return Extras{c.power, c.topSpeed, c.brake, c.grip}; }
// Only the columns the player changed from stock are applied; the others keep their prior values.
inline Extras mergeExtras(const Extras& before, const ExtraChoice& c) {
    return Extras{c.power > 0 ? c.power : before.power, c.topSpeed > 0 ? c.topSpeed : before.topSpeed,
                  c.brake > 0 ? c.brake : before.brake, c.grip > 1.01f ? c.grip : before.grip};
}

// True when the player changed vehicle/model since the preview was opened: the preview must be discarded.
inline bool previewStale(uint64_t previewVehicle, uint64_t currentVehicle, int64_t previewModel, int64_t currentModel) {
    return previewVehicle != currentVehicle || previewModel != currentModel;
}

// A baseline changed (parts applied/undone elsewhere): the preview built on the old readings is stale.
inline bool baselineChanged(const std::map<uint32_t, int64_t>& baseline, const std::map<uint32_t, int64_t>& current,
                            uint32_t slot) {
    const auto a = baseline.find(slot), b = current.find(slot);
    if (a == baseline.end() || b == current.end()) return true;
    return a->second != b->second;
}

// Undo safety (plan: "撤销前检查车辆身份及应用后值，遇手动改动提示冲突；只跟踪本次实际改动及联动，未知原值
// 跳过，空槽单独处理；核对成功再清快照").  A snapshot entry is tracked only for slots the smart change really
// touched (plus linked slots); when the current value is neither the original nor the applied-to value (the player
// changed it by hand), the slot is a conflict and undo must warn instead of overwriting it.
struct UndoCheck { std::vector<std::pair<uint32_t, int64_t>> restore; std::vector<uint32_t> conflicts; std::vector<uint32_t> unknown; };
inline UndoCheck undoPlanChecked(const std::map<uint32_t, int64_t>& original,      // slot -> value before smart change
                                 const std::map<uint32_t, int64_t>& appliedTo,     // slot -> value the smart change set
                                 const std::map<uint32_t, int64_t>& current) {    // slot -> value now
    UndoCheck out;
    for (const auto& kv : original) {
        const uint32_t slot = kv.first;
        const int64_t before = kv.second;
        if (before < 0) { out.unknown.push_back(slot); continue; }   // unknown original: never guess
        const auto cur = current.find(slot);
        if (cur == current.end() || cur->second < 0) { out.unknown.push_back(slot); continue; }
        if (cur->second == before) continue;                         // already back to original: nothing to do
        const auto app = appliedTo.find(slot);
        if (app != appliedTo.end() && cur->second == app->second) {
            out.restore.emplace_back(slot, before);                  // still exactly what smart set: safe to undo
            continue;
        }
        // different from both: a manual change (or another tool) happened after the smart change -> conflict
        out.conflicts.push_back(slot);
    }
    return out;
}

// Undo targets: slots whose current value differs from the snapshot; unknown (-1) is skipped (never guessed);
// an empty snapshot (0) is a real target (removes the part again).  Unreadable current (-1) is skipped.
inline std::vector<std::pair<uint32_t, int64_t>> undoRestore(const std::map<uint32_t, int64_t>& snap,
                                                              const std::map<uint32_t, int64_t>& current) {
    std::vector<std::pair<uint32_t, int64_t>> out;
    for (const auto& kv : snap) {
        if (kv.second < 0) continue;
        const auto it = current.find(kv.first);
        if (it == current.end() || it->second < 0) continue;
        if (it->second == kv.second) continue;
        out.emplace_back(kv.first, kv.second);
    }
    return out;
}

// Extra tier restore: on leaving the car, invalid vehicle, or switching back to a normal tier.
inline Extras extrasToRestore(const Extras& before, bool active, bool leavingCar) {
    return (active && leavingCar) ? before : Extras{};
}

// The changes that will actually be attempted: only ones whose target differs from the current fitted value
// and that the car lists; already-fitted and unlisted changes are skipped and must not be queued for verification
// or rolled back (otherwise the delayed read-back would report false failures).
inline std::vector<Change> applyIntent(const std::vector<Change>& list, const std::map<uint32_t, int64_t>& current,
                                       const std::vector<uint32_t>& listedSlots) {
    std::vector<Change> out;
    for (const Change& ch : list) {
        bool listed = false;
        for (uint32_t s : listedSlots) if (s == ch.slot) { listed = true; break; }
        if (!listed) continue;
        const auto it = current.find(ch.slot);
        // item 0 is a removal: it is a real change unless the slot is already empty/unknown
        if (!ch.item) {
            if (it == current.end() || it->second <= 0) continue;
            out.push_back(ch);
            continue;
        }
        if (it != current.end() && it->second == int64_t(ch.item)) continue;
        out.push_back(ch);
    }
    return out;
}

// Delayed read-back check (plan: wait for the read-back before reporting success): an expected slot is in place
// when its read value equals the target item (0 = target empty).  Returns the failed slots in order.
struct Expect { uint32_t slot = 0, item = 0; int64_t before = -1; };
inline std::vector<Expect> verifyFailed(const std::vector<Expect>& expect, const std::map<uint32_t, int64_t>& readback) {
    std::vector<Expect> out;
    for (const Expect& e : expect) {
        const auto it = readback.find(e.slot);
        const int64_t got = it == readback.end() ? -1 : it->second;
        if (got != int64_t(e.item)) out.push_back(e);
    }
    return out;
}
// Unrecovered after rollback: failed slots with no readable snapshot value (before < 0).  Everything else was
// attempted from its snapshot, including an empty slot (before == 0).
inline std::vector<uint32_t> verifyUnrecovered(const std::vector<Expect>& failed) {
    std::vector<uint32_t> out;
    for (const Expect& e : failed) if (e.before < 0) out.push_back(e.slot);
    return out;
}

// A failed single fit after partial installs: every requested slot is rolled back to its snapshot; slots
// without a readable snapshot value are not guessed and are listed as unrecovered (the failed slot included).
struct FailurePlan { std::vector<std::pair<uint32_t, int64_t>> revert; std::vector<uint32_t> unrecovered; };
inline FailurePlan failureRollback(const std::map<uint32_t, int64_t>& snap,
                                   const std::vector<std::pair<uint32_t, uint32_t>>& requested,
                                   uint32_t failedSlot) {
    FailurePlan p;
    std::vector<uint32_t> seen;
    auto handle = [&](uint32_t slot) {
        for (uint32_t s : seen) if (s == slot) return;
        seen.push_back(slot);
        const auto it = snap.find(slot);
        if (it == snap.end() || it->second < 0) p.unrecovered.push_back(slot);
        else p.revert.emplace_back(slot, it->second);
    };
    for (const auto& kv : requested) handle(kv.first);
    if (failedSlot) handle(failedSlot);
    return p;
}

}  // namespace vehsmart
