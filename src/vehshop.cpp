// Kerosene - Mod Shop and Wheels & Tires (0.11.1): every slot the vehicle you're in has, every part the game lists for
// it, the parts its other kits carry, and every part in the game for a slot.
//
// The base is Gamen0ut's pull request #133 (issue #128 by fraustiz; see release/THIRD-PARTY.txt): the game lists a
// car's slots (vmods::slotList) and the parts each slot accepts (vmods::slotParts). #133 used ten slots with numbered
// parts and fitted "the last listed" as the best everywhere, body parts included. Here:
//   - every slot the car has, grouped as a mod shop groups them (Performance, Body, Wheels & Tires, Paint & Wraps,
//     Lights, Windows & Interior, Police & Emergency, Plates, Advanced), named from the game files: a slot's hash is
//     joaat of its name in _common/modtypes, a part's name is the catalog's English name (data\vehicle_parts.txt,
//     tools/re/gen_vehicle_data.py);
//   - Full Upgrade changes performance only (engine, brakes, gearbox, suspension, intake, engine parts), and picks the
//     highest "Stage" / "Level" by name, the last listed only when the names don't say; the looks stay;
//   - Back to Stock puts back every slot Kerosene changed on that car (the last six cars are remembered);
//   - Parts for This Vehicle: the parts its other kits' presets carry (police bars, service liveries...: about 333 a model,
//     data\vehicle_model_parts.txt), and Every Part in the Game for that slot (the game's mod item catalog). Those aren't
//     in the car's kit, so the fit native refuses them: they go on with the game's own add routine (no kit check,
//     vmods::addPart). A part made for another model may not show on this one.
// Fitting is the mod shop's way: what's in the slot off, the new part on (fit native 0xF8D9720AB9633C40), checked in its
// slot 0.4 s later; a part the native didn't take is tried once more with the game's add. Everything on the UI fiber,
// except fits made by a job (Saved Vehicles), which only queue their checks.
//
// 0.14.2 (#363 Vektor010, #146 Eisbrecher17; the ideas and the slots from Eisbrecher17's reworked vehshop.cpp on #146):
//   - parts go on and off through ViceHook's part calls (addVehiclePart / removeVehiclePart, ViceHook 0.9.0 and newer):
//     the add replaces the part in its slot, takes the parts the fit native refuses and shows them. The game's add
//     (vmods::addPart), the retry for a refused part, put it on beside what was there and out of the slot read's
//     sight, so a refused part fitted again and again piled up: two tire sets front and rear, a lift kit on a lift kit
//     (#363's logs: Random Look pressed six times in two seconds, its fits and checks overlapping). Without those
//     calls, the way before 0.14.2, except that Random Look no longer retries with the game's add;
//   - Back to Stock puts back the car's whole part list as it was before Kerosene's first change (getVehicleParts):
//     everything added since comes off, the factory parts go back on. A slot-by-slot put-back missed the parts no slot
//     read shows (a forced tire read 00000000, so "Stock: 15 of 15" left the wheels off);
//   - the game's "wheels" slot (975AC445) is where a wheel's position part sits ("Wheel 38"), not the rims: picking from
//     it at random took the wheels off. Rims are the game's "rims" slot (5FBD8E4D), 475 named styles, now its own page
//     (every car, the ones that fit the model: vehicleModFits);
//   - Random Look leaves the wheels slot alone, takes its rims from the rim styles and only parts that fit the model,
//     and Random Look and Full Upgrade wait while the last one's parts are still being checked;
//   - part names without the game's text markup ("00~case_lower~s~case_end~ Classic Six Rims" -> "00s Classic Six Rims").
#include "kerosene.h"
#include "vhx.h"
#include "vehshop_stock.h"
#include "drivetrain.h"
#include "drivetrain_stability.h"
#include "vehsmart.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>

namespace ui {const Item* liveSelected();}
namespace vshop {
namespace {
constexpr uint64_t kGetSlot = 0x5F92584040AFFA8Bull;
constexpr uint64_t kFit = 0xF8D9720AB9633C40ull;
constexpr uint64_t kRemove = 0xBAF45734DD937C4Eull;
constexpr uint64_t kItemSlot = 0xAC7E989CA0303B7Aull;  // (item) -> the slot it goes in

// ---- data\vehicle_parts.txt -------------------------------------------------------------------------------------
struct SlotInfo { uint32_t hash = 0; std::string group, name; };
std::vector<SlotInfo> g_slots;                       // in the Mod Shop's order
std::unordered_map<uint32_t, size_t> g_slotIndex;    // hash -> g_slots
std::unordered_map<uint32_t, std::string> g_parts;   // item hash -> English name
std::map<std::string, std::vector<Kit>> g_kits;      // model -> its kits, its own first
std::unordered_map<uint32_t,std::string> zhParts,zhHints,zhSlots,zhEffects;
std::string localName(const std::unordered_map<uint32_t,std::string>& names,uint32_t key) {
    if(i18n::language()!="zh-CN") return {};
    auto it=names.find(key);
    return it==names.end()?std::string():it->second;
}
std::string rawName(uint32_t key) {
    auto it=g_parts.find(key);
    return it==g_parts.end()?std::string():it->second;
}
bool g_loaded = false;
bool g_missing = false;  // data\vehicle_parts.txt isn't there (Kerosene.asi copied without its data folder)

const char* const kGroups[] = {"Performance", "Body", "Wheels & Tires", "Paint & Wraps", "Lights", "Windows & Interior",
                               "Police & Emergency", "Plates", "Advanced"};
constexpr int kGroupCount = int(sizeof(kGroups) / sizeof(kGroups[0]));
constexpr int kWheels = 2, kAdvanced = 8;
constexpr uint32_t kWheelsSlot = 0x975AC445u;  // joaat("wheels"): a wheel's position part ("Wheel 38"), not its rims
constexpr uint32_t kRimsSlot = 0x5FBD8E4Du;    // joaat("rims"): the rim styles
constexpr uint32_t kRimStyles[] = {
#include "rim_styles.inc"
};

void load() {
    if (g_loaded) return;
    g_loaded = true;
    for(const auto &line:util::readLines(util::dataDir()+L"parts_zh.txt")){
        auto cols=util::split(line,'|');
        if(cols.size()!=3 || cols[2].empty()) continue;
        uint32_t id=uint32_t(strtoul(cols[1].c_str(),nullptr,16));
        if(id) (cols[0]=="E"?zhEffects:cols[0]=="P"?zhParts:cols[0]=="S"?zhSlots:zhHints)[id]=cols[2];
    }
    util::log("local mod shop: %zu parts, %zu hints",zhParts.size(),zhHints.size());
    const std::wstring path = util::dataDir() + L"vehicle_parts.txt";
    const std::vector<std::string> lines = util::readLines(path);
    for (const std::string& l : lines) {
        if (l.size() < 3 || l[1] != '|') continue;
        const std::vector<std::string> p = util::split(l, '|');
        if (l[0] == 'P' && p.size() >= 3) {
            g_parts[uint32_t(strtoul(p[1].c_str(), nullptr, 16))] = vshop_stock::plainName(p[2]);
        } else if (l[0] == 'S' && p.size() >= 4) {
            SlotInfo s;
            s.hash = uint32_t(strtoul(p[1].c_str(), nullptr, 16));
            s.group = p[2];
            s.name = p[3];
            if (!g_slotIndex.count(s.hash)) {
                g_slotIndex[s.hash] = g_slots.size();
                g_slots.push_back(s);
            }
        } else if (l[0] == 'K' && p.size() >= 4) {
            Kit k;
            k.kit = uint32_t(strtoul(p[2].c_str(), nullptr, 16));
            k.name = p[3];
            if (p.size() >= 5)
                for (const std::string& h : util::split(p[4], ','))
                    if (const uint32_t v = uint32_t(strtoul(util::trim(h).c_str(), nullptr, 16))) k.presets.push_back(v);
            g_kits[p[1]].push_back(k);
        }
    }
    // 0.14.2 (#146): vehicle_parts.txt calls the wheels slot "Rims" and has no rims slot; the two named apart, the rims
    // just before the wheels in Wheels & Tires.
    const bool noFile = g_slots.empty();
    if (const auto it = g_slotIndex.find(kWheelsSlot); it != g_slotIndex.end()) g_slots[it->second].name = "Wheels";
    if (!noFile && !g_slotIndex.count(kRimsSlot)) {
        size_t at = g_slots.size();
        if (const auto it = g_slotIndex.find(kWheelsSlot); it != g_slotIndex.end()) at = it->second;
        g_slots.insert(g_slots.begin() + long(at), SlotInfo{kRimsSlot, "Wheels & Tires", "Rims"});
        g_slotIndex.clear();
        for (size_t i = 0; i < g_slots.size(); ++i) g_slotIndex[g_slots[i].hash] = i;
    }
    util::log("mod shop: %s: %zu slots, %zu part names, %zu models' kits", util::toUtf8(path).c_str(), g_slots.size(),
              g_parts.size(), g_kits.size());
    if (noFile) {
        g_missing = true;
        util::notify("Kerosene\\vehicle_parts.txt is missing: copy Kerosene's whole data folder, not only Kerosene.asi "
                     "(the Mod Shop can't name or group anything without it)");
    }
}

int groupOf(uint32_t slot) {
    load();
    const auto it = g_slotIndex.find(slot);
    if (it == g_slotIndex.end()) return kAdvanced;
    for (int g = 0; g < kGroupCount; ++g)
        if (g_slots[it->second].group == kGroups[g]) return g;
    return kAdvanced;
}

// ---- reading and fitting ------------------------------------------------------------------------------------------
bool natives() { return game::nativeOk(kGetSlot) && game::nativeOk(kFit) && game::nativeOk(kRemove); }
void nativeFit(const Vehicle& v, uint32_t item) { vh::invoke<void>(kFit, v, uint64_t(item), uint64_t(0)); }
void nativeRemove(const Vehicle& v, uint32_t item) { vh::invoke<void>(kRemove, v, uint64_t(item)); }

// 0.14.2: ViceHook's part calls (main.h, "Vehicle parts"), looked up so an older ViceHook still runs the natives' way.
struct PartApi {
    int (*get)(Vehicle, uint32_t*, int) = nullptr;
    BOOL (*add)(Vehicle, uint32_t) = nullptr;
    BOOL (*remove)(Vehicle, uint32_t) = nullptr;
    int (*fits)(Vehicle, uint32_t) = nullptr;  // vehicleModFits: 1 suits the model, 0 only other models', -1 can't tell
    bool looked = false;
};
PartApi& api() {
    static PartApi a;
    if (!a.looked) {
        a.looked = true;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
            a.get = reinterpret_cast<int (*)(Vehicle, uint32_t*, int)>(reinterpret_cast<void*>(GetProcAddress(vh, "getVehicleParts")));
            a.add = reinterpret_cast<BOOL (*)(Vehicle, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(vh, "addVehiclePart")));
            a.remove = reinterpret_cast<BOOL (*)(Vehicle, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(vh, "removeVehiclePart")));
            a.fits = reinterpret_cast<int (*)(Vehicle, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(vh, "vehicleModFits")));
        }
        util::log("mod shop: ViceHook's part calls %s", a.get && a.add && a.remove ? "found" : "missing: the natives' way");
    }
    return a;
}
bool apiParts() { const PartApi& a = api(); return a.get && a.add && a.remove; }
// The car's whole part list (factory parts, the shops', the ones added since). False: can't be read.
bool allParts(const Vehicle& v, std::vector<uint32_t>* out) {
    out->clear();
    if (!api().get || !game::exists(v)) return false;
    std::vector<uint32_t> buf(512);
    int n = api().get(v, buf.data(), int(buf.size()));
    if (n > int(buf.size())) {
        buf.resize(size_t(n));
        n = api().get(v, buf.data(), int(buf.size()));
    }
    if (n < 0 || n > int(buf.size())) return false;
    out->assign(buf.begin(), buf.begin() + n);
    return true;
}
// The same, read at most every 0.25 s (pages, slot reads and checks ask often); a fit reads it again.
struct NowParts { Vehicle v; double at = 0; bool ok = false; std::vector<uint32_t> ids; };
NowParts g_nowParts;
const NowParts& nowParts(const Vehicle& v) {
    const double t = util::now();
    if (g_nowParts.v != v || t >= g_nowParts.at) {
        g_nowParts.v = v;
        g_nowParts.at = t + 0.25;
        g_nowParts.ok = allParts(v, &g_nowParts.ids);
    }
    return g_nowParts;
}
void forgetNowParts() { g_nowParts.at = 0; }
bool onCar(const Vehicle& v, uint32_t item) {
    const NowParts& n = nowParts(v);
    return n.ok && std::find(n.ids.begin(), n.ids.end(), item) != n.ids.end();
}
// The slot a part goes in, by the game's slot native, kept (a part's slot never changes).
uint32_t partSlot(uint32_t id) {
    static std::unordered_map<uint32_t, uint32_t> s_slot;
    const auto it = s_slot.find(id);
    if (it != s_slot.end()) return it->second;
    const uint32_t s = slotOf(id);
    if (s_slot.size() < 50000) s_slot[id] = s;
    return s;
}
// The part the car's whole list has in SLOT (0: none). A part the fit native refuses, put on by ViceHook's add,
// reads 00000000 in its slot and is still on this list (a forced tire, a lift kit, a factory bumper).
uint32_t listedOnCar(const Vehicle& v, uint32_t slot) {
    const NowParts& n = nowParts(v);
    if (!n.ok) return 0;
    for (uint32_t id : n.ids)
        if (id != slot && partSlot(id) == slot) return id;
    return 0;
}
// Whether a part suits the car's model (-1 can't tell: kept).
bool fitsModel(const Vehicle& v, uint32_t item) { return !api().fits || api().fits(v, item) != 0; }

// The car's mod component, found once a second at most: finding it reads memory with VirtualQuery, about 3 ms a call under
// larp (research/vehicles/NOTES.md), and a group page reads every slot of the car.
struct InfoCache { Vehicle v; vmods::Info in; bool ok = false; double at = 0; };
InfoCache g_info;
const vmods::Info* infoOf(const Vehicle& v) {
    const double now = util::now();
    if (g_info.v != v || now >= g_info.at) {
        g_info.v = v;
        g_info.at = now + 1.0;
        g_info.ok = game::exists(v) && vmods::inspect(Entity(v), &g_info.in) && g_info.in.ecs;
    }
    return g_info.ok ? &g_info.in : nullptr;
}

bool gameAdd(const Vehicle& v, uint32_t item) {
    const vmods::Info* info = infoOf(v);
    if (!info || !info->compC1E) return false;
    const vmods::Info& in = *info;
    uint64_t def = 0;
    if (!vmods::findItems(&item, 1, &def) || !def) return false;
    return vmods::addPart(in, def);
}

// The parts Kerosene changed on a car, as they were before (Back to Stock). The last six cars.
// 0.14.2: and the car's whole part list before the first change (parts; ViceHook's getVehicleParts), which Back to
// Stock puts back as it was.
// touched: every slot Kerosene changed on it (Back to Stock leaves the others, a paint from another page say, alone).
struct Stock {
    Vehicle v;
    std::map<uint32_t, uint32_t> items;
    std::vector<uint32_t> parts;
    bool snapped = false;
    std::set<uint32_t> touched;
};
std::vector<Stock> g_stock;
Stock* stockOf(const Vehicle& v, bool make) {
    for (Stock& s : g_stock)
        if (s.v == v) return &s;
    if (!make) return nullptr;
    if (g_stock.size() >= 6) g_stock.erase(g_stock.begin());
    g_stock.push_back(Stock{});
    g_stock.back().v = v;
    return &g_stock.back();
}
void snapStock(const Vehicle& v) {
    Stock* s = stockOf(v, true);
    if (s->snapped) return;
    s->snapped = true;
    if (allParts(v, &s->parts)) util::log("mod shop: %zu parts on the car before the first change, kept for Back to Stock", s->parts.size());
}
void rememberStock(const Vehicle& v, uint32_t slot, int64_t cur) {
    snapStock(v);
    Stock* s = stockOf(v, true);
    s->touched.insert(slot);
    if (cur < 0) return;  // unknown: nothing to put back
    if (!s->items.count(slot)) s->items[slot] = uint32_t(cur);
}

// Fits waiting for their check, and batches (Full Upgrade, a saved vehicle) that say how many took when all are checked.
struct Pending { Vehicle v; uint32_t slot = 0, item = 0; double at = 0; bool added = false; int batch = 0; bool callOk = false; };
struct Batch { int id = 0; std::string what; int total = 0, done = 0, took = 0; bool noForce = false; };
std::vector<Pending> g_pending;
struct AcceptedInstall { Vehicle v; uint32_t item; double until; };
std::vector<AcceptedInstall> g_accepted;
void noteAccepted(Vehicle v,uint32_t item){ if(!v.valid()||!item)return; const double now=util::now(); for(auto& a:g_accepted) if(a.v==v&&a.item==item){a.until=now+4.0;return;} g_accepted.push_back({v,item,now+4.0}); }
bool installAccepted(Vehicle v,uint32_t item){ const double now=util::now(); for(auto& a:g_accepted) if(a.v==v&&a.item==item&&now<a.until) return true; return false; }
std::vector<Batch> g_batches;
int g_nextBatch = 1, g_openBatch = 0;
// The open batch never forces a part the fit native refused on with the game's add (Random Look, without ViceHook's
// part calls: that add puts the part on beside the one there, so presses piled parts up).
void openBatchNoForce() {
    for (Batch& b : g_batches)
        if (b.id == g_openBatch) b.noForce = true;
}
// A batch of the car's still being checked (a second Random Look or Full Upgrade waits for it).
bool busyWith(const Vehicle& v) {
    for (const Pending& p : g_pending)
        if (p.v == v && p.batch) return true;
    return false;
}
bool batchNoForce(int id) {
    for (const Batch& b : g_batches)
        if (b.id == id) return b.noForce;
    return false;
}
bool g_saidRefused = false;
// Back to Stock's check, a moment after: what's still off or still on, in the log and on screen.
struct StockCheck { Vehicle v; double at = 0; vshop_stock::Plan want; };
std::vector<StockCheck> g_stockChecks;

void finish(int batch, bool took) {
    if (!batch) return;
    for (size_t i = 0; i < g_batches.size(); ++i) {
        Batch& b = g_batches[i];
        if (b.id != batch) continue;
        ++b.done;
        b.took += took ? 1 : 0;
        if (b.done >= b.total) {
            util::log("mod shop: %s: %d of %d parts in their slots", b.what.c_str(), b.took, b.total);
            util::notify(i18n::tr("%s: %d of %d parts on").c_str(), b.what.c_str(), b.took, b.total);
            g_batches.erase(g_batches.begin() + long(i));
        }
        return;
    }
}

// ---- the car's slots and parts ------------------------------------------------------------------------------------
// Read for the car you're in when a page opens (the game's own lists, vmods); empty off build 1.0.2.1.
struct Car {
    Vehicle v;
    uint64_t model = 0;
    bool readable = false;
    std::vector<uint32_t> slots;
    std::map<uint32_t, std::vector<uint32_t>> parts;
};
Car g_car;
const Car& car(bool fresh) {
    const Vehicle v = game::vehicle();
    if (!fresh && v == g_car.v && game::exists(v)) return g_car;
    g_car = Car{};
    g_car.v = v;
    if (!game::exists(v)) return g_car;
    g_car.model = game::modelOf(v);
    const vmods::Info* in = infoOf(v);
    if (!in || !vmods::slotList(*in, &g_car.slots)) return g_car;
    g_car.readable = true;
    for (uint32_t s : g_car.slots) vmods::slotParts(*in, s, &g_car.parts[s]);
    // What the game listed, once per car (ViceHook.log): every slot, how many parts, and the part in it.
    static Vehicle s_logged;
    if (s_logged != v) {
        s_logged = v;
        size_t withParts = 0, total = 0;
        std::string line;
        for (uint32_t s : g_car.slots) {
            const size_t n = g_car.parts[s].size();
            withParts += n ? 1 : 0;
            total += n;
            line += util::fmt(" %s=%zu", slotName(s).c_str(), n);
        }
        util::log("mod shop: %s: %zu slots, %zu with parts listed, %zu parts:%s", models::vehicleName(g_car.model).c_str(),
                  g_car.slots.size(), withParts, total, line.c_str());
    }
    return g_car;
}
// Outside the functions that return it: as a static in one, the compiler makes one of two versions of the code by chance.
const std::vector<uint32_t> kNoParts;
const std::vector<uint32_t>& listed(uint32_t slot) {
    const auto it = g_car.parts.find(slot);
    return it == g_car.parts.end() ? kNoParts : it->second;
}
bool hasSlot(uint32_t slot) { return std::find(g_car.slots.begin(), g_car.slots.end(), slot) != g_car.slots.end(); }

// Parts for This Vehicle: its model's parts across all its kits (data\vehicle_model_parts.txt), by the slot the game
// says each goes in. Read for one model at a time.
uint64_t g_mpModel = 0;
std::map<uint32_t, std::vector<uint32_t>> g_modelParts;
const std::vector<uint32_t>& modelParts(uint32_t slot) {
    if (g_mpModel != g_car.model) {
        g_mpModel = g_car.model;
        g_modelParts.clear();
        const models::Model* m = models::find(models::VEHICLES, g_car.model);
        if (m && game::nativeOk(kItemSlot)) {
            const std::string prefix = util::lower(m->name) + "|";
            for (const std::string& l : util::readLines(util::dataDir() + L"vehicle_model_parts.txt")) {
                if (l.compare(0, prefix.size(), prefix) != 0) continue;
                int n = 0;
                for (const std::string& h : util::split(l.substr(prefix.size()), ',')) {
                    const uint32_t item = uint32_t(strtoul(h.c_str(), nullptr, 16));
                    if (!item) continue;
                    const uint32_t s = vh::invoke<uint32_t>(kItemSlot, uint64_t(item));
                    if (s && s != item) g_modelParts[s].push_back(item), ++n;
                }
                util::log("mod shop: %s: %d parts of its kits in %zu slots", m->name.c_str(), n, g_modelParts.size());
                break;
            }
        }
    }
    const auto it = g_modelParts.find(slot);
    return it == g_modelParts.end() ? kNoParts : it->second;
}

// Every Part in the Game: the catalog by slot. The slot each item's meta names is used when the game's own slot native
// agrees with it on a sample; otherwise the native is asked for every item, a thousand a frame (vshop::tick).
std::vector<vmods::CatalogItem> g_catalog;
std::unordered_map<uint32_t, std::vector<uint32_t>> g_bySlot;
int g_catalogState = 0;  // 0 not read, 1 reading by native, 2 ready, -1 unreadable
size_t g_classifyAt = 0;
void readCatalog() {
    if (g_catalogState) return;
    if (!vmods::catalog(&g_catalog) || g_catalog.empty()) {
        g_catalogState = -1;
        return;
    }
    int sample = 0, agree = 0;
    if (game::nativeOk(kItemSlot))
        for (size_t i = 0; i < g_catalog.size() && sample < 64; i += std::max<size_t>(1, g_catalog.size() / 64)) {
            if (!g_catalog[i].slot) continue;
            ++sample;
            agree += vh::invoke<uint32_t>(kItemSlot, uint64_t(g_catalog[i].hash)) == g_catalog[i].slot ? 1 : 0;
        }
    const bool trustMeta = sample >= 8 && agree * 10 >= sample * 9;
    util::log("mod shop: catalog %zu mod items; the meta's slot agrees with the game's on %d of %d: %s", g_catalog.size(), agree,
              sample, trustMeta ? "used as it is" : "every item asked instead");
    if (trustMeta || !game::nativeOk(kItemSlot)) {
        for (const vmods::CatalogItem& c : g_catalog)
            if (c.slot) g_bySlot[c.slot].push_back(c.hash);
        g_catalogState = 2;
    } else {
        g_catalogState = 1;
        g_classifyAt = 0;
    }
}

// ---- names --------------------------------------------------------------------------------------------------------
// A colour in words, from the RGB the game gives a paint: hue, and dark / light / pale, or a grey by its lightness.
std::string colourWords(int r, int g, int b) {
    const float R = r / 255.f, G = g / 255.f, B = b / 255.f;
    const float mx = std::max(R, std::max(G, B)), mn = std::min(R, std::min(G, B)), l = (mx + mn) / 2.f, d = mx - mn;
    const float s = d < 1e-4f ? 0.f : d / (1.f - std::fabs(2.f * l - 1.f));
    if (s < 0.12f || d < 0.06f) {
        if (l < 0.08f) return i18n::tr("Black");
        if (l > 0.92f) return i18n::tr("White");
        if (l < 0.3f) return i18n::tr("Dark Grey");
        if (l > 0.62f) return i18n::tr("Silver");
        return i18n::tr("Grey");
    }
    float h = 0.f;
    if (mx == R) h = std::fmod((G - B) / d, 6.f);
    else if (mx == G) h = (B - R) / d + 2.f;
    else h = (R - G) / d + 4.f;
    h *= 60.f;
    if (h < 0.f) h += 360.f;
    static const struct { float to; const char* name; } kHues[] = {
        {12, "Red"}, {40, "Orange"}, {52, "Gold"}, {68, "Yellow"}, {90, "Lime"}, {150, "Green"}, {175, "Teal"}, {195, "Cyan"},
        {215, "Sky Blue"}, {245, "Blue"}, {270, "Indigo"}, {290, "Purple"}, {320, "Magenta"}, {345, "Pink"}, {361, "Red"}};
    const char* hue = "Red";
    for (const auto& k : kHues) if (h < k.to) { hue = k.name; break; }
    // The whole name is one text ("Dark Red", "Muted Light Blue"), so each language words it its own way (the order of
    // the words, agreement) and "Light" here never shares a translation with the weather's "Light".
    std::string name = hue;
    if (name == "Orange" && l < 0.35f) name = "Brown";
    else if (name == "Red" && l > 0.7f) name = "Pink";
    else if (l < 0.35f) name = "Dark " + name;
    else if (l > 0.75f) name = "Pale " + name;
    else if (l > 0.6f) name = "Light " + name;
    if (s < 0.3f && l >= 0.35f && l <= 0.75f) name = "Muted " + name;
    return i18n::tr(name);
}

// The colour the game gives an item, asked once (-1: none: it isn't a colour).
std::unordered_map<uint32_t, int32_t> g_colours;
int32_t colourOf(uint32_t item) {
    const auto it = g_colours.find(item);
    if (it != g_colours.end()) return it->second;
    uint8_t r = 0, g = 0, b = 0;
    const int32_t c = vmods::itemColour(item, &r, &g, &b) ? int32_t((r << 16) | (g << 8) | b) : -1;
    g_colours[item] = c;
    return c;
}

bool named(uint32_t item) {
    load();
    return g_parts.count(item) > 0;
}

// What a part is called on a page: the game's name (a paint with its colour: "Jade #2E8B57"); a colour the game has no
// name for by its colour ("Dark Red #8B1E1E"); a part of the model's own with no name in the game's files by its slot and
// place ("Spoiler 3 (factory)", *unnamed counts them on the page; without it "Factory part").
std::string label(uint32_t slot, uint32_t item, int* unnamed) {
    if (!item) return i18n::tr("None");
    const int32_t c = colourOf(item);
    const std::string hex = c >= 0 ? util::fmt(" #%06X", unsigned(c)) : std::string();
    if (named(item) || !localName(zhParts,item).empty()) return partName(item) + hex;
    if (c >= 0) return colourWords((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF) + hex;
    if (!unnamed) return i18n::tr("Factory part");
    return util::fmt(i18n::tr("%s %d (factory)").c_str(), slotName(slot).c_str(), ++*unnamed);
}
std::string itemName(uint32_t item) { return label(0, item, nullptr); }

// What a page shows: the car you're in, its name.
std::string carName() {
    const std::string n = models::vehicleName(g_car.model);
    return n.empty() ? util::fmt("0x%016llX", (unsigned long long)g_car.model) : n;
}

// The item in the open slot page's slot, read at most every 0.3 s (each read walks the game's mod component).
uint32_t g_slot = 0;  // the slot page's slot
int g_slotPage = -1;
inline int slotPageId() { return g_slotPage; }
struct Cur { Vehicle v; uint32_t slot = 0; int64_t item = -1; double at = 0; };
Cur g_cur;
int64_t current(uint32_t slot) {
    const double now = util::now();
    const Vehicle v = game::vehicle();
    if (g_cur.v != v || g_cur.slot != slot || now >= g_cur.at) g_cur = {v, slot, game::exists(v) ? readSlot(v, slot) : -1, now + 0.3};
    return g_cur.item;
}

// ---- Full Upgrade, Back to Stock, Random Look --------------------------------------------------------------------------
// Performance slots Full Upgrade fills: not weight, drivetrain or pro builds (whole looks). The Boost slot is filled too,
// but with its nitrous part (see upgradePick): the same slot also holds KERS/drag boost parts.
bool upgradeSlot(uint32_t slot) {
    static const uint32_t skip[] = {0xE6DE018Fu, 0x8A4A3454u, 0xE03DFE17u, 0x46E7A30Fu, util::joaat("weight"), util::joaat("drive"), util::joaat("probuild_presets")};
    for (uint32_t s : skip) if (s == slot) return false;
    return groupOf(slot) == 0;
}
// Boost slot (CF237743) pick: nitrous first (NITROUS_BOOST_BASIC 587B20F4), then any compatible part whose English or
// Chinese name says nitrous/氮气; KERS and other boost parts are only a last resort when no nitrous is listed.
// The best of a slot's parts: the highest "Stage N" / "Level N" / "N" in its name, else the last the game lists.
uint32_t best(const std::vector<uint32_t>& parts) {
    uint32_t pick = parts.empty() ? 0 : parts.back();
    int top = -1;
    for (uint32_t p : parts) {
        const std::string n = util::lower(rawName(p));
        int rank = -1;
        for (const char* w : {"stage ", "level ", "tier "}) {
            const size_t at = n.find(w);
            if (at != std::string::npos) rank = atoi(n.c_str() + at + strlen(w));
        }
        if (rank > top) top = rank, pick = p;
    }
    return pick;
}

// The Boost slot's part: nitrous (nitrous_basic 587B20F4) when the car lists it, else the best listed part whose name says
// nitrous; else (no nitrous listed) the slot's normal best, so a KERS-only car still gets its own boost fitted.
uint32_t upgradePick(uint32_t slot, const std::vector<uint32_t>& parts) {
    if (slot != 0xCF237743u) return best(parts);
    const uint32_t nitrous = 0x587B20F4u;
    if (std::find(parts.begin(), parts.end(), nitrous) != parts.end()) return nitrous;
    for (uint32_t p : parts) {
        const std::string n = util::lower(rawName(p) + " " + partName(p));
        if (n.find("nitrous") != std::string::npos || n.find("氮气") != std::string::npos) return p;
    }
    return best(parts);
}

Vehicle needCar() {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { util::notify("Get in a vehicle first"); return Vehicle{}; }
    if (!natives()) { util::notify("This game build doesn't have the mod item natives"); return Vehicle{}; }
    return v;
}

// A held key or quick presses: the next Random Look or Full Upgrade waits until the last one's parts are checked.
bool shopPending(const Vehicle& v);
bool automaticAllowed(uint32_t slot,uint32_t item,bool cosmetic=false);
void forgetUndoForStock(const Vehicle& v);
bool stillFitting(const Vehicle& v) {
    if (!shopPending(v)) return false;
    util::notify("%s","正在试装或核对上一项，请稍后再改。");
    return true;
}

void fullUpgradeImpl() {
    const Vehicle v = needCar();
    if (!v.valid() || stillFitting(v)) return;
    const Car& c = car(true);
    if (!c.readable) return util::notify("The parts list can't be read on this game build (1.0.2.1 only)");
    beginBatch(i18n::tr("Full Upgrade"));
    int n = 0, already = 0;
    for (uint32_t s : c.slots) {
        if (!upgradeSlot(s) || listed(s).empty()) continue;
        std::vector<uint32_t> compatibleParts;
        for(auto id:listed(s))if(fitsModel(v,id)&&automaticAllowed(s,id))compatibleParts.push_back(id);
        if(compatibleParts.empty())continue;
        const uint32_t item = upgradePick(s, compatibleParts);
        const auto raw=util::lower(rawName(item));
        if (raw.find("lift kit")!=std::string::npos || raw.find("stance")!=std::string::npos ||
            raw.find("suspension")!=std::string::npos) continue;
        util::log("mod shop: Full Upgrade: %s (%08X): %s (%08X) of %zu%s", slotName(s).c_str(), s, partName(item).c_str(), item, listed(s).size(),
                  s==0xCF237743u?(item==0x587B20F4u?" (nitrous)":" (Boost slot)"):"");
        if (readSlot(v, s) == int64_t(item)) { ++already; continue; }
        fit(v, s, item, false);
        ++n;
    }
    endBatch();
    if (!n) util::notify(already ? i18n::tr("Already fully upgraded (%d slots)").c_str() : i18n::tr("The game lists no upgrade parts for this vehicle").c_str(), already);
}

void backToStock() {
    const Vehicle v = needCar();
    if (!v.valid() || stillFitting(v)) return;
    Stock* s = stockOf(v, false);
    if (!s || (s->items.empty() && s->parts.empty())) return util::notify("Kerosene hasn't changed this vehicle's parts");
    // 0.14.2 (#363): the car's whole part list back as it was before Kerosene's first change, in the slots Kerosene
    // changed: what was added since off (the parts no slot read shows too), the factory parts on.
    forgetUndoForStock(v);
    std::vector<uint32_t> now;
    if (s->snapped && !s->parts.empty() && apiParts() && allParts(v, &now)) {
        const vshop_stock::Plan p = vshop_stock::plan(now, s->parts, partSlot, s->touched);
        int changed = 0;
        for (uint32_t id : p.off) changed += api().remove(v, id) ? 1 : 0;
        for (uint32_t id : p.on) changed += api().add(v, id) ? 1 : 0;
        util::log("mod shop: Back to Stock: %zu parts off, %zu back on (%zu slots changed, %zu parts saved)", p.off.size(),
                  p.on.size(), s->touched.size(), s->parts.size());
        for (uint32_t id : p.off) util::log("mod shop: Back to Stock: off %s (%08X)", partName(id).c_str(), id);
        for (uint32_t id : p.on) util::log("mod shop: Back to Stock: on %s (%08X)", partName(id).c_str(), id);
        for (uint32_t id : p.dropped)  // 0.15.0 (#363)
            util::log("mod shop: Back to Stock: the game had taken off %s (%08X), slot %08X", partName(id).c_str(), id, partSlot(id));
        forgetNowParts();
        if (g_cur.v == v) g_cur.at = 0;
        if (!changed && p.off.empty() && p.on.empty()) return util::notify("Already on its own parts");
        g_stockChecks.push_back({v, util::now() + 0.5, p});
        return;
    }
    // Without ViceHook's part calls (or no list read): slot by slot, the way before 0.14.2.
    const std::map<uint32_t, uint32_t> items = s->items;
    beginBatch(i18n::tr("Back to Stock"));
    int n = 0;
    for (const auto& kv : items)
        if (readSlot(v, kv.first) != int64_t(kv.second)) { fit(v, kv.first, kv.second, true); ++n; }
    endBatch();
    if (!n) util::notify("Already on its own parts");
}

// The rim styles that suit the car (vehicleModFits), the car's own listed rims too.
std::vector<uint32_t> rimChoices(const Vehicle& v) {
    std::vector<uint32_t> out;
    std::set<uint32_t> seen;
    for (uint32_t id : listed(kRimsSlot))
        if (seen.insert(id).second && fitsModel(v, id)) out.push_back(id);
    for (uint32_t id : kRimStyles)
        if (seen.insert(id).second && fitsModel(v, id)) out.push_back(id);
    return out;
}

// A random part in every slot of the looks (body, rims, tires, livery, lights): the performance and the sizes stay.
// 0.14.2 (#363): not the wheels slot (975AC445: the wheel's position part; a random one there took the wheels off),
// the rims from the rim styles; only parts that suit the model, no bash or bull bars for a bumper; and it waits while
// the last look is still being checked.
void randomLook() {
    const Vehicle v = needCar();
    if (!v.valid() || stillFitting(v)) return;
    const Car& c = car(true);
    if (!c.readable) return util::notify("The parts list can't be read on this game build (1.0.2.1 only)");
    static const uint32_t looks[] = {util::joaat("tyre_presets"), util::joaat("livery"), util::joaat("livery_layer_2"),
                                     util::joaat("tyres_sidewall_sticker")};
    static bool s_seeded = false;
    if (!s_seeded) { s_seeded = true; srand(unsigned(GetTickCount())); }
    const bool viaHook = apiParts();
    beginBatch(i18n::tr("Random Look"));
    if (!viaHook) openBatchNoForce();
    for (uint32_t s : c.slots) {
        if (s == kWheelsSlot || s==0xBCBDA116u || s == kRimsSlot) continue;
        const int g = groupOf(s);
        bool pick = g == 1 || g == 4;
        for (uint32_t l : looks) pick = pick || l == s;
        if (!pick) continue;
        std::vector<uint32_t> choices;
        for (uint32_t item : listed(s)) {
            if (!item || !fitsModel(v, item)||!automaticAllowed(s,item)) continue;
            const std::string n = util::lower(rawName(item));
            if (n.find("bash bar") != std::string::npos || n.find("bull bar") != std::string::npos) continue;
            choices.push_back(item);
        }
        if (choices.size() < 2) continue;
        fit(v, s, choices[size_t(rand()) % choices.size()], false);
    }
    // Rims: only through ViceHook's add, which replaces the rim (the game's add would put a second set on).
    if (viaHook) {
        const std::vector<uint32_t> rims = rimChoices(v);
        if (!rims.empty()){auto id=rims[size_t(rand())%rims.size()];if(automaticAllowed(kRimsSlot,id))fit(v,kRimsSlot,id,true);}
    }
    endBatch();
}

#include "style_only.inl"
#include "smartshop.inl"
#include "shop_kit.h"
bool kitInstalled(const Vehicle& v,uint32_t slot,uint32_t id,int64_t got){
    return shopkit::installed(slot,id,got,smart::dataOf,[&](uint32_t s){return readSlot(v,s);});
}
namespace live {bool checking(Vehicle);bool activeFor(const Vehicle&);}
bool factoryBusy(const Vehicle&);
bool outstanding(const Vehicle& v){
    if(factoryBusy(v))return true;
    for(const auto& p:g_pending)if(p.v==v)return true;
    for(const auto& c:g_stockChecks)if(c.v==v)return true;
    return false; // Live restore must not block its own retry.
}
#include "smartsuite.inl"
namespace rework {
    void invalidateLiveRating();
    int patternKind(uint32_t);
    std::string finishName(uint32_t);
    bool isPaint(uint32_t);
    const char* companionName(uint32_t s){
        switch(s){
        case 0xACE68306u:return "主色配套效果";
        case 0x7F520968u:return "副色配套效果";
        case 0x05271C29u:return "第三色配套效果";
        case 0x68DBE4F2u:return "第四色配套效果";
        case 0x69D2023Bu:return "第五色配套效果";
        default:return nullptr;
        }
    }
    std::string colourWordForItem(uint32_t);
    uint32_t itemSwatch(uint32_t);
    void reroll(int);
    int stylePageId();
    int paintRawPage();void pickRawPaint();
}
#include "shop_live.inl"
#include "smartsuite_ui.inl"
#include "vehshop_rework.inl"
#include "vehshop_stats.inl"
#include "vehshop_shops.inl"
namespace live {bool activeFor(const Vehicle& v){return trial.v==v&&trial.valid();}}
bool shopPending(const Vehicle& v){return smartsuite::hasPending(v)||live::checking(v)||live::activeFor(v);}
void forgetUndoForStock(const Vehicle& v){
    if(smartsuite::g_undo.v==v)smartsuite::g_undo={};
    if(live::owner==v)live::history.clear();
}
bool automaticAllowed(uint32_t slot,uint32_t item,bool cosmetic){
    using namespace smartsuite;
    if(slot==0xCF237743u&&g_locks.power)return false;
    if((cosmetic||paintOnly(slot)||rework::isPaint(slot))&&g_locks.paint)return false;
    if(slot==kTires&&(g_locks.grip||g_locks.rim||g_locks.suspension))return false;
    if(cosmetic){
        auto d=smart::dataOf(item);
        if(d&&!vshop_compare::isCosmeticOnly(*d,smart::g_table))return false;
    }
    return !lockFilter({{slot,item,false,""}}).empty();
}
// ---- Armour ------------------------------------------------------------------------------------------------------------
// The game's own bulletproof parts (#240), from vehicle_metadata.rpf of build 1.0.2.1. Two of their slots have no name of
// their own in _common/modtypes, so they were numbers under Advanced: body_armour (76694229) and tyre_armour (C496B855);
// the glass is a part in the Windows slot (its feature is joaat("feature_bulletproof_glass")). A part's protection is in
// its features: damage zones (veh_body_metal, veh_chassis, veh_engine for the body armour; veh_wheel_tyre for the tyres)
// and damage factors. Of body_armour's five parts, part 4 (06F8B9A9: factors 0 to 0.2) is the strongest; 1 to 3 range
// from 0.8 down to 0.1, and part 5 (46564C08, on no vehicle) leaves out the engine and body zones. The body armour also
// covers the engine. Vehicles that come with them: the Emancipator Stallion (glass, tyres, body 2), Bourbon Windsor,
// Black Moth Patriot, Beast Chino, Devil's Rope Gauntlet (glass only), Tsunami Zorrusso (tyres only) and more. Fitted
// like any part through the game's own add routine (anyPart), so they go on any car; Back to Stock takes them off.
constexpr uint32_t kSlotBodyArmour = 0x76694229, kSlotTyreArmour = 0xC496B855, kSlotWindows = 0xBF7DCC43;
constexpr uint32_t kBodyArmour[5] = {0xCDFB47AB, 0xDB37E224, 0xF9951EE2, 0x06F8B9A9, 0x46564C08};
constexpr uint32_t kBulletproofTyres = 0x814A5969, kBulletproofGlass = 0xB8F23806;

// The fuel tank is no damage zone of any part (the zones the parts list: body materials, chassis, engine, interior,
// rotor, rubber, wheel hub, tyres); the game keeps it apart, as its petrol tank health. Two natives switch its damage
// and its fires off on one vehicle, for as long as that vehicle exists (not kept in the save like a part).
constexpr uint64_t kTankDamage = 0x5DFFE3EBA86A0418ull, kTankFires = 0xE64FB50048F67954ull;
bool protectTank(const Vehicle& v, bool on) {
    if (!game::nativeOk(kTankDamage) || !game::nativeOk(kTankFires)) return false;
    VEHICLE::SET_DISABLE_VEHICLE_PETROL_TANK_DAMAGE(v, on ? TRUE : FALSE);
    VEHICLE::SET_DISABLE_VEHICLE_PETROL_TANK_FIRES(v, on ? TRUE : FALSE);
    if (on) VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 1000.f);
    util::log("mod shop: fuel tank protection %s", on ? "on" : "off");
    return true;
}

void fitArmour(const char* what, std::initializer_list<std::pair<uint32_t, uint32_t>> parts) {
    const Vehicle v = needCar();
    if (!v.valid()||stillFitting(v)) return;
    beginBatch(i18n::tr(what));
    for (const auto& [slot, item] : parts) {
        util::log("mod shop: %s: slot %08X item %08X", what, slot, item);
        fit(v, slot, item, true);
    }
    endBatch();
}
// 0.15 local: armour rows trial like part rows (hover preview, A confirms, A restores, B cancels).
void armourRow(ui::Menu& m, const std::string& title, std::initializer_list<std::pair<uint32_t, uint32_t>> parts,
               std::function<void()> onConfirm = {}) {
    const Vehicle v = game::vehicle();
    if (!game::exists(v) || !apiParts()) {
        m.action(title, "Bulletproof parts on this vehicle.", [parts, onConfirm] {
            fitArmour("Armour", parts);
            if (onConfirm) onConfirm();
        }).exp();
        return;
    }
    std::string key = "armour/" + title;
    const auto list = std::vector<std::pair<uint32_t, uint32_t>>(parts);
    for (auto& kv : list) key += util::fmt("/%08X=%08X", kv.first, kv.second);
    m.action(title, "试装：选中预览，A 确认，再按 A 还原，B 放弃。", live::pick(v, key, title, [list] {
        live::List out;
        for (auto& kv : list) out.push_back({kv.first, kv.second, true, "装甲"});
        return out;
    }, onConfirm)).exp();
}

// ---- pages -----------------------------------------------------------------------------------------------------------
int g_root = -1, g_groupPage = -1, g_moreParts = -1, g_everyPart = -1, g_wheels = -1, g_armour = -1;
int g_forcePage = -1, g_shopPage = -1, g_allTypesPage = -1;
int g_perfHub = -1, g_wheelsHub = -1, g_appearanceHub = -1, g_paintHub = -1, g_presetHub = -1, g_otherHub = -1;
int g_group = 0;
bool g_everything = false;  // Show Every Slot: slots this car doesn't list too, and Every Part in the Game
bool& g_bulletproof = upstreamshop::tireProtection();

std::string countText(size_t n) { return n ? util::fmt("%zu", n) : std::string(); }

int g_unnamedOnPage = 0;  // the unnamed parts numbered on the page being built

int wheelAdvanced=-1,wheelWarning=-1;
struct RiskChoice{Vehicle v{};int64_t model=0,old=-1;uint32_t slot=0,id=0;bool any=false;} wheelRequest;
bool riskySlot(uint32_t s){return s==kWheelsSlot||s==0xBCBDA116u;}
void manualFit(Vehicle v,uint32_t slot,uint32_t id,bool any){
    if(!riskySlot(slot)){fit(v,slot,id,any);return;}
    const auto old=readSlot(v,slot);
    if(old<0||smartsuite::hasPending(v)){util::notify("%s","当前布局无法核对，已取消。");return;}
    if(old==id)return;
    wheelRequest={v,int64_t(game::modelOf(v)),old,slot,id,any};
    ui::push(wheelWarning);
}
void riskPage(ui::Menu& m){
    auto r=wheelRequest;
    m.title="车轮结构风险";
    m.action("取消并返回","可能导致车轮消失、擦地冒火花或影响驾驶。换造型请选轮毂款式。",[]{ui::pop();});
    m.action("仍要更改 · "+slotName(r.slot),"可能影响行驶。更改前将记录原件，可在高级单件页尝试恢复。",[r]{
        if(game::vehicle()==r.v&&game::exists(r.v)&&int64_t(game::modelOf(r.v))==r.model&&
           !smartsuite::hasPending(r.v)&&readSlot(r.v,r.slot)==r.old)fit(r.v,r.slot,r.id,r.any);
        else util::notify("%s","车辆或配置已变化，已取消。");
        ui::pop();
    });
}
void partRow(ui::Menu& m, uint32_t slot, uint32_t item, bool anyPart, const char* desc) {
    std::string tip=i18n::tr(desc);
    if (i18n::language()=="zh-CN") {
        auto hint=localName(zhEffects,item);
        if (hint.empty()) hint=localName(zhHints,slot);
        tip=slotName(slot)+" · "+(hint.empty()?tip:hint);
        if (anyPart && slot!=kRimsSlot && tip.size()<145) tip+=" 跨版本配件可能不适配。";
    }
    // Live comparison: the description follows the selected part and the fitted value, never just a static hint.
    const std::function<std::string()> descLive = [slot,item,anyPart,tip,desc]() {
        smart::g_showDetail = ui::settings.compareDetail;
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) return std::string(i18n::tr("Get in a vehicle first."));
        const int64_t c = current(slot);
        std::string s = smart::partDesc(v, slot, item, c > 0 ? uint32_t(c) : 0u, c >= 0, anyPart);
        if(s.empty())s=tip;
        if(!ui::settings.compareDetail && smart::zh() && slot==kRimsSlot)s="改变轮毂造型。没发现这款轮毂直接改变抓地力，想改善雨天表现可调整轮胎。";
        // Default (concise) mode: plain words of gain/cost and coverage only; the old numeric hint and part id
        // stay in detailed mode (review: old numeric strings leaked back into the concise description).
        if (ui::settings.compareDetail) {
            std::string old = i18n::tr(desc);
            auto hint = localName(zhEffects, item);
            if (hint.empty()) hint = localName(zhHints, slot);
            if (!hint.empty() && slot!=0x40665BB5u && slot!=0x90C4FF07u && s!=tip) s += "\n" + hint;
            else if (hint.empty() && desc && *desc && s!=tip) s += "\n" + old;
            s += util::fmt("\n识别码：[%08X]", item);
        }
        if (busyWith(v)) s += i18n::language() == "zh-CN" ? "\n正在核对，稍后刷新读数。" : "\nVerifying, readings refresh in a moment.";
        return s;
    };
    // 0.15 local: every installable part row previews on hover (live::pick), A confirms, A again restores, B cancels.
    const std::string trialKey = util::fmt("part/%08X/%08X", slot, item);
    const Vehicle pv = game::vehicle();
    if (game::exists(pv) && apiParts()) {
        m.action(label(slot, item, &g_unnamedOnPage),
                 tip + (i18n::language() == "zh-CN" ? " 选中试装，A 确认，再按 A 还原。" : " Hover to trial, A confirms, A again restores."),
                 live::pick(pv, trialKey, slotName(slot) + " · " + partName(item), [slot, item, anyPart] {
                     return live::List{{slot, item, anyPart, "试装换件"}};
                 }))
            .val([slot, item, trialKey] {
                if (live::trial.key == trialKey) return std::string("试装中");
                return current(slot) == int64_t(item) ? i18n::tr("Fitted") : std::string();
            })
            .desc(descLive);
    } else {
        m.action(label(slot, item, &g_unnamedOnPage), tip, [slot, item, anyPart] {
             const Vehicle v = needCar();
             if (v.valid()) manualFit(v, slot, item, anyPart);
         })
            .val([slot, item] { return current(slot) == int64_t(item) ? i18n::tr("Fitted") : std::string(); })
            .desc(descLive);
    }
}

void buildSlot(ui::Menu& m) {
    load();
    g_unnamedOnPage = 0;
    const Car& c = car(false);
    m.title = slotName(g_slot);
    if (!game::exists(c.v)) { m.info("Get in a vehicle", "The parts listed are the ones the vehicle you're in accepts."); return; }
    if(riskySlot(g_slot))m.info("高风险 · 车轮结构","可能导致轮子消失或擦地。仅换轮毂请返回选择轮毂款式。");
    const std::vector<uint32_t>& parts = listed(g_slot);
    if(g_slot==0x805D8F10u||g_slot==0x46268FEEu){rework::liveryRows(m,c.v,g_slot);return;}
    if(smart::zh() && rework::isPaint(g_slot) && !parts.empty()){rework::colourRows(m,c.v,g_slot);return;}
    // 0.15.0 (#395 nuubcake11): no Remove on Rims and Wheels (nor a Stock row that is one): a car whose wheels were taken
    // off there stayed without them, and the same wheel put back in its slot didn't bring them back.
    const bool wheelSlot = g_slot == kWheelsSlot || g_slot == kRimsSlot;
    if (Stock* s = stockOf(c.v, false))
        if (s->items.count(g_slot)) {
            const uint32_t own = s->items[g_slot];
            const uint32_t ownId = own;
            if (own || !wheelSlot) {
                const std::string skey = util::fmt("stock/%08X", g_slot);
                m.action(util::fmt(i18n::tr("Stock: %s").c_str(), itemName(own).c_str()), "What this vehicle had in this slot before "
                         "Kerosene changed it. 选中试装，A 确认，再按 A 还原。", live::pick(c.v, skey, "原厂件 · " + slotName(g_slot), [slot = g_slot, own] {
                             return live::List{{slot, own, true, "恢复原厂件"}};
                         })).val([skey] { return live::trial.key == skey ? std::string("试装中") : std::string(); })
                    .desc([slot = g_slot, ownId]() {
                const Vehicle v = game::vehicle();
                if (!game::exists(v)) return std::string(i18n::tr("Get in a vehicle first."));
                const int64_t cur = readSlot(v, slot);
                if (i18n::language() == "zh-CN") {
                    return std::string("换回本车原厂件：") + partName(ownId) + "。当前：" +
                           (cur < 0 ? "未知（未读到）" : cur == 0 ? "空" : partName(uint32_t(cur))) +
                           (cur == int64_t(ownId) ? "，已是这个配置。" : "；换回后恢复改前的原厂状态。");
                }
                return std::string("Stock part: ") + partName(ownId);
            });
            }
        }
    if (!wheelSlot) {
        m.action("Remove", "Takes the part in this slot off. Some slots (body, rims) need a part, so the game may put "
                 "one back. 选中试装，A 确认，再按 A 还原。", [] {
             const Vehicle v = needCar();
             if (v.valid()) manualFit(v, g_slot, 0, false);
         })
            .val([slot=g_slot] { return current(slot) == 0 ? i18n::tr("Empty") : std::string(); })
            .desc([slot=g_slot] {
                const Vehicle v = game::vehicle();
                if (!game::exists(v)) return std::string(i18n::tr("Get in a vehicle first."));
                const int64_t cur = readSlot(v, slot);
                if (i18n::language() == "zh-CN") {
                    return std::string("卸下这个槽位的当前配件。") +
                           (cur < 0 ? "未读到当前配置，暂时无法比较。" : cur == 0 ? "当前已是空槽，无需卸下。" :
                            std::string("当前：") + partName(uint32_t(cur)) + "；部分槽位（车身、轮毂）必须保留配件，游戏可能自动补回。");
                }
                return std::string("Removes the part in this slot.");
            });
    }
    // Named parts first (in the game's order), then colours, then the model's own parts with no name in the game's files.
    std::vector<uint32_t> order = parts;
    std::stable_sort(order.begin(), order.end(), [](uint32_t a, uint32_t b) {
        auto rank = [](uint32_t i) { return named(i) ? 0 : colourOf(i) >= 0 ? 1 : 2; };
        return rank(a) < rank(b);
    });
    if(g_slot==kRimsSlot){rework::buildStanceRims(m);return;}
    for (uint32_t item : order) partRow(m, g_slot, item, false, "A part the game lists for this vehicle. On at once, as in a mod shop.");
    size_t more = 0;
    for (uint32_t item : modelParts(g_slot)) more += std::find(parts.begin(), parts.end(), item) == parts.end() ? 1 : 0;
    if (parts.empty()) {
        // Nothing the shop sells here: this model's other versions' parts right on the page, else the game's whole list for
        // the slot, so the page is never empty (both go on with the game's add routine).
        for (uint32_t item : modelParts(g_slot))
            partRow(m, g_slot, item, true, "A part of one of this model's other versions. Put on with the game's own add routine.");
        if (!more) {
            readCatalog();
            const auto it = g_bySlot.find(g_slot);
            if (g_catalogState == 2 && it != g_bySlot.end() && !it->second.empty()) {
                std::vector<std::pair<std::string, uint32_t>> rows;
                for (uint32_t item : it->second) rows.emplace_back(itemName(item), item);
                std::sort(rows.begin(), rows.end());
                for (size_t i = 0; i < rows.size() && i < 300; ++i)
                    partRow(m, g_slot, rows[i].second, true, "A part from the game's catalog. Put on with the game's own add routine.");
                if (rows.size() > 300) m.info("More", "Every Part in the Game below has them all, with a search.",
                                              [n = rows.size() - 300] { return util::fmt("+%zu", n); });
            } else {
                m.info("No parts listed", c.readable ? "The game lists no part for this slot on this vehicle." :
                       "The parts list is read from the game: build 1.0.2.1 only.");
            }
        }
        more = 0;  // shown above already
    }
    if (more)
        m.link("Parts for This Vehicle", g_moreParts, "Parts made for this model that its shop doesn't sell: from "
               "its police, taxi and special versions (light bars, bumpers, liveries...).")
            .val([more] { return countText(more); })
            .exp();
    m.link("Every Part in the Game", g_everyPart, "Every part the game has for this slot, from every vehicle. Parts "
           "made for other models may not show or may sit wrong. Search to narrow it.",
           [] { ui::get(g_everyPart).filter.clear(); })
        .exp();
}

void buildMoreParts(ui::Menu& m) {
    g_unnamedOnPage = 0;
    const Car& c = car(false);
    m.title = slotName(g_slot);
    if (!game::exists(c.v)) { m.info("Get in a vehicle", i18n::language()=="zh-CN" ? "这些配件属于你当前驾驶的车：先坐进一辆车再查看。" : "These parts belong to the vehicle you're driving: get in one first."); return; }
    if(riskySlot(g_slot))m.info("高风险 · 车轮结构","可能导致轮子消失或擦地。仅换轮毂请返回选择轮毂款式。");
    const std::vector<uint32_t>& parts = listed(g_slot);
    for (uint32_t item : modelParts(g_slot))
        if (std::find(parts.begin(), parts.end(), item) == parts.end())
            partRow(m, g_slot, item, true, "A part of one of this model's other versions. Put on with the game's own add routine.");
}

void buildEveryPart(ui::Menu& m) {
    g_unnamedOnPage = 0;
    const Car& c = car(false);
    m.title = slotName(g_slot);
    m.action("Search...", "Type part of a name (\"carbon\", \"stage\", \"drift\").", [] {
         ui::textInput(i18n::tr("Search parts:"), ui::get(g_everyPart).filter, [](const std::string& s) {
             ui::get(g_everyPart).filter = util::trim(s);
             ui::refresh();
         });
     })
        .val([] { return ui::get(g_everyPart).filter.empty() ? i18n::tr("(type)") : "\"" + ui::get(g_everyPart).filter + "\""; });
    if (!game::exists(c.v)) { m.info("Get in a vehicle", i18n::language()=="zh-CN" ? "这些配件属于你当前驾驶的车：先坐进一辆车再查看。" : "These parts belong to the vehicle you're driving: get in one first."); return; }
    readCatalog();
    if (g_catalogState < 0) { m.info("Catalog", "The game's mod item catalog is read from memory: build 1.0.2.1 only.", [] { return i18n::tr("unavailable"); }); return; }
    if (g_catalogState == 1) {
        m.info("Reading the game's catalog...", "Once, a moment the first time.",
               [] { return util::fmt("%zu%%", g_catalog.empty() ? size_t(0) : g_classifyAt * 100 / g_catalog.size()); });
        return;
    }
    const auto it = g_bySlot.find(g_slot);
    if (it == g_bySlot.end() || it->second.empty()) { m.info("No parts", "The game's catalog has no part for this slot."); return; }
    const std::string f = util::lower(m.filter);
    std::vector<std::pair<std::string, uint32_t>> rows;
    for (uint32_t item : it->second) {
        const std::string n = itemName(item);
        if (!f.empty() && util::lower(n).find(f) == std::string::npos && util::lower(rawName(item)).find(f)==std::string::npos) continue;
        rows.emplace_back(n, item);
    }
    std::sort(rows.begin(), rows.end());
    constexpr size_t kMax = 800;
    m.info("Parts", "In this slot, in the whole game (named ones first by name).", [n = rows.size()] { return util::fmt("%zu", n); });
    for (size_t i = 0; i < rows.size() && i < kMax; ++i)
        partRow(m, g_slot, rows[i].second, true, "A part from the game's catalog. Put on with the game's own add routine.");
    if (rows.size() > kMax) m.info("More", "Search to narrow the list.", [n = rows.size() - kMax] { return util::fmt("+%zu", n); });
}

// A group's slots: the car's own, or every slot of the group with Show Every Slot.
std::vector<uint32_t> groupSlots(int g) {
    std::vector<uint32_t> out;
    load();
    for (const SlotInfo& s : g_slots)
        if (groupOf(s.hash) == g && (hasSlot(s.hash) || g_everything)) out.push_back(s.hash);
    for (uint32_t s : g_car.slots)  // a slot the game lists that vehicle_parts.txt doesn't know: Advanced
        if (!g_slotIndex.count(s) && g == kAdvanced) out.push_back(s);
    // 0.14.2 (#146): Rims on every vehicle (the styles are the game's, not the car's list), at the top.
    if (g == kWheels) {
        out.erase(std::remove(out.begin(), out.end(), kRimsSlot), out.end());
        out.insert(out.begin(), kRimsSlot);
    }
    return out;
}

void slotLinks(ui::Menu& m, std::vector<uint32_t> slots) {
    // Slots with parts the game lists first (in the Mod Shop's order), the rest after them.
    auto first = [](uint32_t s) { return s == kRimsSlot || !listed(s).empty(); };
    auto rank=[&](uint32_t s){
        if(riskySlot(s))return 500;
        static constexpr uint32_t common[]={
            0x11AF89BAu,0x63E56DDFu,0xE7A4B1F5u,0x8D48FD33u,0x8CB81681u,0x659DA09Bu,0xA0E3AB7Fu,0x80116E55u,0x87C4912Bu,
            0x1324C9DAu,0x03BC4FB4u,0x3A25339Au,0xE6DE018Fu,0x7280F71Fu,0x3850B474u,
            0x5FBD8E4Du,0x90C4FF07u,0x40665BB5u,0x39D5E253u,0xAFF34718u,0x2709D15Cu,0x22102152u,0x892F1B11u,0x17937B6Au,
            0xFDB508CBu,0x805D8F10u,0x607F6345u,0x1E614435u,0x1EAD7C99u,0x253270ABu,0x74D5E091u,0x1466F110u,0x40C38113u};
        return (first(s)?0:200)+int(std::find(std::begin(common),std::end(common),s)-std::begin(common));
    };
    std::stable_sort(slots.begin(),slots.end(),[&](auto a,auto b){return rank(a)<rank(b);});
    for (uint32_t s : slots) {
        if(smart::zh() && rework::isPaint(s) && !listed(s).empty()){rework::colourLink(m,g_car.v,s);continue;}
        const int64_t cur = readSlot(g_car.v, s);
        const size_t n = listed(s).size();
        const std::string hint = localName(zhHints, s);
        std::string desc;
        if (i18n::language() == "zh-CN") {
            const std::string name = slotName(s);
            if (s == kRimsSlot) desc = hint.empty() ? "轮毂样式：改变轮毂造型，不直接改抓地。本车可选项见内页。" : hint;
            else if (s == 0x40665BB5u) {
                // plan: the Tire Grip row itself teaches the comparison when selected
                desc="公路、湿地、越野分别比较路面、雨水和土路造成的损失。数值越小，损失越少，并非百分比。";
            } else if (hasSlot(s)) desc = (hint.empty() ? (name + "：") : hint + " ") + util::fmt("本车列出 %zu 个配件，按当前安装值比较。", n);
            else desc = (hint.empty() ? (name + "：") : hint + " ") + "本车未列出此槽位：部分配件仍可通过跨版本方式尝试，可能不显示。";
            if (cur < 0) desc += " 未读到当前配置，暂时无法比较。";
        } else {
            desc = s == kRimsSlot ? i18n::tr("The game's rim styles that suit this vehicle.")
                   : hasSlot(s) ? util::fmt(i18n::tr("%zu parts listed for this vehicle.").c_str(), n)
                                : i18n::tr("This vehicle doesn't list this slot: parts may go on without showing.");
            if (!hint.empty()) desc = hint + " " + desc;
        }
        if(riskySlot(s))desc="可能导致车轮消失、擦地或影响操控。仅换造型请选轮毂款式。";
        m.link((riskySlot(s)?"高风险 · ":"")+slotName(s), g_slotPage, desc, [s] { g_slot = s; })
            .val([cur] { return cur > 0 ? itemName(uint32_t(cur)) : cur == 0 ? i18n::tr("None") : std::string(); });
        if (!hasSlot(s) && s != kRimsSlot) m.exp();
    }
}

void buildAllTypes(ui::Menu& m) {
    car(true);
    for(int i=0;i<kGroupCount;++i)if(!groupSlots(i).empty())
        m.link(kGroups[i],g_groupPage,"浏览本车配件。",[i]{g_group=i;});
    m.toggle("Show Every Slot",&g_everything,"同时显示本车未列出的槽位。",[]{ui::refresh();});
}
void buildGroup(ui::Menu& m) {
    const Car& c = car(true);
    m.title = kGroups[g_group];
    if (!game::exists(c.v)) { m.info("Get in a vehicle", "The Mod Shop shows the vehicle you're in."); return; }
    auto slots = groupSlots(g_group);
    if(g_group==0)slots.erase(std::remove_if(slots.begin(),slots.end(),[](uint32_t s){
        return s==0x46E7A30Fu||s==0x8A4A3454u;
    }),slots.end());
    if (slots.empty()) m.info("Nothing here", "This vehicle has no slot of this kind (Show Every Slot lists the ones it doesn't have).");

    slotLinks(m, slots);
}

void buildWheels(ui::Menu& m) {
    const Car& c = car(true);
    if (!game::exists(c.v)) { m.info("Get in a vehicle", "Rims, tires, sizes, camber and stance of the vehicle you're in."); return; }
    m.link("轮毂款式", rework::g_stanceRims, "游戏原生可用轮毂造型。");
    rework::sliders(m);
    // 只列游戏原生整套轮胎槽位（Tires / Tires Rear）。抓地力配方、胎面、胎壁只作为套件子件，不作为可选入口。
    std::vector<uint32_t> tyre;
    for (uint32_t s : {0x90C4FF07u, 0x113E14BBu}) if (hasSlot(s)) tyre.push_back(s);
    slotLinks(m, tyre);
    m.link("高级单件与车轮布局", wheelAdvanced, "按部位选具体配件。车轮布局可能使轮子消失或影响行驶。");
    m.toggle("Bulletproof Tires", &g_bulletproof, "Your vehicle's tires can't burst (any vehicle you get into while this is on).", [] {
        const Vehicle v = game::vehicle();
        if (!g_bulletproof && game::exists(v)) VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, TRUE);
    });
    m.action("Fix Tires", "Repairs every tire.", [] {
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) return util::notify("Get in a vehicle first");
        for (int t = 0; t < 8; ++t) VEHICLE::SET_VEHICLE_TYRE_FIXED(v, t);
        util::notify("Tires fixed");
    });
}

void buildAdvancedWheels(ui::Menu& m){
    const auto v=car(true).v;if(!game::exists(v))return;
    if(auto* stock=stockOf(v,false))for(auto slot:{kWheelsSlot,0xBCBDA116u}){
        auto it=stock->items.find(slot);
        if(it!=stock->items.end()&&readSlot(v,slot)!=int64_t(it->second))
            m.action("恢复原件 · "+slotName(slot),"尝试恢复本次会话最初记录的配件，不改变其他槽位。",[v,slot,id=it->second]{
                if(game::vehicle()==v&&game::exists(v)&&!smartsuite::hasPending(v))fit(v,slot,id,true);
            });
    }
    auto slots=groupSlots(kWheels);
    for(auto id:{0x90C4FF07u,0x40665BB5u,0x892F1B11u,0x17937B6Au})
        if(hasSlot(id))slots.erase(std::remove(slots.begin(),slots.end(),id),slots.end());
    for(const auto& d:rework::dials)for(auto id:{d.all,d.front,d.rear})
        if(hasSlot(id)&&std::find(slots.begin(),slots.end(),id)==slots.end())slots.push_back(id);
    slotLinks(m,slots);
    showGuide(m);
}
void buildArmour(ui::Menu& m) {
    if (!game::exists(game::vehicle())) {
        m.info("Get in a vehicle", "Armour goes on the vehicle you're in.");
        return;
    }
    armourRow(m, "Full Armour", {{kSlotWindows, kBulletproofGlass}, {kSlotTyreArmour, kBulletproofTyres},
                                  {kSlotBodyArmour, kBodyArmour[3]}}, [] {
        const Vehicle v = game::vehicle();
        if (game::exists(v)) protectTank(v, true);
    });
    armourRow(m, "Bulletproof Glass", {{kSlotWindows, kBulletproofGlass}});
    // 0.14.5 (#262): Tyre Armour, not Bulletproof Tires, which is Wheels & Tires' switch (0.11.1): that one keeps the
    // tyres of whatever you drive from bursting while it's on; this is a part that stays on this car (D-E-N-U's answer).
    armourRow(m, "Tyre Armour", {{kSlotTyreArmour, kBulletproofTyres}});
    armourRow(m, "Body Armour", {{kSlotBodyArmour, kBodyArmour[3]}});
    m.action("Protected Fuel Tank", "The fuel tank takes no damage and catches no fire (the game's own switches). "
             "Holds while this vehicle exists: set it again after a load or for a new car.", [] {
        const Vehicle v = needCar();
        if (!v.valid()) return;
        util::notify(protectTank(v, true) ? i18n::tr("Fuel tank protected").c_str() : i18n::tr("This game build doesn't have the fuel tank natives").c_str());
    }).exp();
    if (apiParts() && game::exists(game::vehicle())) {
        const Vehicle v = game::vehicle();
        m.action("Remove Armour", "试装：选中预览，A 确认卸下，再按 A 还原，B 放弃。", live::pick(v, "armour/remove",
            "移除装甲", [] { return live::List{{kSlotBodyArmour, 0, true, "卸下车身装甲"}, {kSlotTyreArmour, 0, true, "卸下轮胎装甲"}}; },
            [] { const Vehicle vv = game::vehicle(); if (game::exists(vv)) protectTank(vv, false); })).exp();
    } else m.action("Remove Armour", "Takes the body armour and tyre armour off and the fuel tank protection away.", [] {
        fitArmour("Remove Armour", {{kSlotBodyArmour, 0}, {kSlotTyreArmour, 0}});
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) return;
        protectTank(v, false);
        if (!apiParts()) {
            for (uint32_t part : kBodyArmour) nativeRemove(v, part);
            nativeRemove(v, kBulletproofTyres);
        }
    }).exp();
}

void buildForce(ui::Menu& m) {
    m.title = "跨槽位强制装配";
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info("不在车内", "先坐进一辆车。"); return; }
    m.info("用途", "把任意部件按游戏自己的槽位规则强制装到当前车上（例如本车没有的高位进气管/涉水喉）。只改当前车，不依赖原厂套件列表。");
    m.action("搜索部件…", "输入名称关键字（如 涉水喉、高位进气管、snorkel）。", [] {
        ui::textInput("搜索部件:", ui::get(g_forcePage).filter, [](const std::string& s) {
            ui::get(g_forcePage).filter = util::trim(s);
            ui::refresh();
        });
    }).val([] { return ui::get(g_forcePage).filter.empty() ? "(输入关键字)" : "\"" + ui::get(g_forcePage).filter + "\""; });
    const std::string f = util::trim(m.filter);
    if (f.empty()) { m.info("提示", "先搜索一个部件名称，随后在结果里按 A 强制安装。"); return; }
    auto rows = findParts(f, 120);
    m.info("结果", "找到 " + std::to_string(rows.size()) + " 个匹配部件；按 A 强制安装到当前车。");
    for (auto& r : rows) {
        uint32_t item = r.first;
        uint32_t slot = slotOf(item);
        if (!slot) continue;
        const std::string fkey = util::fmt("force/%08X", item);
        m.action(r.second + " · " + slotName(slot), "按游戏槽位 " + slotName(slot) + " 强制装配。选中试装，A 确认，再按 A 还原。", live::pick(v, fkey, r.second, [item, slot] {
            return live::List{{slot, item, true, "强制装配"}};
        })).val([item, fkey] { return live::trial.key == fkey ? std::string("试装中") : onCar(game::vehicle(), item) ? std::string("已在车上") : std::string(); });
    }
    if (rows.empty()) m.info("无匹配", "换个关键字再试。");
}

void buildPerformanceHub(ui::Menu& m) {
    m.title = "性能";
    if (!game::exists(game::vehicle())) { m.info("不在车内", "先坐进一辆车。"); return; }
    m.action("全车升级 · 保留车高", "把本车兼容的性能件升到最高，保留车高，可恢复原车。", [] { fullUpgradeImpl(); });
    m.link("动力、制动与操控单件", g_groupPage, "发动机、变速箱、制动、氮气、悬挂等性能件。", [] { g_group = 0; });
    m.link("车辆评分 / 性能面板", rework::g_statsPage, "五项原生指标与公路/越野 1000 分评级；在这里开关独特的载具改装页的性能面板（评分浮窗）、避让速度表/转速表、简洁模式与原生扫描按键。");
    m.link("动力限制与锁定", smartui::g_smart, "查看当前配置，设置动力/悬挂锁定。");
    if (vehicles::performancePage() >= 0)
        m.link("操控调校 · 表面抓地 · 动力", vehicles::performancePage(),
               "官方 0.15 的性能页：Handling Tuner（每车保存的重量/抓地/刹车/转向/手刹/齿比与预设）、"
               "Surface Grip（柏油/泥地/草地抓地）、引擎动力、极速、刹车、Max Performance、加速、急停。");
}
void buildWheelsHub(ui::Menu& m) {
    m.title = "车轮与轮胎";
    if (!game::exists(game::vehicle())) { m.info("不在车内", "先坐进一辆车。"); return; }
    m.link("轮毂款式", rework::g_stanceRims, "游戏原生可用轮毂造型。");
    m.link("整套轮胎", g_wheels, "只换游戏原生轮胎套件：全地形、越野、拉力、赛道等。");
    m.link("姿态与车轮", rework::g_stancePage, "车高、轮距、胎宽、倾角、偏距。");
    m.link("尺寸微调", rework::allDialsPage, "逐档调整轮毂尺寸、胎宽与车高。");
    m.link("高级单件与车轮布局", wheelAdvanced, "按部位选具体配件。车轮布局可能使轮子消失或影响行驶。");
    m.toggle("Bulletproof Tires", &g_bulletproof, "Your vehicle's tires can't burst (any vehicle you get into while this is on).", [] {
        const Vehicle v = game::vehicle();
        if (!g_bulletproof && game::exists(v)) VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, TRUE);
    });
    m.action("Fix Tires", "Repairs every tire.", [] {
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) return util::notify("Get in a vehicle first");
        for (int t = 0; t < 8; ++t) VEHICLE::SET_VEHICLE_TYRE_FIXED(v, t);
        util::notify("Tires fixed");
    });
    m.toggle("Show Every Slot", &g_everything, "Also the wheel and tire slots this vehicle doesn't list, and "
             "Every Part in the Game. These skip the shop's check, so some may not show.", [] { ui::refresh(); });
}
void buildAppearanceHub(ui::Menu& m) {
    m.title = "外观";
    if (!game::exists(game::vehicle())) { m.info("不在车内", "先坐进一辆车。"); return; }
    if (!groupSlots(1).empty()) m.link("车身外观", g_groupPage, "套件、保险杠、尾翼、侧裙与引擎盖。", [] { g_group = 1; });
    m.link("灯光配件", g_groupPage, "前大灯、轮圈灯、车顶灯等。", [] { g_group = 4; });
    m.link("警用与应急", g_groupPage, "警灯、警笛、服务标识。", [] { g_group = 6; });
    m.link("车牌", g_groupPage, "车牌样式与号码。", [] { g_group = 7; });
    m.link("全部配件类型", g_allTypesPage, "按游戏分组浏览本车所有槽位。");
}
void buildPaintInteriorHub(ui::Menu& m) {
    m.title = "涂装与内饰";
    if (!game::exists(game::vehicle())) { m.info("不在车内", "先坐进一辆车。"); return; }
    rework::cleanupLink(m);
    m.link("车漆与涂装", rework::g_paintPage, "车漆、材质、条纹与贴花。");
    m.link("内饰与车窗", g_groupPage, "内饰、座椅、方向盘与车窗贴膜。", [] { g_group = 5; });
}
void buildPresetHub(ui::Menu& m) {
    m.title = "预设与赛事";
    if (!game::exists(game::vehicle())) { m.info("不在车内", "先坐进一辆车。"); return; }
    car(true);
    if(hasSlot(0x46E7A30Fu)||g_everything)slotLinks(m,{0x46E7A30Fu});
    if(hasSlot(0x8A4A3454u)||g_everything)slotLinks(m,{0x8A4A3454u});
    m.link("经典风格预设", rework::g_stylePage, "复古老爷车、日系、低姿态、黑武士、拉力等经典搭配。");
    m.link("赛事整车预设", smartui::coursePage, "以具体赛事为主、其他路况兜底。", [] { smartui::courseGroup = 0; smartui::courseScope = smartui::twoScope = smartui::bikeScope = 0; });
    m.link("随机改装", rework::g_randomPage, "随机配色、姿态、轮毂或整车。");
}
#include "shop_factory.inl"
void buildOtherHub(ui::Menu& m) {
    m.title = "其他";
    m.link("进入真实改装店", g_shopPage, "选择游戏内真实改装店，送到店服务区并确认原生菜单。");
    m.link("跨槽位强制装配", g_forcePage, "按游戏槽位强制装任意部件，例如本车没有的涉水喉。");
    m.link("全车装甲", g_armour, "防弹玻璃、轮胎装甲、车身装甲、油箱保护。");
    m.action("恢复原车", "恢复本次会话记录的原始配件。", [] { backToStock(); });
    m.link("恢复原厂设置",factory::page,"游戏原生版本与撤销。");
    m.link("我的方案与撤销", smartui::g_plansPage, "保存的配置方案与撤销。");
    m.toggle("显示所有槽位（高级）", &g_everything, "显示本车未列出的槽位；可能不受原厂限制。", [] { ui::refresh(); }).exp();
}
namespace rework { void reroll(int kind); }
void buildRoot(ui::Menu& m) {
    load();
    const Car& c = car(true);
    if (!game::exists(c.v)) {
        m.info("Get in a vehicle", "The Mod Shop changes the vehicle you're in: get in one to see its slots and parts.");
        return;
    }
    if (g_missing) m.info("vehicle_parts.txt is missing", "Copy Kerosene's whole data folder into mods\\Kerosene (not only Kerosene.asi).");
    m.info(carName(), c.readable ? util::fmt("%zu slots read from the game.", c.slots.size()) : "The parts list is read from the game: build 1.0.2.1 only.");
    m.link("随机改装", rework::g_randomPage, "全部外观、全套涂装、条纹、材质、轮毂与姿态。");
    rework::cleanupLink(m);
    m.link("车轮与姿态滑块",rework::allDialsPage,"左右试装轮毂、胎宽、车高、轮距、倾角和偏距，可前后分调。");
    m.link("车漆调色滑块",rework::g_paintColourPick,"调整红绿蓝分量，匹配最接近的游戏原生漆色。");
    m.action("全车升级 · 含氮气","升级兼容性能件，优先氮气，保留车高。",[]{fullUpgradeImpl();});
    m.link("车辆评分",rework::g_statsPage,"查看本车评分与扫描选项。");
    m.link("进入真实改装店",g_shopPage,"前往游戏原生改装店。");
    m.link("性能", g_perfHub, "发动机、变速箱、制动、悬挂、转向、综合调校、性能件、评分。");
    m.link("车轮与轮胎", g_wheelsHub, "轮毂、整套轮胎（全地形/越野等）、车高、胎宽、倾角。");
    m.link("外观", g_appearanceHub, "车身套件、灯光、警用、车牌、全部配件类型。");
    m.link("涂装与内饰", g_paintHub, "车漆、贴花、内饰、座椅、车窗贴膜。");
    m.link("预设与赛事", g_presetHub, "经典风格预设、赛事整车预设、随机改装。");
    m.action("随机车漆", "随机漆色、材质和适量贴花。A 再抽，下移确认，B 放弃。", [] { rework::reroll(1); });
    m.action("随机姿态", "随机车高、轮距、胎宽与倾角。A 再抽，下移确认，B 放弃。", [] { rework::reroll(2); });
    m.link("恢复原厂设置",factory::page,"选择原生版本，或撤销上一次恢复。");
    m.link("其他", g_otherHub, "进入真实改装店、跨槽位强制装配、装甲、恢复原车、方案。");
    showGuide(m);
}
}  // namespace

int shopPage() { buildMenu(); return g_shopPage; }
int statsPage() { buildMenu(); return rework::g_statsPage; }
bool ratingHudOn() { return rework::ratingHudOnImpl(); }
void fullUpgrade() { fullUpgradeImpl(); }
int randomPage() { buildMenu(); return rework::g_randomPage; }
void randomPaint() { rework::reroll(1); }
void randomStance() { rework::reroll(2); }
void drawRatingHud(bool tachometer) { rework::drawRatingHudImpl(tachometer); }

// ---- shared ---------------------------------------------------------------------------------------------------------
namespace {namespace rework {int paintRawPage(){return g_groupPage;}void pickRawPaint(){g_group=3;}}}
void endLive(bool leave){if(leave)live::leave();else if(!live::trial.pinned())live::cancel();}
bool liveChoice(const ui::Item& it){return live::action(&it)!=nullptr;}
std::string slotName(uint32_t slot) {
    load();
    if(smart::zh())if(auto label=rework::companionName(slot))return label;
    if(auto zh=localName(zhSlots,slot); !zh.empty()) return zh;
    const auto it = g_slotIndex.find(slot);
    return it == g_slotIndex.end() ? util::fmt(i18n::tr("Slot %08X").c_str(), slot) : i18n::tr(g_slots[it->second].name);
}

std::string partName(uint32_t item) {
    load();
    if (auto zh=localName(zhParts,item); !zh.empty()) return zh;
    const auto it = g_parts.find(item);
    return it == g_parts.end() ? util::fmt(i18n::tr("Part %08X").c_str(), item) : it->second;
}

// Spawn by Hash (0.12.0): a part by its item hash. The slot is the game's own answer (kItemSlot), so any part works,
// named or not; 0 when the game says it's no mod part (or the native is missing off build 1.0.2.1).
uint32_t slotOf(uint32_t item) {
    if (!item || !game::nativeOk(kItemSlot)) return 0;
    return vh::invoke<uint32_t>(kItemSlot, uint64_t(item));
}
bool named(uint32_t item) {
    load();
    return g_parts.count(item) > 0;
}
int fitByHash(uint32_t item) {
    const uint32_t slot = slotOf(item);
    if (!slot) return 0;
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return -1;
    if(stillFitting(v))return -1;
    if(riskySlot(slot)){manualFit(v,slot,item,true);return 0;}
    fit(v, slot, item, true);  // the game's own add first: a part this car's kit doesn't list goes on too
    return 1;
}
std::vector<std::pair<uint32_t, std::string>> findParts(const std::string& text, size_t most) {
    load();
    std::vector<std::pair<uint32_t, std::string>> out;
    std::vector<std::string> words;
    for (const std::string& w : util::split(util::lower(util::trim(text)), ' ')) if (!w.empty()) words.push_back(w);
    if (words.empty()) return out;
    for (const auto& [item, name] : g_parts) {
        const std::string l = util::lower(name+" "+partName(item));
        bool all = true;
        for (const std::string& w : words) if (l.find(w) == std::string::npos) { all = false; break; }
        if (all) out.emplace_back(item, partName(item));
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    if (out.size() > most) out.resize(most);
    return out;
}

const std::vector<Kit> kNoKits;
const std::vector<Kit>& kitsOf(const std::string& model) {
    load();
    const auto it = g_kits.find(util::lower(model));
    return it == g_kits.end() ? kNoKits : it->second;
}

std::vector<uint32_t> knownSlots() {
    load();
    std::vector<uint32_t> out;
    for (const SlotInfo& s : g_slots) out.push_back(s.hash);
    return out;
}

// 0.14.2 (#363): an empty or unknown read is checked against the car's whole part list (ViceHook's getVehicleParts):
// a part the fit native refuses reads 00000000 in its slot and is still on the car.
int64_t readSlot(const Vehicle& v, uint32_t slot) {
    uint32_t item = 0;
    int64_t got = -1;
    if (const vmods::Info* in = infoOf(v))
        if (vmods::slot(*in, slot, &item)) got = item;
    if (got < 0 && game::nativeOk(kGetSlot)) {
        const uint32_t r = vh::invoke<uint32_t>(kGetSlot, v, uint64_t(slot));
        got = r == slot ? -1 : int64_t(r);
    }
    if (got <= 0 && apiParts())
        if (const uint32_t listedPart = listedOnCar(v, slot)) return listedPart;
    return got;
}

void forgetCar() {
    g_info = InfoCache{};
    forgetNowParts();
}

void beginBatch(const std::string& what) { g_batches.push_back({g_openBatch = g_nextBatch++, what, 0, 0, 0}); }
void endBatch() {
    for (size_t i = 0; i < g_batches.size(); ++i)
        if (g_batches[i].id == g_openBatch && g_batches[i].total == 0) g_batches.erase(g_batches.begin() + long(i));
    g_openBatch = 0;
}

void fit(const Vehicle& v, uint32_t slot, uint32_t item, bool anyPart) {
    if (!game::exists(v)||(!g_openBatch&&stillFitting(v))) return;
    const int64_t cur = readSlot(v, slot);
    if (cur == int64_t(item)) return;
    rememberStock(v, slot, cur);
    bool added = false, callOk = false;
    const char* how = "removed";
    if (apiParts()) {
        // 0.14.2 (#363): ViceHook's add replaces the part in its slot and takes the ones the fit native refuses, so
        // nothing is taken off first (a part that didn't go on left the slot empty) and nothing piles up.
        if (item) {
            added = api().add(v, item) != FALSE;
            callOk = added; if(item) noteAccepted(v, item);
            how = added ? "ViceHook's add" : "fit native";
            if (!added) nativeFit(v, item);
        } else if (cur > 0 && !api().remove(v, uint32_t(cur))) {
            nativeRemove(v, uint32_t(cur));
        }
        forgetNowParts();
    } else {
        if (cur > 0) nativeRemove(v, uint32_t(cur));
        if (item) {
            if (anyPart) added = gameAdd(v, item);
            if (!added) nativeFit(v, item);
            callOk = added; if(item) noteAccepted(v, item);
            how = added ? "the game's add" : "fit native";
        }
    }
    rework::invalidateLiveRating();  // 部件改了：上一次面板捕获不再代表这辆车
    util::log("mod shop: %s %s: %08llX -> %08X (%s)", slotName(slot).c_str(), item ? partName(item).c_str() : "off",
              (unsigned long long)(cur < 0 ? 0 : cur), item, how);
    // A newer part for the same slot replaces the one still waiting for its check (quick presses on a slot page).
    for (size_t i = 0; i < g_pending.size();) {
        if (g_pending[i].v == v && g_pending[i].slot == slot && !g_pending[i].batch) g_pending.erase(g_pending.begin() + long(i));
        else ++i;
    }
    g_pending.push_back({v, slot, item, util::now() + 0.4, added || !item, g_openBatch, callOk || !item});
    for (Batch& b : g_batches) if (b.id == g_openBatch) ++b.total;
    if (g_cur.v == v && g_cur.slot == slot) g_cur.at = 0;  // the page reads it again
}

int buildMenu() {
    if (g_root >= 0) return g_root;
    g_root = ui::create("独特的载具改装", "vehicle_shop");
    guidePage=ui::create("改装效果与选件指南","vehicle_shop");
    ui::get(guidePage).rebuild=buildGuide;
    g_groupPage = ui::create("Mod Shop", "vehicle_shop");
    g_slotPage = ui::create("Slot", "vehicle_shop");
    g_moreParts = ui::create("Parts for This Vehicle", "vehicle_shop");
    g_everyPart = ui::create("Every Part in the Game", "vehicle_shop");
    wheelWarning=ui::create("车轮结构风险","vehicle_wheels");
    ui::get(wheelWarning).rebuild=riskPage;
    wheelAdvanced=ui::create("高级车轮单件","vehicle_wheels");
    ui::get(wheelAdvanced).rebuild=buildAdvancedWheels;
    ui::get(wheelAdvanced).remember=false;
    g_wheels = ui::create("Wheels & Tires", "vehicle_wheels");
    // 0.14.5 (#262): "Vehicle Armour", not "Armour", which other languages translate as the body armour a player wears
    g_armour = ui::create("Vehicle Armour", "vehicle_shop");
    ui::get(g_armour).rebuild = buildArmour;
    for (int id : {g_root, g_groupPage, g_slotPage, g_moreParts, g_everyPart}) ui::get(id).remember = false;
    ui::get(g_wheels).rememberAs = "vehicle_shop";
    ui::get(g_root).rebuild = buildRoot;
    ui::get(g_groupPage).rebuild = buildGroup;
    ui::get(g_slotPage).rebuild = buildSlot;
    ui::get(g_moreParts).rebuild = buildMoreParts;
    ui::get(g_everyPart).rebuild = buildEveryPart;
    g_forcePage = ui::create("跨槽位强制装配", "vehicle_shop"); ui::get(g_forcePage).rebuild = buildForce; ui::get(g_forcePage).remember = false;
    g_shopPage = ui::create("进入真实改装店", "vehicle_shop"); ui::get(g_shopPage).rebuild = buildShop; ui::get(g_shopPage).remember = false;
    g_perfHub = ui::create("性能", "vehicle_shop"); ui::get(g_perfHub).rebuild = buildPerformanceHub;
    g_wheelsHub = ui::create("车轮与轮胎", "vehicle_shop"); ui::get(g_wheelsHub).rebuild = buildWheelsHub;
    g_appearanceHub = ui::create("外观", "vehicle_shop"); ui::get(g_appearanceHub).rebuild = buildAppearanceHub;
    g_paintHub = ui::create("涂装与内饰", "vehicle_shop"); ui::get(g_paintHub).rebuild = buildPaintInteriorHub;
    g_presetHub = ui::create("预设与赛事", "vehicle_shop"); ui::get(g_presetHub).rebuild = buildPresetHub;
    factory::page=ui::create("恢复原厂设置","vehicle_shop");
    ui::get(factory::page).remember=false;
    ui::get(factory::page).rebuild=factory::build;
    g_allTypesPage=ui::create("全部配件类型","vehicle_shop");
    ui::get(g_allTypesPage).rebuild=buildAllTypes;
    ui::get(g_allTypesPage).remember=false;
    g_otherHub = ui::create("其他", "vehicle_shop"); ui::get(g_otherHub).rebuild = buildOtherHub;
    for(int id:{g_perfHub,g_wheelsHub,g_appearanceHub,g_paintHub,g_presetHub,g_otherHub}) ui::get(id).remember=false;
    ui::get(g_wheels).rebuild = buildWheels;
    smartui::createPages();
    rework::createPages();
    if (rework::g_statsPage < 0) {
        rework::g_statsPage = ui::create("车辆评分", "vehicle_shop");
        ui::get(rework::g_statsPage).rebuild = rework::buildStats;
        ui::get(rework::g_statsPage).remember = false;
    }
    return g_root;
}

int wheelsMenu() {
    buildMenu();
    return g_wheelsHub;  // Vehicle > Wheels & Tires and Mod Shop > Wheels & Tires share one hub
}

void tick(double now) {
    factory::tick(now);
    smart::g_showDetail = ui::settings.compareDetail;
    static bool s_reworkInit = false;
    if (!s_reworkInit) { s_reworkInit = true; rework::migrateLocksOnce(); }
    static Vehicle s_lastReworkCar{};
    const auto vv=game::vehicle();
    const bool changed=vv!=s_lastReworkCar;
    if(changed){s_lastReworkCar=vv;rework::clearColourCache();}
    static bool waiting=false;
    rework::ratingCaptureTick();   // 评分浮窗 A1：捕获游戏原生评级面板的当前评分（只读）
    rework::ratingEligibilityTick();
    rework::sparkTick(now);
    shopTick(now);
    smartsuite::tickExtra();
    smartsuite::verifyTick(now);
    smartui::onVehicleChanged(vv);
    const bool pending=game::exists(vv)&&smartsuite::hasPending(vv);
    if((changed || (waiting&&!pending))&&ui::isOpen()){
        const auto page=ui::currentMenu();
        if(page==smartui::coursePage||page==g_wheels||page==wheelAdvanced||page==rework::allDialsPage||page==rework::quickPage||page==g_slotPage || page==g_groupPage || page==rework::g_paintPage ||
           page==rework::g_paintCurrent || page==rework::g_stanceAxle || page==rework::g_paintColourPick ||
           page==rework::patternPage || page==rework::g_paintDecal || page==rework::g_paintPresets || page==rework::g_paintFinish || page==rework::g_stancePage || page==rework::g_paintCustom || page==rework::g_stanceRims)ui::refresh();
    }
    waiting=pending;
    live::tick(now);
    if (g_catalogState == 1) {  // the catalog by the game's slot native, a thousand a frame
        for (int k = 0; k < 1000 && g_classifyAt < g_catalog.size(); ++k, ++g_classifyAt) {
            const uint32_t h = g_catalog[g_classifyAt].hash;
            const uint32_t s = vh::invoke<uint32_t>(kItemSlot, uint64_t(h));
            if (s && s != h) g_bySlot[s].push_back(h);
        }
        if (g_classifyAt >= g_catalog.size()) {
            g_catalogState = 2;
            util::log("mod shop: catalog read by the slot native: %zu slots", g_bySlot.size());
            if (ui::isOpen() && ui::currentMenu() == g_everyPart) ui::refresh();
        }
    }
    bool reread = false;  // the car's part list read again once a frame for the checks due (it changed since)
    for (size_t i = 0; i < g_pending.size();) {
        Pending& p = g_pending[i];
        if (now < p.at) { ++i; continue; }
        if (!reread) { reread = true; forgetNowParts(); }
        if (!game::exists(p.v)) {
            finish(p.batch, false);
            g_pending.erase(g_pending.begin() + long(i));
            continue;
        }
        const int64_t got = readSlot(p.v, p.slot);
        // 成功证据只认槽位读数或 ViceHook 的整车部件列表；安装调用返回成功但零件尚未进列表时继续等。
        const bool took = p.item ? got == int64_t(p.item) || onCar(p.v, p.item) || kitInstalled(p.v,p.slot,p.item,got) : got == 0;
        // The native refused it: the game's add, once. Not with ViceHook's part calls (their add already ran), nor in
        // Random Look (that add puts the part on beside the one there: quick presses piled tires and lift kits up).
        if (!took && p.item && !p.added && !apiParts() && !batchNoForce(p.batch) && gameAdd(p.v, p.item)) {
            util::log("mod shop: %s: %08X wasn't taken by the fit native (the slot holds %08llX): the game's add instead",
                      slotName(p.slot).c_str(), p.item, (unsigned long long)got);
            p.added = true;
            p.at = now + 0.4;
            ++i;
            continue;
        }
        if (!took) {
            util::log("mod shop: %s: %s (%08X) didn't show in its slot (it holds %08llX)", slotName(p.slot).c_str(),
                      partName(p.item).c_str(), p.item, (unsigned long long)got);
            if (!p.batch && !g_saidRefused) {
                g_saidRefused = true;  // once a session: the log has every one
                util::notify("The game didn't take %s on this vehicle (some parts and vehicles can't be changed)", partName(p.item).c_str());
            }
        }
        finish(p.batch, took);
        g_pending.erase(g_pending.begin() + long(i));
        if (ui::isOpen()) g_cur.at = 0;
    }
    for (size_t i = 0; i < g_stockChecks.size();) {
        const StockCheck c = g_stockChecks[i];
        if (now < c.at) { ++i; continue; }
        g_stockChecks.erase(g_stockChecks.begin() + long(i));
        forgetNowParts();
        const NowParts& n = nowParts(c.v);
        if (!n.ok) continue;
        auto has = [&n](uint32_t id) { return std::find(n.ids.begin(), n.ids.end(), id) != n.ids.end(); };
        int stillOn = 0, stillOff = 0;
        for (uint32_t id : c.want.off)
            if (has(id)) { ++stillOn; util::log("mod shop: Back to Stock: %s (%08X) is still on", partName(id).c_str(), id); }
        for (uint32_t id : c.want.on)
            if (!has(id)) { ++stillOff; util::log("mod shop: Back to Stock: %s (%08X) didn't go back on", partName(id).c_str(), id); }
        const int total = int(c.want.off.size() + c.want.on.size());
        util::log("mod shop: Back to Stock: %d of %d changes in place", total - stillOn - stillOff, total);
        util::notify(i18n::tr("Back to Stock: %d of %d parts back as they were").c_str(), total - stillOn - stillOff, total);
        if (ui::isOpen()) g_cur.at = 0;
    }
    // The upstream shop maintains the shared tire protection switch.
}

}  // namespace vshop
