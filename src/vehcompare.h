// Kerosene - Mod Shop live comparison data and verdicts (smart tuning, 0.15.0).
//
// Pure data + rules, no game calls, so it can be unit tested offline (tests/vehcompare_test.cpp).
// The table is generated from the game's decoded tyre/stat data by work/export_compare.py into
// data\parts_compare.tsv: one row per part, keyed by part hash, with the grip sub-part's axis and
// the tyre's road/wet/off-road numbers, geometry, suspension height, steering rack lock and linked
// children.  Nothing here parses the Chinese descriptions back into numbers.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace vshop_compare {

struct GripData {
    int id = 0;
    std::string axis;   // all | front | rear
    std::string key;
    float roadLoss = -1, wetLoss = -1, offLoss = -1;
    float roadPeak = -1, roadSlide = -1, roadLat = -1, roadLong = -1;
    float offPeak = -1, offSlide = -1, offLat = -1, offLong = -1;
    bool valid() const { return roadLoss >= 0 || wetLoss >= 0 || offLoss >= 0; }
};

struct PartData {
    uint32_t part = 0, slot = 0;
    std::string gripAxis;   // all | front | rear | empty
    int gripId = 0;
    std::string gripKey;
    float roadLoss = -1, wetLoss = -1, offLoss = -1;
    float roadPeak = -1, roadSlide = -1, roadLat = -1, roadLong = -1;
    float offPeak = -1, offSlide = -1, offLat = -1, offLong = -1;
    bool hasGeo = false;
    float geo[12] = {};
    int geoN = 0;
    bool hasHeight = false;
    float height = 0;
    bool hasSteer = false;
    float steer = 0;
    bool hasDrag = false;
    float drag = 0;
    bool hasBrake = false;
    float brake = 0;
    // rebound/compression damping (stats F92AD261 / EFB55BA5) — NOT power/boost.  boost is kept only for the
    // old TSV column slot and is always "no verified power field" (hasBoost=false).
    bool hasBoost = false;
    float boost = 0;
    bool hasRebound = false;
    float rebound = 0;
    bool hasCompression = false;
    float compression = 0;
    std::vector<std::pair<uint32_t, uint32_t>> children;  // (slot, child part)
    bool hasGrip() const { return gripId > 0 || roadLoss >= 0 || wetLoss >= 0 || offLoss >= 0; }
};

// ---- parsing --------------------------------------------------------------------------------------------------------
inline float numOr(const std::string& s, float fallback) {
    if (s.empty() || s == "-") return fallback;
    char* end = nullptr;
    const float v = std::strtof(s.c_str(), &end);
    return end == s.c_str() ? fallback : v;
}
inline uint32_t hexOr(const std::string& s) {
    if (s.empty() || s == "-") return 0;
    return uint32_t(std::strtoul(s.c_str(), nullptr, 16));
}
inline std::vector<std::string> splitTabs(const std::string& line) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= line.size()) {
        const size_t p = line.find('\t', at);
        if (p == std::string::npos) { out.push_back(line.substr(at)); break; }
        out.push_back(line.substr(at, p - at));
        at = p + 1;
    }
    return out;
}

// Parses one TSV line (header skipped by the loader).  Returns false on short/malformed rows.
inline bool parseRow(const std::string& line, PartData* out) {
    const std::vector<std::string> c = splitTabs(line);
    if (c.size() < 24 || c[0].size() != 8) return false;
    PartData d;
    d.part = hexOr(c[0]);
    if (!d.part) return false;
    d.slot = hexOr(c[1]);
    d.gripAxis = (c[2] == "-" ? std::string() : c[2]);
    d.gripId = int(numOr(c[3], 0));
    d.gripKey = (c[4] == "-" ? std::string() : c[4]);
    d.roadLoss = numOr(c[5], -1); d.wetLoss = numOr(c[6], -1); d.offLoss = numOr(c[7], -1);
    d.roadPeak = numOr(c[8], -1); d.roadSlide = numOr(c[9], -1);
    d.roadLat = numOr(c[10], -1); d.roadLong = numOr(c[11], -1);
    d.offPeak = numOr(c[12], -1); d.offSlide = numOr(c[13], -1);
    d.offLat = numOr(c[14], -1); d.offLong = numOr(c[15], -1);
    if (c[16] != "-") {
        size_t at = 0;
        while (at < c[16].size() && d.geoN < 12) {
            const size_t p = c[16].find(',', at);
            const std::string f = c[16].substr(at, p == std::string::npos ? std::string::npos : p - at);
            d.geo[d.geoN++] = numOr(f, 0);
            if (p == std::string::npos) break;
            at = p + 1;
        }
        d.hasGeo = d.geoN > 0;
    }
    if (c[17] != "-") { d.hasHeight = true; d.height = numOr(c[17], 0); }
    if (c[18] != "-") { d.hasSteer = true; d.steer = numOr(c[18], 0); }
    if (c[19] != "-") { d.hasDrag = true; d.drag = numOr(c[19], 0); }
    if (c[20] != "-") { d.hasBrake = true; d.brake = numOr(c[20], 0); }
    // column 21 (old "boost") is rebound damping F92AD261; column 22 (old "split") is compression EFB55BA5.
    // No verified engine/transmission/race-prep power field exists in the decoded stats, so boost stays unknown.
    if (c[21] != "-") { d.hasRebound = true; d.rebound = numOr(c[21], 0); }
    if (c[22] != "-") { d.hasCompression = true; d.compression = numOr(c[22], 0); }
    if (c[23] != "-") {
        size_t at = 0;
        while (at < c[23].size()) {            const size_t p = c[23].find(';', at);
            const std::string pair = c[23].substr(at, p == std::string::npos ? std::string::npos : p - at);
            const size_t colon = pair.find(':');
            if (colon != std::string::npos) {
                const uint32_t s = hexOr(pair.substr(0, colon));
                const uint32_t x = hexOr(pair.substr(colon + 1));
                if (s && x) d.children.emplace_back(s, x);
            }
            if (p == std::string::npos) break;
            at = p + 1;
        }
    }
    *out = std::move(d);
    return true;
}

class Table {
public:
    void clear() { rows_.clear(); gripByKey_.clear(); }
    void loadLines(const std::vector<std::string>& lines) {
        clear();
        bool first = true;
        for (const std::string& l : lines) {
            if (first) { first = false; if (l.compare(0, 8, "part_id") == 0) continue; }
            PartData d;
            if (!parseRow(l, &d)) continue;
            rows_[d.part] = std::move(d);
        }
    }
    const PartData* find(uint32_t id) const {
        const auto it = rows_.find(id);
        return it == rows_.end() ? nullptr : &it->second;
    }
    size_t size() const { return rows_.size(); }
    const std::unordered_map<uint32_t, PartData>& rows() const { return rows_; }

private:
    std::unordered_map<uint32_t, PartData> rows_;
    std::unordered_map<std::string, GripData> gripByKey_;
};

// ---- verdicts -------------------------------------------------------------------------------------------------------
enum class Verdict { Same, Better, Worse, Mixed, Unknown };

// Compare two grip parts on one environment's numbers.  Lower losses are better; higher peak, slide and friction
// multipliers are better.  nullopt-like: pass -1 for missing.  Returns Same only when every compared field is known
// and equal, Unknown when any compared field is missing.
inline Verdict gripVerdict(const PartData& cur, const PartData& target, int env) {
    // env: 0 road (dry), 1 wet, 2 off-road
    struct Field { float a, b; bool lowerBetter; };
    std::vector<Field> fs;
    if (env == 0) {
        fs.push_back({cur.roadLoss, target.roadLoss, true});
        fs.push_back({cur.roadPeak, target.roadPeak, false});
        fs.push_back({cur.roadSlide, target.roadSlide, false});
        fs.push_back({cur.roadLat, target.roadLat, false});
        fs.push_back({cur.roadLong, target.roadLong, false});
    } else if (env == 1) {
        fs.push_back({cur.wetLoss, target.wetLoss, true});
        fs.push_back({cur.roadPeak, target.roadPeak, false});
        fs.push_back({cur.roadSlide, target.roadSlide, false});
        fs.push_back({cur.roadLat, target.roadLat, false});
        fs.push_back({cur.roadLong, target.roadLong, false});
    } else {
        fs.push_back({cur.offLoss, target.offLoss, true});
        fs.push_back({cur.offPeak, target.offPeak, false});
        fs.push_back({cur.offSlide, target.offSlide, false});
        fs.push_back({cur.offLat, target.offLat, false});
        fs.push_back({cur.offLong, target.offLong, false});
    }
    int better = 0, worse = 0;
    bool allKnown = true;
    for (const Field& f : fs) {
        if (f.a < 0 || f.b < 0) { allKnown = false; continue; }
        if (f.a == f.b) continue;
        const bool bBetter = f.lowerBetter ? f.b < f.a : f.b > f.a;
        if (bBetter) ++better; else ++worse;
    }
    if (!better && !worse) return allKnown ? Verdict::Same : Verdict::Unknown;
    if (better && worse) return Verdict::Mixed;
    return better ? Verdict::Better : Verdict::Worse;
}

inline const char* verdictWord(Verdict v, bool zh) {
    switch (v) {
    case Verdict::Same: return zh ? "平" : "same";
    case Verdict::Better: return zh ? "优" : "better";
    case Verdict::Worse: return zh ? "弱" : "worse";
    case Verdict::Mixed: return zh ? "有取舍" : "trade-off";
    default: return zh ? "未知" : "unknown";
    }
}

// "Verified no performance linkage" for the stance/style performance protection: a part is purely cosmetic when
// its decoded data carries no grip, height, steering, geometry, drag, brake or tune fields, and none of its linked
// sub-parts carries a performance field (a linked child without performance data — e.g. a trim colour child —
// stays cosmetic; missing child data is not treated as a performance link).
inline bool isCosmeticOnly(const PartData& d) {
    if (d.hasGrip() || d.hasHeight || d.hasSteer || d.hasDrag || d.hasBrake) return false;
    if (d.hasRebound || d.hasCompression) return false;   // damping is a suspension setting, not cosmetic
    if (d.hasGeo) return false;
    return true;
}
// Conservative recursion (plan: "递归检查联动，缺数据或有循环时禁止按已确认纯外观放行"): a part is cosmetic-only
// only when it has no performance field and EVERY linked child is present and also cosmetic-only.  Missing
// child data or a cycle (part linking itself/ancestor) means NOT confirmed — never allow it as cosmetic.
inline bool isCosmeticOnly(const PartData& d, const Table& table) {
    if (!isCosmeticOnly(d)) return false;
    // depth/cycle guard: walk children with a visited set of parts (part id) on the current path
    std::vector<uint32_t> stack;
    struct Walk {
        static bool go(uint32_t partId, const Table& tbl, std::vector<uint32_t>& path) {
            for (uint32_t p : path) if (p == partId) return false;   // cycle: not confirmed
            path.push_back(partId);
            const PartData* cur = tbl.find(partId);
            if (!cur) { path.pop_back(); return false; }                // missing data: not confirmed
            if (!isCosmeticOnly(*cur)) { path.pop_back(); return false; }
            for (const auto& kv : cur->children) {
                if (!go(kv.second, tbl, path)) { path.pop_back(); return false; }
            }
            path.pop_back();
            return true;
        }
    };
    for (const auto& kv : d.children) {
        if (!Walk::go(kv.second, table, stack)) return false;
    }
    return true;
}

// A whole tyre set (or a tyre kit) expands to its single linked grip sub-part before comparison.  Returns the
// part's own data when it is a grip part, else its linked grip child, else nullptr (cosmetic only).
inline const PartData* resolveGripChild(const PartData& d, const Table& table) {
    if (d.hasGrip()) return &d;
    for (const auto& kv : d.children) {
        if (const PartData* c = table.find(kv.second); c && c->hasGrip()) return c;
    }
    return nullptr;
}
// A grip applies to the requested axle when its axis is "all" (or empty) or matches exactly.  A front-only
// grip does not cover the rear axle (and the reverse), so a comparison on that axle is unknown.
inline bool gripMatchesAxle(const PartData& g, const std::string& axis) {
    if (g.gripAxis.empty() || g.gripAxis == "all") return true;
    return g.gripAxis == axis;
}

// Grip ids the normal car presets may use (plan: #23-29 are motorcycle/bicycle-only, #32 is a special
// mixed Bison rear config; exclude them from ordinary car presets).  #1-22 are car tyres (#19==#22).
inline bool isCarGripId(int id) { return id >= 1 && id <= 22; }
// #19 (race) and #22 (drift) are the same tyre; the plan's same-tyre groups used by tests.
inline bool sameTyreGroup(int a, int b) {
    auto norm = [](int id) { if (id == 30) return 4; if (id == 31) return 13; if (id == 22) return 19; return id; };
    return norm(a) == norm(b);
}

// Geometry: known dimensions whose change can be reported (no grip claims).
enum class GeoKind { None, Width, Camber, Track, Offset, RimSize, Suspension, Other };
inline const char* geoName(GeoKind k, bool zh) {
    switch (k) {
    case GeoKind::Width: return zh ? "轮宽" : "wheel width";
    case GeoKind::Camber: return zh ? "倾角" : "camber";
    case GeoKind::Track: return zh ? "轮距" : "track width";
    case GeoKind::Offset: return zh ? "轮圈偏距" : "rim offset";
    case GeoKind::RimSize: return zh ? "轮圈尺寸" : "rim size";
    case GeoKind::Suspension: return zh ? "悬挂参数" : "suspension";
    default: return zh ? "几何参数" : "geometry";
    }
}

// The rules for "only geometry changes" parts: a changed number, never a grip increase.
struct GeoDelta { float from = 0, to = 0; bool changed = false; };
inline GeoDelta geoIndexDelta(const PartData& cur, const PartData& target, int idx) {
    GeoDelta d;
    if (!cur.hasGeo || !target.hasGeo || idx < 0 || idx >= cur.geoN || idx >= target.geoN) return d;
    d.from = cur.geo[idx];
    d.to = target.geo[idx];
    d.changed = d.from != d.to;
    return d;
}

}  // namespace vshop_compare
