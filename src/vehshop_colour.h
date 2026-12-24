// Kerosene - shared colour resolution for the mod shop (paint suites, presets, current value).
// Pure data + rules, no game calls: offline testable against data/parts_compare.tsv.
#pragma once
#include "vehcompare.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace vshop_colour {

using vshop_compare::PartData;
using vshop_compare::Table;

// ---- slot hashes ----
constexpr uint32_t kPaintPrimary = 0xFDB508CBu, kPaintSecondary = 0x96853611u,
                   kPaintSecondaryAlt = 0x32A87BF6u, kPaintThird = 0x5A3D8325u,
                   kPaintFourth = 0x6B7CD98Du, kPaintFifth = 0xFCC27E2Bu,
                   kPaintFourthActual = 0xE2A9482Fu, kPaintFifthActual = 0xCA4430C4u;
constexpr uint32_t kPresetPrimary = 0x6111A819u, kPresetSecondary = 0x0EE0D415u,
                   kPresetThird = 0xAF7C31ECu, kPresetFourth = 0x6B7CD98Du,
                   kPresetFifth = 0xFCC27E2Bu, kPresetSecondaryAlt = 0x32A87BF6u;

inline uint32_t primarySlotOfPreset(uint32_t presetSlot) {
    switch (presetSlot) {
    case kPresetPrimary: return kPaintPrimary;
    case kPresetSecondary: return kPaintSecondary;
    case kPresetThird: return kPaintThird;
    case kPresetFourth: return kPaintFourthActual;
    case kPresetFifth: return kPaintFifthActual;
    case kPresetSecondaryAlt: return kPaintSecondary;
    default: return 0;
    }
}
inline bool isPresetSlot(uint32_t slot) {
    return slot == kPresetPrimary || slot == kPresetSecondary || slot == kPresetThird ||
           slot == kPresetFourth || slot == kPresetFifth;
}

struct Rgb {
    int r = -1, g = -1, b = -1;
    bool valid() const { return r >= 0 && g >= 0 && b >= 0 && r <= 255 && g <= 255 && b <= 255; }
    // Menu swatch format: 0xRRGGBBAA. Transparent 0 = no chip; pure black is 0x000000FF.
    uint32_t swatch() const {
        if (!valid()) return 0u;
        return (uint32_t(r) << 24) | (uint32_t(g) << 16) | (uint32_t(b) << 8) | 0xFFu;
    }
    std::string hex() const {
        if (!valid()) return std::string();
        char b0[16];
        std::snprintf(b0, sizeof(b0), "#%02X%02X%02X", r, g, b);
        return b0;
    }
    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const Rgb& o) const { return !(*this == o); }
};

inline int colourDelta(const Rgb& a, const Rgb& b) {
    if (!a.valid() || !b.valid()) return 1000000;
    const int dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
    return int(std::lround(std::sqrt(double(dr * dr + dg * dg + db * db))));
}

// Approximate Chinese colour name: grey/black/white are kept separate; otherwise by hue, lightness and
// saturation. Never guessed from a part number.
inline std::string colourNameZh(const Rgb& c) {
    if (!c.valid()) return "暂未读到颜色";
    const double R = c.r / 255.0, G = c.g / 255.0, B = c.b / 255.0;
    const double mx = std::max(R, std::max(G, B)), mn = std::min(R, std::min(G, B));
    const double l = (mx + mn) / 2.0, d = mx - mn;
    const double s = d < 1e-6 ? 0.0 : d / (1.0 - std::fabs(2.0 * l - 1.0));
    if (c.r == 0 && c.g == 0 && c.b == 0) return "纯黑";
    if (c.r == 255 && c.g == 255 && c.b == 255) return "纯白";
    if (s < 0.12 || d < 0.012) {
        if (l < 0.10) return "近黑";
        if (l > 0.92) return "白";
        if (l < 0.24) return "深灰";
        if (l > 0.70) return "浅灰";
        if (l > 0.55) return "银灰";
        return "灰";
    }
    double h = 0.0;
    if (mx == R) h = std::fmod((G - B) / d, 6.0);
    else if (mx == G) h = (B - R) / d + 2.0;
    else h = (R - G) / d + 4.0;
    h *= 60.0;
    if (h < 0) h += 360.0;
    const char* base = "红";
    if (h < 12) base = "红";
    else if (h < 38) base = "橙";
    else if (h < 52) base = "棕";
    else if (h < 68) base = "金";
    else if (h < 90) base = "黄";
    else if (h < 150) base = "绿";
    else if (h < 178) base = "青";
    else if (h < 198) base = "浅蓝";
    else if (h < 248) base = "蓝";
    else if (h < 268) base = "靛";
    else if (h < 292) base = "紫";
    else if (h < 322) base = "紫红";
    else if (h < 348) base = "粉";
    else base = "红";
    std::string n = base;
    if (l < 0.28) n = "深" + n;
    else if (l > 0.78) n = "浅" + n;
    else if (l > 0.62) n = "亮" + n;
    if (s < 0.28 && l >= 0.28 && l <= 0.78) n = "灰调" + n;
    if (std::string(base) == "棕" && l < 0.30) n = "深棕";
    return n;
}

inline std::string colourDisplayZh(const std::string& official, const Rgb& c) {
    if (!official.empty()) return official;
    return colourNameZh(c);
}

enum class Family { All, Mono, RedOrange, YellowGreen, BluePurple, BrownBeige, Other };
inline Family familyOf(const Rgb& c) {
    if (!c.valid()) return Family::Other;
    const double R = c.r / 255.0, G = c.g / 255.0, B = c.b / 255.0;
    const double mx = std::max(R, std::max(G, B)), mn = std::min(R, std::min(G, B));
    const double l = (mx + mn) / 2.0, d = mx - mn;
    const double s = d < 1e-6 ? 0.0 : d / (1.0 - std::fabs(2.0 * l - 1.0));
    if (s < 0.12 || d < 0.012) return Family::Mono;
    double h = 0.0;
    if (mx == R) h = std::fmod((G - B) / d, 6.0);
    else if (mx == G) h = (B - R) / d + 2.0;
    else h = (R - G) / d + 4.0;
    h *= 60.0;
    if (h < 0) h += 360.0;
    // Brown/beige: warm hue, low-to-mid saturation or dark warm tones. Red/orange stay separate.
    const bool warm = h < 70 || h >= 330;
    if (warm && (l < 0.48 || s < 0.55)) return Family::BrownBeige;
    if (h < 45 || h >= 340) return Family::RedOrange;
    if (h < 170) return Family::YellowGreen;
    if (h < 320) return Family::BluePurple;
    return Family::RedOrange;
}
inline const char* familyNameZh(Family f) {
    switch (f) {
    case Family::All: return "全部";
    case Family::Mono: return "黑白灰";
    case Family::RedOrange: return "红橙";
    case Family::YellowGreen: return "黄绿";
    case Family::BluePurple: return "蓝紫";
    case Family::BrownBeige: return "棕米";
    default: return "其他";
    }
}

struct ChildLink { uint32_t slot = 0, item = 0; };
struct PresetRow {
    uint32_t part = 0, presetSlot = 0;
    std::vector<ChildLink> direct;
    std::vector<ChildLink> expanded;
    std::vector<uint32_t> missing;
    std::vector<ChildLink> duplicate;
    bool cycle = false;
};

class ColourIndex {
public:
    void build(const Table& table) {
        rows_.clear();
        byPart_.clear();
        byAny_.clear();
        for (const auto& kv : table.rows()) {
            const PartData& d = kv.second;
            if (!isPresetSlot(d.slot) || d.children.empty()) continue;
            PresetRow r;
            r.part = d.part;
            r.presetSlot = d.slot;
            for (const auto& ch : d.children) {
                r.direct.push_back({ch.first, ch.second});
                r.expanded.push_back({ch.first, ch.second});
            }
            std::set<uint32_t> path{d.part};
            std::set<uint64_t> seen;
            for (const auto& ch : d.children) seen.insert((uint64_t(ch.first) << 32) | ch.second);
            for (const auto& ch : d.children) expandOne(table, ch.second, path, 2, r, seen);
            rows_.push_back(std::move(r));
        }
        for (size_t i = 0; i < rows_.size(); ++i) {
            const PresetRow& r = rows_[i];
            byPart_[r.part] = i;
            for (const ChildLink& ch : r.expanded) byAny_[ch.slot][ch.item].push_back(i);
        }
    }
    const std::vector<PresetRow>& rows() const { return rows_; }
    const PresetRow* row(uint32_t part) const {
        const auto it = byPart_.find(part);
        return it == byPart_.end() ? nullptr : &rows_[it->second];
    }
    std::vector<uint32_t> presetPartsInSlot(uint32_t presetSlot) const {
        std::vector<uint32_t> out;
        for (const PresetRow& r : rows_) if (r.presetSlot == presetSlot) out.push_back(r.part);
        return out;
    }
    std::vector<uint32_t> presetsWithChild(uint32_t presetSlot, uint32_t actualSlot, uint32_t item) const {
        std::vector<uint32_t> out;
        const auto it = byAny_.find(actualSlot);
        if (it == byAny_.end()) return out;
        const auto jt = it->second.find(item);
        if (jt == it->second.end()) return out;
        for (size_t idx : jt->second)
            if (rows_[idx].presetSlot == presetSlot) out.push_back(rows_[idx].part);
        return out;
    }

    struct Resolution {
        enum Status {
            Unknown = -1, NotAvailable, NoColour, Unread, FullSet, PrimaryMatchOnly,
            SameColourDifferentKit, CustomColour, Ambiguous, Verifying
        };
        Status status = Unknown;
        uint32_t presetSlot = 0, presetItem = 0, primaryItem = 0, secondaryItem = 0;
        Rgb primary, secondary;
        bool primaryKnown = false, secondaryKnown = false;
        std::vector<ChildLink> expected, matched, mismatched, unread;
        std::vector<uint32_t> candidates;
        std::string detail;
        bool full() const { return status == FullSet; }
        bool hasColour() const { return primaryKnown || secondaryKnown; }
    };

    Resolution resolve(uint32_t presetSlot, uint32_t presetItemRead,
                       const std::map<uint32_t, int64_t>& actual,
                       bool readable, bool verifying,
                       const std::function<bool(uint32_t, Rgb*)>& rgbOf = {}) const {
        Resolution out;
        out.presetSlot = presetSlot;
        out.presetItem = presetItemRead;
        const uint32_t primSlot = primarySlotOfPreset(presetSlot);
        if (readable && actual.count(primSlot)) {
            const int64_t p = actual.at(primSlot);
            if (p > 0) {
                out.primaryItem = uint32_t(p);
                if (rgbOf) {
                    Rgb c;
                    if (rgbOf(uint32_t(p), &c)) { out.primary = c; out.primaryKnown = true; }
                }
            }
        }
        if (readable && actual.count(kPaintSecondary)) {
            const int64_t s = actual.at(kPaintSecondary);
            if (s > 0) {
                out.secondaryItem = uint32_t(s);
                if (rgbOf) {
                    Rgb c;
                    if (rgbOf(uint32_t(s), &c)) { out.secondary = c; out.secondaryKnown = true; }
                }
            }
        }
        if (verifying) { out.status = Resolution::Verifying; return out; }
        if (!readable) { out.status = Resolution::Unread; return out; }
        if (presetItemRead == 0 && presetPartsInSlot(presetSlot).empty()) {
            out.status = Resolution::NotAvailable; return out;
        }
        std::vector<uint32_t> cands;
        if (presetItemRead > 0) {
            const PresetRow* r = row(presetItemRead);
            if (r && r->presetSlot == presetSlot) cands.push_back(r->part);
        }
        if (cands.empty()) {
            const auto it = actual.find(primSlot);
            if (it == actual.end()) { out.status = Resolution::Unread; return out; }
            const int64_t primVal = it->second;
            if (primVal < 0) { out.status = Resolution::Unread; return out; }
            if (primVal == 0) { out.status = Resolution::NoColour; return out; }
            cands = presetsWithChild(presetSlot, primSlot, uint32_t(primVal));
            if (cands.empty()) {
                if (rgbOf && out.primaryKnown) {
                    for (const PresetRow& r : rows_) {
                        if (r.presetSlot != presetSlot) continue;
                        for (const auto& ch : r.expanded) if (ch.slot == primSlot) {
                            Rgb c;
                            if (rgbOf(ch.item, &c) && c == out.primary) {
                                out.status = Resolution::SameColourDifferentKit; out.presetItem = r.part; return out;
                            }
                        }
                    }
                    out.status = Resolution::CustomColour; return out;
                }
                out.status = Resolution::CustomColour; return out;
            }
        }
        out.candidates = cands;
        if (cands.size() > 1) {
            for (uint32_t p : cands) {
                const PresetRow* r = row(p);
                if (!r) continue;
                bool all = true, anyChild = false;
                for (const auto& ch : r->expanded) {
                    anyChild = true;
                    const auto it = actual.find(ch.slot);
                    if (it == actual.end() || it->second < 0) { all = false; continue; }
                    if (it->second != int64_t(ch.item)) all = false;
                }
                if (all && anyChild) { out.presetItem = p; cands = {p}; break; }
            }
            if (cands.size() > 1) out.status = Resolution::Ambiguous;
        }
        const uint32_t chosen = cands.front();
        const PresetRow* r = row(chosen);
        if (!r) { out.status = Resolution::Unknown; return out; }
        out.presetItem = chosen;
        out.expected = r->expanded;
        bool primMatched = false, allMatched = true;
        for (const auto& ch : r->expanded) {
            const auto it = actual.find(ch.slot);
            if (it == actual.end() || it->second < 0) {
                out.unread.push_back(ch); allMatched = false; continue;
            }
            if (it->second == int64_t(ch.item)) {
                out.matched.push_back(ch);
                if (ch.slot == primSlot) primMatched = true;
            } else {
                out.mismatched.push_back(ch); allMatched = false;
                if (ch.slot == primSlot) primMatched = false;
            }
        }
        if (out.status == Resolution::Ambiguous && !allMatched) return out;
        if (allMatched && !r->expanded.empty() && r->missing.empty() && !r->cycle) { out.status = Resolution::FullSet; return out; }
        if (r->expanded.empty() && presetItemRead == chosen) { out.status = Resolution::FullSet; return out; }
        if (primMatched) {
            out.status = Resolution::PrimaryMatchOnly;
            if (!out.mismatched.empty() && rgbOf && out.primaryKnown) {
                for (uint32_t p : cands) {
                    const PresetRow* other = row(p);
                    if (!other) continue;
                    for (const auto& ch : other->expanded) {
                        if (ch.slot != primSlot) continue;
                        Rgb c;
                        if (rgbOf(ch.item, &c) && c == out.primary && ch.item != out.primaryItem) {
                            out.status = Resolution::SameColourDifferentKit; return out;
                        }
                    }
                }
            }
        } else {
            out.status = out.mismatched.empty() ? Resolution::Unread : Resolution::CustomColour;
        }
        return out;
    }

private:
    std::vector<PresetRow> rows_;
    std::map<uint32_t, size_t> byPart_;
    std::map<uint32_t, std::map<uint32_t, std::vector<size_t>>> byAny_;

    void expandOne(const Table& table, uint32_t item, std::set<uint32_t>& path, int depth,
                   PresetRow& r, std::set<uint64_t>& seen) {
        if (depth > 8) { r.cycle = true; return; }
        if (path.count(item)) { r.cycle = true; return; }
        const PartData* d = table.find(item);
        if (!d) { r.missing.push_back(item); return; }
        if (d->children.empty()) return;
        path.insert(item);
        for (const auto& ch : d->children) {
            const ChildLink link{ch.first, ch.second};
            const uint64_t key = (uint64_t(link.slot) << 32) | link.item;
            if (!seen.insert(key).second) { r.duplicate.push_back(link); continue; }
            r.expanded.push_back(link);
            expandOne(table, link.item, path, depth + 1, r, seen);
        }
        path.erase(item);
    }
};

struct Expansion {
    std::vector<ChildLink> links;
    std::vector<uint32_t> missing;
    std::vector<ChildLink> duplicate;
    bool cycle = false;
};

// Expand one part's children recursively outside the preset index (tests and shared engine).
inline Expansion expandPart(const Table& table, uint32_t part) {
    Expansion out;
    std::set<uint32_t> path;
    std::set<uint64_t> seen;
    std::function<void(uint32_t, int)> go = [&](uint32_t id, int depth) {
        if (depth > 8 || path.count(id)) { out.cycle = true; return; }
        const PartData* d = table.find(id);
        if (!d) { out.missing.push_back(id); return; }
        path.insert(id);
        for (const auto& ch : d->children) {
            const ChildLink link{ch.first, ch.second};
            const uint64_t key = (uint64_t(link.slot) << 32) | link.item;
            if (!seen.insert(key).second) { out.duplicate.push_back(link); continue; }
            out.links.push_back(link);
            go(link.item, depth + 1);
        }
        path.erase(id);
    };
    go(part, 1);
    return out;
}

struct RgbMatch {
    bool found = false, withinDelta = false;
    uint32_t item = 0;
    Rgb actual, target;
    int delta = 0;
};
inline RgbMatch nearestRgb(const std::vector<std::pair<uint32_t, Rgb>>& candidates, const Rgb& goal, int maxDelta) {
    RgbMatch best;
    best.target = goal;
    for (const auto& c : candidates) {
        if (!c.second.valid()) continue;
        const int d = colourDelta(c.second, goal);
        if (!best.found || d < best.delta || (d == best.delta && c.first < best.item)) {
            best.found = true; best.item = c.first; best.actual = c.second; best.delta = d;
        }
    }
    best.withinDelta = best.found && best.delta <= maxDelta;
    return best;
}

}  // namespace vshop_colour
