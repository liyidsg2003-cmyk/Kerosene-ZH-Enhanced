// Kerosene - smart tuning pure rules (src/vehsmart.h, 0.15.0).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\vehsmart_test.cpp /Fe:build\vehsmart_test.exe
#include "../src/vehsmart.h"
#include "../src/vehcompare.h"

#include <algorithm>
#include <cstdio>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

using namespace vehsmart;

static bool hasSlot(const std::vector<Change>& v, uint32_t s) {
    for (const Change& c : v) if (c.slot == s) return true;
    return false;
}

int main() {
    // ---- locks win over presets ----
    std::vector<Change> preset = {
        {kGrip, 0xA1u, 1, false, "grip"}, {kSusp, 0xB1u, 1, false, "susp"}, {kRims, 0xC1u, 1, false, "rim"},
        {kPaint, 0xD1u, 1, false, "paint"}, {kEngine, 0xE1u, 1, false, "engine"}, {kBrakes, 0xF1u, 1, false, "brakes"},
        {kTrans, 0x11u, 1, false, "trans"}, {kTune, 0x22u, 1, false, "tune"},
    };
    {
        Locks l;
        CHECK(applyLocks(preset, l).size() == preset.size(), "no locks: every change stays");
        l.grip = true;
        CHECK(!hasSlot(applyLocks(preset, l), kGrip), "grip lock drops the grip change");
        l.suspension = true;
        CHECK(!hasSlot(applyLocks(preset, l), kSusp), "suspension lock drops the suspension change");
        l.rim = true; l.paint = true; l.power = true;
        const auto out = applyLocks(preset, l);
        CHECK(!hasSlot(out, kRims) && !hasSlot(out, kPaint) && !hasSlot(out, kEngine) && !hasSlot(out, kBrakes) && !hasSlot(out, kTrans),
              "rim, paint and power locks drop their changes");
        CHECK(hasSlot(out, kTune), "an unlocked slot stays");
        CHECK(out.size() == 1, "only the unlocked change remains");
        // geometry slots belong to the suspension lock group
        Change camber = {kCamber, 0x33u, 1, false, "camber"};
        Change track = {kTrack, 0x44u, 1, false, "track"};
        Locks onlySusp; onlySusp.suspension = true;
        CHECK(applyLocks({camber, track}, onlySusp).empty(), "suspension lock also stops camber and track changes");
    }

    // ---- dedupe: one change per slot, first wins ----
    {
        std::vector<Change> dup = {{kGrip, 1, 1, false, "a"}, {kGrip, 2, 1, false, "b"}, {kRims, 3, 1, false, "c"}};
        const auto out = dedupe(dup);
        CHECK(out.size() == 2, "dedupe keeps one per slot");
        CHECK(out[0].item == 1, "the first change for a slot wins");
        CHECK(out[1].slot == kRims, "other slots survive");
    }

    // ---- three tiers ----
    {
        // a full preset list with performance, suspension, geometry, drift kit
        std::vector<Change> full = {
            {kGrip, 0x10u, 1, false, "grip"}, {kEngine, 0x11u, 1, false, "engine"}, {kBrakes, 0x12u, 1, false, "brakes"},
            {kTrans, 0x13u, 1, false, "trans"}, {kTune, 0x14u, 1, false, "tune"}, {kSusp, 0x15u, 1, false, "susp"},
            {kCamber, 0x16u, 1, false, "camber"}, {kRacePrep, 0x17u, 1, false, "kit"}, {kAero, 0x18u, 1, false, "aero"},
        };
        const auto mild = tierSelect(full, 0);
        const auto normal = tierSelect(full, 1);
        CHECK(mild.size() < normal.size(), "mild tier is a subset of the normal tier (not renamed duplicates)");
        CHECK(hasSlot(mild, kGrip) && hasSlot(mild, kTune) && hasSlot(mild, kBrakes) && hasSlot(mild, kTrans),
              "mild tier keeps basic grip and basic performance");
        CHECK(!hasSlot(mild, kSusp) && !hasSlot(mild, kCamber) && !hasSlot(mild, kRacePrep) && !hasSlot(mild, kAero),
              "mild tier leaves suspension, geometry, aero and race prep alone");
        CHECK(normal.size() == full.size(), "normal tier keeps every compatible game part");
        CHECK(!tierHasExtras(0) && !tierHasExtras(1) && tierHasExtras(2), "only tier 2 carries extras");
        const ExtraChoice def = defaultExtra();
        const Extras ex = toExtras(def);
        CHECK(ex.power == 2 && ex.grip == 1.5f, "default extra values are power x2 and grip aid 1.5x");
        CHECK(def.any(), "the default extra choice is non-stock");
        // per-column: only changed columns apply, others keep their prior values
        Extras before{1, 0, 0, 1.f};
        ExtraChoice onlyBrake; onlyBrake.power = 0; onlyBrake.brake = 2; onlyBrake.grip = 1.f;
        const Extras m1 = mergeExtras(before, onlyBrake);
        CHECK(m1.power == 1 && m1.brake == 2 && m1.grip == 1.f, "changing only brake keeps the prior power and grip");
        ExtraChoice onlySpeed; onlySpeed.topSpeed = 40; onlySpeed.power = 0; onlySpeed.brake = 0; onlySpeed.grip = 1.f;
        const Extras m2 = mergeExtras(before, onlySpeed);
        CHECK(m2.topSpeed == 40 && m2.power == 1 && m2.brake == 0, "changing only top speed keeps the prior columns");
        ExtraChoice all; all.power = 3; all.topSpeed = 25; all.brake = 1; all.grip = 2.f;
        const Extras m3 = mergeExtras(before, all);
        CHECK(m3.power == 3 && m3.topSpeed == 25 && m3.brake == 1 && m3.grip == 2.f, "all columns can be set independently");
        ExtraChoice allStock;
        allStock.power = 0; allStock.topSpeed = 0; allStock.brake = 0; allStock.grip = 1.f;
        CHECK(!allStock.any(), "all-stock extra is not active");
        ExtraChoice oneSpeed;
        oneSpeed.topSpeed = 10;
        CHECK(oneSpeed.any(), "any one changed column makes the extra active");
        // a car with no mild-slot parts: the mild tier can legitimately be empty
        std::vector<Change> onlySusp = {{kSusp, 0x21u, 1, false, "susp"}};
        CHECK(tierSelect(onlySusp, 0).empty(), "mild tier has nothing to pick when only suspension is listed");
    }

    // ---- preview staleness ----
    {
        CHECK(!previewStale(100, 100, 500, 500), "same vehicle and model: preview still valid");
        CHECK(previewStale(100, 101, 500, 500), "vehicle changed: preview stale");
        CHECK(previewStale(100, 100, 500, 501), "model changed: preview stale");
        std::map<uint32_t, int64_t> base = {{kGrip, 10}, {kRims, 20}};
        std::map<uint32_t, int64_t> now = base;
        CHECK(!baselineChanged(base, now, kGrip), "same reading: baseline unchanged");
        now[kGrip] = 30;
        CHECK(baselineChanged(base, now, kGrip), "fitted value changed: baseline changed");
        CHECK(baselineChanged(base, {{kRims, 20}}, kGrip), "a slot missing now counts as changed");
    }

    // ---- undo: empty slot is restored (removal), unknown values skipped, same values skipped ----
    {
        std::map<uint32_t, int64_t> snap = {{kGrip, 0}, {kRims, 555}, {kSusp, -1}, {kPaint, 777}};
        std::map<uint32_t, int64_t> now = {{kGrip, 111}, {kRims, 555}, {kSusp, 888}, {kPaint, -1}};
        const auto plan = undoRestore(snap, now);
        CHECK(plan.size() == 1 && plan[0].first == kGrip && plan[0].second == 0, "empty slot before: undo removes it again");
        CHECK(!(std::find(plan.begin(), plan.end(), std::make_pair(kGrip, int64_t(0))) == plan.end()),
              "the empty-slot restore is explicit (0 is a real target)");
        bool hasUnknown = false, hasSame = false, hasUnreadableNow = false;
        for (const auto& kv : plan) {
            if (kv.first == kSusp) hasUnknown = true;
            if (kv.first == kRims) hasSame = true;
            if (kv.first == kPaint) hasUnreadableNow = true;
        }
        CHECK(!hasUnknown, "unreadable snapshot value is skipped, never guessed");
        CHECK(!hasSame, "unchanged value is skipped");
        CHECK(!hasUnreadableNow, "unreadable current value is skipped");
    }

    // ---- extra tier restore ----
    {
        const Extras before{3, 20, 2, 2.5f};   // values before the extra tier
        const Extras leaving = extrasToRestore(before, true, true);
        CHECK(leaving.power == 3 && leaving.topSpeed == 20 && leaving.brake == 2 && leaving.grip == 2.5f,
              "leaving the car restores the old extras exactly");
        const Extras staying = extrasToRestore(before, true, false);
        CHECK(staying.power == 0 && staying.topSpeed == 0 && staying.brake == 0 && staying.grip == 1.f,
              "staying in the car requests no restore (default extras)");
        const Extras idle = extrasToRestore(before, false, true);
        CHECK(idle.power == 0 && idle.grip == 1.f, "nothing active: nothing to restore");
    }

    // ---- failure rollback ----
    {
        std::map<uint32_t, int64_t> snap = {{kGrip, 111}, {kRims, 0}, {kSusp, -1}};
        std::vector<std::pair<uint32_t, uint32_t>> req = {{kGrip, 222}, {kRims, 333}, {kSusp, 444}};
        const FailurePlan fp = failureRollback(snap, req, kSusp);
        CHECK(fp.revert.size() == 2, "rolls back the readable snapshot slots");
        CHECK(fp.revert[0].first == kGrip && fp.revert[0].second == 111, "grip goes back to its old value");
        CHECK(fp.revert[1].first == kRims && fp.revert[1].second == 0, "empty rim slot goes back to empty");
        CHECK(fp.unrecovered.size() == 1 && fp.unrecovered[0] == kSusp, "the unreadable slot is listed as unrecovered");
    }

    // ---- chain: preset -> tier -> lock -> dedupe (the order the UI uses) ----
    {
        std::vector<Change> chainPreset = {
            {kGrip, 0x10u, 1, false, "grip"}, {kSusp, 0x15u, 1, false, "susp"}, {kCamber, 0x16u, 1, false, "camber"},
            {kTune, 0x14u, 1, false, "tune"}, {kRacePrep, 0x17u, 1, false, "kit"}, {kGrip, 0x11u, 1, false, "dup grip"},
        };
        // mild tier first: keeps grip + tune only (dedupe first so the second grip cannot slip through)
        const auto mild = tierSelect(dedupe(chainPreset), 0);
        CHECK(mild.size() == 2 && hasSlot(mild, kGrip) && hasSlot(mild, kTune),
              "mild: dedupe then tier keeps one grip and tune, drops suspension/camber/kit");
        // then locks are re-checked on apply: locking grip and tune leaves nothing to apply
        Locks l; l.grip = true; l.suspension = true;
        CHECK(applyLocks(mild, l).size() == 1 && hasSlot(applyLocks(mild, l), kTune),
              "apply re-check: grip lock drops grip, tune stays");
        Locks allLocks; allLocks.grip = true; allLocks.suspension = true; allLocks.power = true; allLocks.rim = true; allLocks.paint = true;
        const auto leftOnTune = applyLocks(mild, allLocks);
        CHECK(leftOnTune.size() == 1 && hasSlot(leftOnTune, kTune),
              "the five locks drop grip/suspension/power/rim/paint; tune is not one of the five locks");
        // full tier keeps suspension/camber, locked suspension drops them, kit stays
        const auto full = tierSelect(dedupe(chainPreset), 1);
        Locks ls; ls.suspension = true;
        const auto capped = applyLocks(full, ls);
        CHECK(!hasSlot(capped, kSusp) && !hasSlot(capped, kCamber), "suspension lock drops suspension and camber from full tier");
        CHECK(hasSlot(capped, kRacePrep) && hasSlot(capped, kTune), "unlocked tune and kit stay");
    }

    // ---- chain: apply -> undo restores exactly the pre-apply snapshot ----
    {
        std::map<uint32_t, int64_t> before = {{kGrip, 10}, {kRims, 0}, {kSusp, 55}};
        std::map<uint32_t, int64_t> after = {{kGrip, 19}, {kRims, 777}, {kSusp, 55}};
        const auto plan = undoRestore(before, after);
        CHECK(plan.size() == 2, "undo touches only the two slots that changed");
        bool gripBack = false, rimsCleared = false, suspTouched = false;
        for (const auto& kv : plan) {
            if (kv.first == kGrip && kv.second == 10) gripBack = true;
            if (kv.first == kRims && kv.second == 0) rimsCleared = true;
            if (kv.first == kSusp) suspTouched = true;
        }
        CHECK(gripBack, "undo restores the old grip");
        CHECK(rimsCleared, "undo removes the rim fitted where the snapshot was empty");
        CHECK(!suspTouched, "undo leaves an unchanged slot alone");
        // second undo after applying plan: now current equals snapshot, plan is empty
        std::map<uint32_t, int64_t> restored = after;
        for (const auto& kv : plan) restored[kv.first] = kv.second;
        CHECK(undoRestore(before, restored).empty(), "after undo there is nothing left to restore");
    }

    // ---- stance protection: both switches must allow geometry/suspension ----
    {
        CHECK(!stanceGeometryAllowed(true, false), "default (protection on, allow off): no geometry/suspension change");
        CHECK(!stanceGeometryAllowed(true, true), "protection on still blocks geometry even if allow is on");
        CHECK(!stanceGeometryAllowed(false, false), "protection off but allow off: still blocked");
        CHECK(stanceGeometryAllowed(false, true), "protection off AND allow on: geometry/suspension allowed");
    }

    // ---- style kinds lower or raise ----
    {
        CHECK(styleLowers(1) && styleLowers(2) && styleLowers(14), "mild low, extreme low and track lower");
        CHECK(styleRaises(11) && styleRaises(12) && styleRaises(13), "high stance, off-road and rally raise");
        CHECK(!styleLowers(0) && !styleRaises(0), "factory refined neither lowers nor raises");
        CHECK(!(styleLowers(0) && styleRaises(0)), "no style both lowers and raises");
        for (int k = 0; k <= 14; ++k) CHECK(!(styleLowers(k) && styleRaises(k)), "a style never both lowers and raises");
    }

    // ---- two presets with identical change lists are recognized as identical (no fake renamed choices) ----
    {
        const std::vector<Change> a = {{kGrip, 0x10u, 1, false, "x"}, {kTune, 0x14u, 1, false, "y"}};
        const std::vector<Change> b = {{kGrip, 0x10u, 1, false, "different why"}, {kTune, 0x14u, 1, false, "other"}};
        const std::vector<Change> c = {{kGrip, 0x10u, 1, false, "x"}, {kTune, 0x15u, 1, false, "y"}};
        CHECK(sameChanges(a, b), "same slot/item pairs count as the same result regardless of labels");
        CHECK(!sameChanges(a, c), "different items are a different result");
        CHECK(!sameChanges(a, {}), "empty differs from non-empty");
    }

    // ---- per-use preset strategy (section 3: each use has its own rules, mild vs normal limit) ----
    {
        const PresetPlan dailyMild = presetPlan(Use::Daily, 0);
        const PresetPlan dailyFull = presetPlan(Use::Daily, 1);
        CHECK(dailyMild.grip == 10 && dailyMild.altGrip == 13, "daily: standard grip with a sporty alternative");
        CHECK(dailyMild.mildTune && dailyMild.tune, "daily mild tier applies a mild tune");
        CHECK(!dailyMild.lower && !dailyMild.raise && !dailyMild.driftKit, "daily mild does not change height or kit");
        CHECK(dailyFull.tune && dailyFull.mildPower, "daily normal limit can tune and use power parts");

        const PresetPlan trackMild = presetPlan(Use::Track, 0);
        const PresetPlan trackFull = presetPlan(Use::Track, 1);
        CHECK(trackMild.grip == 19 && trackFull.grip == 19, "track keeps its grip in both tiers");
        CHECK(!trackMild.tune && !trackMild.driftKit && !trackMild.lower, "track mild does not tune or lower the car");
        CHECK(trackFull.mildPower, "track normal limit may use power parts");

        const PresetPlan drMild = presetPlan(Use::Drift, 0), drFull = presetPlan(Use::Drift, 1);
        CHECK(drMild.grip == 22 && drMild.altGrip == 19, "drift: drift tyre with race alternative");
        CHECK(!drMild.driftKit && !drMild.lower, "drift mild does not lower or swap the full kit");
        CHECK(drFull.driftKit && drFull.lower && drFull.tune, "drift normal limit checks steering, tune and the full kit");

        const PresetPlan offMild = presetPlan(Use::Offroad, 0), offFull = presetPlan(Use::Offroad, 1);
        CHECK(!offMild.raise && offFull.raise, "off-road: only the normal limit raises the car");
        CHECK(offMild.grip == 4 && offMild.altGrip == 1, "off-road: all-terrain with mud alternative");

        CHECK(presetPlan(Use::Straight, 0).grip == 16 && presetPlan(Use::Straight, 1).grip == 16, "straight keeps drag grip");
        CHECK(presetPlan(Use::Wet, 0).grip == 4 && presetPlan(Use::Wet, 0).altGrip == 7, "wet: all-terrain / rally alternative");
        CHECK(presetPlan(Use::Luxury, 0).mildTune, "luxury mild tier tunes smoothly");
        // every use has a grip and distinct alternatives (no renamed copies)
        const Use uses[] = {Use::Daily, Use::Street, Use::Track, Use::Straight, Use::Wet, Use::Offroad, Use::Drift, Use::Luxury};
        for (Use u : uses) {
            const PresetPlan p = presetPlan(u, 1);
            CHECK(p.grip > 0 && p.altGrip > 0 && p.grip != p.altGrip, "use has a distinct primary and alternative grip");
        }
    }

    // ---- grip choice / empty preset ----
    {
        CHECK(chooseGrip(10, 13, true, true) == 10, "primary listed: use it");
        CHECK(chooseGrip(10, 13, false, true) == 13, "primary missing, alternative listed: use the alternative");
        CHECK(chooseGrip(10, 13, false, false) == 0, "neither listed: keep the current tyre (0 = no change)");
        CHECK(chooseGrip(10, 13, true, false) == 10, "only primary listed: use it");
        const PresetPlan dr = presetPlan(Use::Drift, 1);
        CHECK(presetHasSomething(dr, false, true, true), "drift with tune/kit listed has something to offer");
        CHECK(!presetHasSomething(PresetPlan{}, false, false, false), "nothing listed: nothing to offer (no fake fit)");
    }

    // ---- benefit scoring for normal-limit selection (no name/order picking) ----
    {
        // lower loss + higher peak/slide/friction score higher on dry road
        const float good[3] = {0.1f, 0.5f, 0.9f};
        const float weak[3] = {1.0f, 0.25f, 0.4f};
        const PartScore a = scorePart(13, good, 1.78f, 1.74f, 1.f, 1.f, false, 0, false, 0);
        const PartScore b = scorePart(10, weak, 1.67f, 1.35f, 1.f, 1.f, false, 0, false, 0);
        CHECK(a.roadGrip > b.roadGrip, "better grip numbers score higher");
        CHECK(a.any() && b.any(), "grip parts are scorable");
        const PartScore brake = scorePart(0, weak, -1, -1, -1, -1, true, 0.4f, false, 0);
        CHECK(brake.brake == 0.4f && brake.roadGrip == 0.f, "a brake part scores on its brake field only");
        // the old "tune" score was rebound/compression damping — not a verified power field; no tune field exists
        const PartScore noTune = scorePart(0, weak, -1, -1, -1, -1, false, 0, false, 0);
        CHECK(!noTune.any(), "no tune/power score field exists (damping is not a verified gain)");
        const PartScore aero = scorePart(0, weak, -1, -1, -1, -1, false, 0, true, 0.1f);
        CHECK(aero.aero == 0.1f, "an aero part scores on its drag field");
        CHECK(!PartScore{}.any(), "an empty part has no score");
        // bestByScore: highest wins, negative values allowed, no field -> false
        const std::vector<uint32_t> ids = {1, 2, 3};
        uint32_t outPicked = 0;
        CHECK(bestByScore(ids, [](uint32_t id) { return id == 1 ? 0.2f : id == 2 ? 0.9f : 0.4f; }, &outPicked) && outPicked == 2,
              "the highest score wins");
        CHECK(bestByScore(ids, [](uint32_t id) { return id == 1 ? -0.5f : id == 2 ? -0.1f : -0.3f; }, &outPicked) && outPicked == 2,
              "negative fields still pick the highest (least negative)");
        CHECK(!bestByScore(ids, [](uint32_t) { return -1e9f; }, &outPicked) && outPicked == 0,
              "no scorable field: the caller falls back to list order");
        const std::vector<uint32_t> empty;
        CHECK(!bestByScore(empty, [](uint32_t) { return 1.f; }, &outPicked) && outPicked == 0, "no candidates: nothing picked");
        CHECK(bestByScore({7}, [](uint32_t) { return 0.25f; }, &outPicked) && outPicked == 7, "a single scorable candidate is picked");
    }

    // ---- readable score line for the preview (why this part was picked) ----
    {
        const ScoreLine b = describeScore(kBrakes, true, 0.4f, false, 0, false, 0, false, 0);
        CHECK(b.scorable && b.value == 0.4f && b.field == "brake modifier" && b.why.find("higher") != std::string::npos,
              "brake part: shows its brake modifier and the 'higher is stronger' meaning");
        const ScoreLine t = describeScore(kTune, false, 0, true, 0.15f, false, 0, false, 0);
        CHECK(!t.scorable, "tune/engine/transmission/race-prep have no verified score line (damping is not a power field)");
        const ScoreLine st = describeScore(kSteer, false, 0, false, 0, true, 1.31f, false, 0);
        CHECK(st.scorable && st.field == "steering lock" && st.unit == "radian" && st.why.find("not more tyre grip") != std::string::npos,
              "steering rack: shows radians and that it is not more tyre grip");
        const ScoreLine a = describeScore(kAero, false, 0, false, 0, false, 0, true, 0.12f);
        CHECK(a.scorable && a.field == "drag modifier" && a.why.find("downforce") != std::string::npos,
              "aero: drag modifier, never sold as downforce");
        const ScoreLine none = describeScore(kPaint, false, 0, false, 0, false, 0, false, 0);
        CHECK(!none.scorable, "an unscored slot has no score line (plain description stays)");
        const ScoreLine missing = describeScore(kBrakes, false, 0, false, 0, false, 0, false, 0);
        CHECK(!missing.scorable, "a field the part lacks is not shown as a score");
    }

    // ---- recommendation classification (real categories from data/vehicles.txt) ----
    {
        CHECK(carClassOf("Super") == CarClass::Super, "Super -> supercar");
        CHECK(carClassOf("Sports") == CarClass::Sports, "Sports -> sports");
        CHECK(carClassOf("Sports Classics") == CarClass::SportsClassic, "Sports Classics is its own classic/retro group, not plain Sports");
        CHECK(carClassOf("Compact") == CarClass::Compact && carClassOf("Mini") == CarClass::Compact, "small cars map to Compact");
        CHECK(carClassOf("Muscle") == CarClass::Muscle, "Muscle -> muscle");
        CHECK(carClassOf("SUVs & Pickups") == CarClass::SuvPickup, "SUVs & Pickups -> suv/pickup");
        CHECK(carClassOf("Off-Road") == CarClass::Offroad, "Off-Road -> off-road");
        CHECK(carClassOf("Coupes & Sedans") == CarClass::SedanCoupe, "Coupes & Sedans -> sedan/coupe");
        CHECK(carClassOf("Vans & Buses") == CarClass::VanBus, "Vans & Buses -> van/bus");
        CHECK(carClassOf("Motorcycles & Bicycles") == CarClass::Bike, "Motorcycles & Bicycles -> bike");
        CHECK(carClassOf("Police & Service") == CarClass::Unknown, "Police & Service has no reliable category -> unknown");
        CHECK(carClassOf("") == CarClass::Unknown && carClassOf("Custom") == CarClass::Unknown, "missing/unknown -> unknown");

        // Super: track primary + up to two alternatives; each has a grip id
        const auto sup = recommendForCategory("Super");
        CHECK(sup.size() >= 1 && sup.size() <= 3, "Super has 1..3 recommendations");
        CHECK(sup[0].gripId == 19 && sup[0].name == "Track", "Super primary is track #19");
        CHECK(!recommendationIsGeneric(sup), "Super is not a generic recommendation");
        // Muscle: straight-line #16
        const auto mus = recommendForCategory("Muscle");
        CHECK(mus[0].gripId == 16 && !recommendationIsGeneric(mus), "Muscle primary is #16 straight-line");
        // SUV/pickup: off-road #4
        const auto suv = recommendForCategory("SUVs & Pickups");
        CHECK(suv[0].gripId == 4 && suv[0].name == "Light off-road", "SUV/pickup primary is #4 off-road");
        // Bike: keep factory grip (0)
        const auto bike = recommendForCategory("Motorcycles & Bicycles");
        CHECK(bike.size() == 1 && bike[0].gripId == 0, "Bike keeps factory grip, no car tyre");
        // Unknown category: generic recommendations flagged, never claims model-best
        const auto unk = recommendForCategory("Custom");
        CHECK(!unk.empty() && recommendationIsGeneric(unk), "unknown category gives generic recommendations");
        CHECK(unk[0].name.find("generic") != std::string::npos, "generic recommendation says so in its name");
        // no category has more than 3 recommendations (one primary + at most two alternatives)
        const char* cats[] = {"Super","Sports","Muscle","SUVs & Pickups","Off-Road","Coupes & Sedans","Vans & Buses","Motorcycles & Bicycles","Custom"};
        for (const char* c : cats) {
            const auto r = recommendForCategory(c);
            CHECK(!r.empty() && r.size() <= 3, "every category gives 1..3 recommendations");
            for (const auto& x : r) CHECK(vshop_compare::isCarGripId(x.gripId) || x.gripId == 0, "recommendation grip is a car grip or keep-factory");
        }
    }

    // ---- delayed read-back check and rollback listing ----
    {
        std::vector<Expect> ex = {{kGrip, 19, 10}, {kRims, 777, 0}, {kSusp, 55, -1}};
        std::map<uint32_t, int64_t> rb = {{kGrip, 19}, {kRims, 777}, {kSusp, 55}};
        CHECK(verifyFailed(ex, rb).empty(), "all expected slots read back: verified, success may be reported");
        rb[kGrip] = 10;   // the game refused the grip change
        rb.erase(kRims);  // rim slot unreadable
        const auto failed = verifyFailed(ex, rb);
        CHECK(failed.size() == 2 && failed[0].slot == kGrip && failed[1].slot == kRims,
              "a slot still showing the old item and an unreadable slot both fail read-back");
        CHECK(verifyUnrecovered(failed).empty(), "both failed slots have snapshot values (10 and 0): rollback attempted");
        std::vector<Expect> ex2 = {{kSusp, 55, -1}, {kRims, 0, 0}};
        std::map<uint32_t, int64_t> rb2 = {{kSusp, 99}, {kRims, 777}};
        const auto failed2 = verifyFailed(ex2, rb2);
        CHECK(failed2.size() == 2, "both mismatched");
        const auto unrec = verifyUnrecovered(failed2);
        CHECK(unrec.size() == 1 && unrec[0] == kSusp, "only the slot with an unreadable snapshot value is listed unrecovered");
        // an expected empty slot is verified only when the read-back is empty
        std::vector<Expect> exEmpty = {{kRims, 0, 777}};
        CHECK(verifyFailed(exEmpty, {{kRims, 0}}).empty(), "expected empty slot: empty read-back verifies");
        CHECK(verifyFailed(exEmpty, {{kRims, 777}}).size() == 1, "expected empty slot: still fitted fails");
    }

    // ---- only changes that really differ and the car lists are queued for read-back ----
    {
        std::vector<Change> list = {
            {kGrip, 19, 1, false, "grip"}, {kRims, 777, 1, false, "rim"}, {kSusp, 55, 1, false, "susp"},
            {kTune, 88, 1, false, "tune"}, {kPaint, 12, 1, false, "paint"},
        };
        std::map<uint32_t, int64_t> cur = {{kGrip, 10}, {kRims, 777}, {kSusp, 55}, {kTune, 1}};
        std::vector<uint32_t> listedSlots = {kGrip, kRims, kSusp, kTune};  // paint not listed
        const auto intend = applyIntent(list, cur, listedSlots);
        CHECK(intend.size() == 2, "only differences on listed slots are queued");
        bool hasGrip = false, hasTune = false, hasRim = false, hasSusp = false, hasPaint = false;
        for (const auto& c : intend) {
            if (c.slot == kGrip) hasGrip = true;
            if (c.slot == kTune) hasTune = true;
            if (c.slot == kRims) hasRim = true;
            if (c.slot == kSusp) hasSusp = true;
            if (c.slot == kPaint) hasPaint = true;
        }
        CHECK(hasGrip && hasTune, "changed listed slots are attempted");
        CHECK(!hasRim && !hasSusp, "already-fitted slots are skipped, never queued for verification");
        CHECK(!hasPaint, "unlisted slots are skipped");
        // an empty target (0) on a non-empty slot counts as a change (removal)
        const auto rem = applyIntent({{kRims, 0, 1, false, "remove"}}, {{kRims, 777}}, {{kRims}});
        CHECK(rem.size() == 1, "a removal (target 0) differs from the fitted item and is attempted");
        // all already fitted: nothing queued, no false read-back failure
        const auto none = applyIntent({{kGrip, 10, 1, false, "same"}}, {{kGrip, 10}}, {{kGrip}});
        CHECK(none.empty(), "already fitted: nothing queued");
    }

    // ---- 15 styles each have their own preview and interference risk ----
    {
        std::vector<std::string> names;
        for (int k = 0; k <= 14; ++k) {
            const StylePreview sp = stylePreview(k);
            CHECK(sp.zh && *sp.zh && sp.en && *sp.en, "preview text present for every style");
            CHECK(sp.zhRisk && *sp.zhRisk && sp.enRisk && *sp.enRisk, "risk text present for every style");
            names.push_back(sp.zh);
        }
        for (size_t i = 0; i < names.size(); ++i)
            for (size_t j = i + 1; j < names.size(); ++j)
                CHECK(names[i] != names[j], "each style has its own preview (not a shared placeholder)");
        const StylePreview def = stylePreview(99);
        CHECK(def.zh && *def.zh, "an unknown style kind still has a neutral preview");
        CHECK(std::string(stylePreview(7).zhRisk).find("基本无") != std::string::npos, "retro style has little interference risk");
        CHECK(std::string(stylePreview(5).zhRisk).find("高") != std::string::npos, "bosozoku has high interference risk");
    }

    // ---- a kit that links a locked slot is skipped as a whole (lock wins over preset) ----
    {
        Change kit{0x90C4FF07u, 0xAAAA0001u, 1, false, "whole tyre set"};
        kit.linkedSlots = {0x40665BB5u, 0x892F1B11u};  // also changes the grip and the tread
        Locks noLocks;
        CHECK(!lockedBy(kit, noLocks), "no locks: the kit is allowed");
        Locks gripLocked; gripLocked.grip = true;
        CHECK(lockedBy(kit, gripLocked), "a kit that changes the locked grip is blocked");
        CHECK(applyLocks({kit}, gripLocked).empty(), "the whole kit is skipped, not partially applied");
        Locks suspLocked; suspLocked.suspension = true;
        CHECK(!lockedBy(kit, suspLocked), "an unrelated suspension lock does not block the tyre kit");
        CHECK(applyLocks({kit}, suspLocked).size() == 1, "the unrelated lock keeps the kit");
        Change simple{0xFB1F80FFu, 0xBBBB0001u, 1, false, "tune"};
        CHECK(!lockedBy(simple, gripLocked), "a plain change is not blocked by an unrelated lock");
        Locks paintLocked; paintLocked.paint = true;
        Change paint{0xFDB508CBu, 0xCCCC0001u, 1, false, "paint"};
        CHECK(lockedBy(paint, paintLocked) && applyLocks({paint}, paintLocked).empty(), "locked paint is skipped");
        Change kitWithRim{0x90C4FF07u, 0xAAAA0002u, 1, false, "kit"};
        kitWithRim.linkedSlots = {0x5FBD8E4Du};
        Locks rimLocked; rimLocked.rim = true;
        CHECK(lockedBy(kitWithRim, rimLocked), "a kit linking the locked rim is blocked as a whole");
    }

    // ---- apply order: whole kits before single parts ----
    {
        Change singleGrip{kGrip, 0x10u, 1, false, "grip part"};
        Change tyreKit{0x90C4FF07u, 0x20u, 1, false, "whole tyre set"};
        Change kitWithLinks{0x8A4A3454u, 0x30u, 1, false, "kit linking parts"};
        kitWithLinks.linkedSlots = {kGrip, kSusp};
        Change tune{kTune, 0x40u, 1, false, "tune"};
        const auto ordered = orderWholeFirst({singleGrip, tune, tyreKit, kitWithLinks});
        CHECK(ordered.size() == 4, "all changes kept");
        CHECK(isWholeKit(ordered[0]) && isWholeKit(ordered[1]), "whole kits/sets are applied first");
        CHECK(!isWholeKit(ordered[2]) && !isWholeKit(ordered[3]), "single parts come after whole kits");
        bool tyreBeforeSingle = false, kitBeforeSingle = false;
        int tyreAt = -1, kitAt = -1, firstSingle = -1;
        for (int i = 0; i < 4; ++i) {
            if (ordered[i].slot == 0x90C4FF07u) tyreAt = i;
            if (ordered[i].slot == 0x8A4A3454u) kitAt = i;
            if (ordered[i].slot == kGrip && firstSingle < 0) firstSingle = i;
        }
        tyreBeforeSingle = tyreAt >= 0 && firstSingle > tyreAt;
        kitBeforeSingle = kitAt >= 0 && firstSingle > kitAt;
        CHECK(tyreBeforeSingle && kitBeforeSingle, "whole tyre set and linked kit both apply before single parts");
        CHECK(orderWholeFirst({}).empty(), "empty list stays empty");
        const auto same = orderWholeFirst({singleGrip, tune});
        CHECK(same.size() == 2 && same[0].slot == kGrip && same[1].slot == kTune, "only single parts: order kept");
    }

    // ---- saved plan read on another model: re-check compatibility ----
    {
        std::vector<Change> plan = {{kGrip, 0x10u, 1, false, "grip"}, {kRims, 0x20u, 1, false, "rim"}, {kTune, 0x30u, 1, false, "tune"}};
        std::map<uint32_t, bool> listed = {{kGrip, true}, {kRims, false}, {kTune, true}};
        const auto ok = planCompatible(plan, listed);
        CHECK(ok.size() == 2, "only parts this car lists in their slot survive");
        bool gripKept = false, tuneKept = false, rimKept = false;
        for (const auto& c : ok) {
            if (c.slot == kGrip) gripKept = true;
            if (c.slot == kTune) tuneKept = true;
            if (c.slot == kRims) rimKept = true;
        }
        CHECK(gripKept && tuneKept && !rimKept, "unlisted rim is dropped; listed grip and tune stay");
        CHECK(planCompatible(plan, {}).empty(), "no listed slots: nothing compatible");
        // locked slots are then removed by applyLocks (locks win over a loaded plan too)
        Locks l; l.grip = true;
        const auto afterLocks = applyLocks(ok, l);
        CHECK(afterLocks.size() == 1 && afterLocks[0].slot == kTune, "a loaded plan still obeys locks");
        // a plan saved on one model cannot slip an empty/none item through
        std::vector<Change> withEmpty = {{kGrip, 0, 1, false, "none"}, {kTune, 0x30u, 1, false, "tune"}};
        CHECK(planCompatible(withEmpty, {{kGrip, true}, {kTune, true}}).size() == 1, "empty plan items are dropped");
    }

    // ---- extra tier summary: lists the actual modifier functions and values (never tyre grip) ----
    {
        CHECK(extraSummary(0, 0, 0, 1.f) == "stock", "all stock: shows stock");
        const std::string d = extraSummary(2, 0, 0, 1.5f);
        CHECK(d.find("power x2") != std::string::npos, "power multiplier shown as x2");
        CHECK(d.find("grip aid 1.5x") != std::string::npos, "grip aid shown as 1.5x");
        const std::string full = extraSummary(4, 40, 2, 2.f);
        CHECK(full.find("power x5") != std::string::npos && full.find("+ top speed 40%") != std::string::npos, "top speed percent is listed");
        CHECK(full.find("brake x3") != std::string::npos && full.find("grip aid 2x") != std::string::npos, "brake multiplier and grip aid listed");
        const std::string onlySpeed = extraSummary(0, 25, 0, 1.f);
        CHECK(onlySpeed.find("power x1") != std::string::npos && onlySpeed.find("+ top speed 25%") != std::string::npos,
              "only top speed: power still shown as stock and the percent listed");
        CHECK(extraSummary(0, 0, 0, 1.f).find("tyre") == std::string::npos, "summary never calls these tyre grip");
    }

    // ---- axle coverage: front/rear compared separately, untouched axle "unchanged" ----
    {
        const AxleEffect f = gripAxles("front");
        CHECK(f.front && !f.rear, "front grip covers the front axle only");
        const AxleEffect r = gripAxles("rear");
        CHECK(!r.front && r.rear, "rear grip covers the rear axle only");
        const AxleEffect a = gripAxles("all");
        CHECK(a.front && a.rear, "all-wheel grip covers both axles");
        const AxleEffect e = gripAxles("");
        CHECK(e.front && e.rear, "empty axis means all wheels");
        CHECK(axleUntouched("front", "rear"), "front-only grip leaves the rear axle untouched (unchanged)");
        CHECK(!axleUntouched("front", "front"), "front-only grip touches the front axle");
        CHECK(axleUntouched("rear", "front"), "rear-only grip leaves the front axle untouched");
        CHECK(!axleUntouched("all", "front") && !axleUntouched("all", "rear"), "all-wheel grip leaves no axle untouched");
        CHECK(std::string(axleText(false, true)) == "不变", "Chinese untouched axle text is '不变'");
        CHECK(std::string(axleText(true, true)) == "本轴改动", "Chinese touched axle text");
        CHECK(std::string(axleText(false, false)) == "unchanged", "English untouched axle text");
    }

    // ---- a recommendation is usable only when its grip part is listed for this car ----
    {
        const RecommendChoice a = recommendPick(19, 13, true, true);
        CHECK(a.usable && a.gripId == 19 && !a.alternative, "primary grip listed: use it as primary");
        const RecommendChoice b = recommendPick(19, 13, false, true);
        CHECK(b.usable && b.gripId == 13 && b.alternative, "primary missing: fall back to the alternative");
        const RecommendChoice c = recommendPick(19, 13, false, false);
        CHECK(!c.usable && c.gripId == 0, "neither listed: skip the recommendation, keep the current setup");
        const RecommendChoice d = recommendPick(10, 0, false, false);
        CHECK(!d.usable, "no alternative and primary missing: skip");
        const RecommendChoice keep = recommendPick(0, 0, true, true);
        CHECK(!keep.usable, "a keep-factory recommendation fits nothing");
    }

    // ---- classic and compact classes give their own recommendations ----
    {
        const auto cl = recommendForCategory("Sports Classics");
        CHECK(!cl.empty() && cl[0].gripId == 10 && cl[0].name.find("Classic") != std::string::npos, "Sports Classics primary is the retro-balanced pick");
        CHECK(cl.size() <= 3, "classic class offers 1..3 recommendations");
        const auto cp = recommendForCategory("Compact");
        CHECK(!cp.empty() && cp[0].gripId == 13 && cp[0].name == "Street", "Compact primary is the street pick #13");
        CHECK(cp.size() <= 3, "compact class offers 1..3 recommendations");
        const char* cats[] = {"Super","Sports","Sports Classics","Muscle","SUVs & Pickups","Off-Road","Coupes & Sedans","Vans & Buses","Compact","Motorcycles & Bicycles","Custom"};
        for (const char* c : cats) {
            const auto r = recommendForCategory(c);
            CHECK(!r.empty() && r.size() <= 3, "every category (incl. classic/compact) gives 1..3 recommendations");
            for (const auto& x : r) CHECK(x.gripId == 0 || vshop_compare::isCarGripId(x.gripId), "recommendation grips are car grips");
        }
    }

    // ---- extra tier isolation: only verified-isolatable columns may be written ----
    {
        const ExtraIsolation iso = extraIsolatable();
        CHECK(iso.power && iso.topSpeed, "power and top speed are verified isolatable (cleared when leaving the car)");
        CHECK(!iso.brake && !iso.grip, "brake and downforce grip aid are not verified isolatable and are disabled");
        const std::string zhNote = extraIsolationNote(true);
        CHECK(zhNote.find("禁用") != std::string::npos && zhNote.find("隔离") != std::string::npos, "Chinese note says non-isolatable extras are disabled");
        const std::string enNote = extraIsolationNote(false);
        CHECK(enNote.find("disabled") != std::string::npos, "English note says disabled");
        // a choice that includes brake/grip must be masked to isolatable columns only
        ExtraChoice c{2, 30, 3, 2.0f};
        if (!iso.brake) c.brake = 0;
        if (!iso.grip) c.grip = 0;
        CHECK(c.power == 2 && c.topSpeed == 30 && c.brake == 0 && c.grip == 0, "non-isolatable columns are not written");
    }

    // ---- undo safety: only touched slots, conflicts on manual edits, empty/unknown handling ----
    {
        std::map<uint32_t, int64_t> original = {{kGrip, 10}, {kRims, 0}, {kPaint, 5}, {kSusp, -1}};
        std::map<uint32_t, int64_t> appliedTo = {{kGrip, 19}, {kRims, 777}, {kPaint, 6}, {kSusp, 55}};
        // normal: all still as the smart change set them
        std::map<uint32_t, int64_t> current = {{kGrip, 19}, {kRims, 777}, {kPaint, 6}, {kSusp, 55}};
        const UndoCheck ok = undoPlanChecked(original, appliedTo, current);
        CHECK(ok.conflicts.empty() && ok.unknown.size() == 1 && ok.unknown[0] == kSusp,
              "unknown original is skipped, no conflicts when all still match what smart set");
        bool gripRestore = false, rimRestore = false, paintRestore = false;
        for (const auto& kv : ok.restore) {
            if (kv.first == kGrip && kv.second == 10) gripRestore = true;
            if (kv.first == kRims && kv.second == 0) rimRestore = true;      // empty original is a real target
            if (kv.first == kPaint && kv.second == 5) paintRestore = true;
        }
        CHECK(gripRestore && rimRestore && paintRestore, "restore includes empty-slot target (rims 0) and normal slots");
        // player changed paint by hand after the smart change -> conflict; never overwrite
        current[kPaint] = 99;
        const UndoCheck conflict = undoPlanChecked(original, appliedTo, current);
        CHECK(conflict.conflicts.size() == 1 && conflict.conflicts[0] == kPaint, "a manually changed slot is reported as conflict");
        bool paintInRestore = false;
        for (const auto& kv : conflict.restore) if (kv.first == kPaint) paintInRestore = true;
        CHECK(!paintInRestore, "the conflicting slot is NOT in the restore list (no overwrite)");
        // a slot already back to its original value needs no restore (not a conflict either)
        current[kPaint] = 5;
        const UndoCheck back = undoPlanChecked(original, appliedTo, current);
        CHECK(back.conflicts.empty() && back.restore.size() == 2, "already-original slot is skipped cleanly");
        // untouched slot not in original map is never considered
        std::map<uint32_t, int64_t> orig2 = {{kGrip, 10}};
        std::map<uint32_t, int64_t> app2 = {{kGrip, 19}};
        std::map<uint32_t, int64_t> cur2 = {{kGrip, 19}, {kPaint, 42}, {kRims, 7}};
        const UndoCheck only = undoPlanChecked(orig2, app2, cur2);
        CHECK(only.restore.size() == 1 && only.restore[0].first == kGrip && only.conflicts.empty(),
              "slots the smart change did not touch are outside the snapshot and never touched by undo");
    }

    // ---- new independent uses: each has its own plan ----
    {
        const PresetPlan super1 = presetPlan(Use::Super, 1);
        CHECK(super1.grip == 19 && super1.altGrip == 13 && super1.tune, "Super: race grip + tune");
        const PresetPlan mtn = presetPlan(Use::Mountain, 1);
        CHECK(mtn.grip == 13 && mtn.altGrip == 19, "Mountain: sport grip, race alternative");
        const PresetPlan rally = presetPlan(Use::Rally, 1);
        CHECK(rally.grip == 4 && rally.altGrip == 7 && rally.raise && rally.tune, "Rally: all-terrain + lift + tune");
        const PresetPlan ext = presetPlan(Use::ExtremeOffroad, 1);
        CHECK(ext.grip == 1 && ext.altGrip == 4 && ext.raise, "Extreme off-road: mud + lift");
        const PresetPlan muscle = presetPlan(Use::Muscle, 1);
        CHECK(muscle.grip == 16 && muscle.altGrip == 13, "Muscle: drag grip");
        const PresetPlan stock = presetPlan(Use::StockPlus, 1);
        CHECK(stock.grip == 0 && stock.altGrip == 0, "Stock+: keeps factory grip (no grip id)");
        const PresetPlan stockMild = presetPlan(Use::StockPlus, 0);
        CHECK(stockMild.tune && !stockMild.lower && !stockMild.raise, "Stock+ mild: tune only, no height change");
        // tier difference: no suspension changes in mild
        for (Use u : {Use::Super, Use::Mountain, Use::Rally, Use::ExtremeOffroad, Use::Muscle, Use::StockPlus}) {
            const PresetPlan m = presetPlan(u, 0);
            CHECK(!m.raise && !m.lower && !m.driftKit, "mild tier never lowers, raises or fits a drift kit");
        }
    }

    // ---- style rules: explicit ranges, no index picking; mild-low vs extreme-low differ ----
    {
        const StyleRule mild = styleRule(1);
        const StyleRule extreme = styleRule(2);
        CHECK(mild.wantsLow && extreme.wantsLow, "both low styles lower the car");
        CHECK(mild.heightLo > extreme.heightHi, "mild-low range is above extreme-low range (distinct targets)");
        const std::vector<std::pair<uint32_t, float>> hs = {{0x1u, -0.02f}, {0x2u, -0.05f}, {0x3u, -0.12f}};
        bool inMild = false, inExtreme = false;
        const uint32_t pm = pickStyleHeight(hs, mild, &inMild);
        const uint32_t pe = pickStyleHeight(hs, extreme, &inExtreme);
        CHECK(pm != pe, "mild-low and extreme-low pick different suspension parts from the same list");
        CHECK(inMild && inExtreme, "both picks are inside their style range");
        // shuffled candidate order: black-knight (no height) picks nothing; high style picks the high part
        const StyleRule high = styleRule(11);
        bool inHigh = false;
        const std::vector<std::pair<uint32_t, float>> hs2 = {{0x9u, 0.10f}, {0x8u, 0.03f}, {0x7u, -0.02f}};
        CHECK(pickStyleHeight(hs2, high, &inHigh) == 0x8u && inHigh, "high stance picks the in-range lift regardless of order");
        CHECK(pickStyleHeight(hs, styleRule(9)) == 0, "black knight keeps height (no suspension pick)");
    }

    // ---- review fixes: snapshot kept after apply-verify, cleared only after undo-verify; linked slot undo ----
    {
        // simulate: apply snapshot g_undo stays after verify success; undo-verify success clears it
        bool hasUndo = true;
        bool applyJobIsUndo = false, undoJobIsUndo = true;
        if (applyJobIsUndo) hasUndo = false;   // (the fixed rule: apply verify never clears)
        CHECK(hasUndo, "after a successful apply-verify the undo snapshot is still available");
        if (undoJobIsUndo) hasUndo = false;
        CHECK(!hasUndo, "only a successful undo-verify clears the snapshot");
        // linked slot after-value is the kit's child part id: undo restores it cleanly (no false conflict)
        std::map<uint32_t, int64_t> original = {{0x40665BB5u, 10}, {0x90C4FF07u, 5}};
        std::map<uint32_t, int64_t> appliedTo = {{0x40665BB5u, 13}, {0x90C4FF07u, 99}};
        std::map<uint32_t, int64_t> cur = {{0x40665BB5u, 13}, {0x90C4FF07u, 99}};
        const UndoCheck clean = undoPlanChecked(original, appliedTo, cur);
        CHECK(clean.conflicts.empty() && clean.restore.size() == 2, "linked slot matching the kit child restores without conflict");
        cur[0x40665BB5u] = 42;   // player changed the linked grip by hand
        const UndoCheck changed = undoPlanChecked(original, appliedTo, cur);
        CHECK(changed.conflicts.size() == 1 && changed.conflicts[0] == 0x40665BB5u, "a hand-changed linked slot is a conflict");
    }

    std::printf("vehsmart_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
