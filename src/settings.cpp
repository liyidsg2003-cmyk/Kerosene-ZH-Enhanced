// Kerosene - Menu settings, diagnostics, about. Settings live in Kerosene\settings.ini.
//
// Translations (0.10.0): Settings > Language, by xuanwoa (github.com/xuanwoa, pull request #15).
#include "kerosene.h"
#include "drivetrain.h"
#include "surface_grip.h"
#include "vhx.h"
#include "workshop.h"

#include <ctime>

namespace drive {int shortcutControls();}
namespace spooner {int shortcutControls();}
extern bool g_unloaded;  // main.cpp

namespace settingsm {
namespace {
std::wstring path() { return util::dataDir() + L"settings.ini"; }
int g_waiting = -1;  // the hotkey waiting for a key press (Settings > Hotkeys), or -1
int g_languageChoice = 0;

// Read the last maxBytes of a log file without failing if another module has it open for writing.
std::string readLogTail(const std::wstring& filePath, size_t maxBytes, bool* found) {
    if (found) *found = false;
#if defined(_WIN32) && defined(_MSC_VER)
    HANDLE h = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    if (found) *found = true;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0) {
        CloseHandle(h);
        return {};
    }
    const uint64_t total = static_cast<uint64_t>(sz.QuadPart);
    const bool truncated = total > maxBytes;
    const uint64_t toRead = truncated ? maxBytes : total;
    if (truncated) {
        LARGE_INTEGER off{};
        off.QuadPart = static_cast<LONGLONG>(total - toRead);
        SetFilePointerEx(h, off, nullptr, FILE_BEGIN);
    }
    std::string buf(static_cast<size_t>(toRead), '\0');
    DWORD got = 0;
    if (!ReadFile(h, &buf[0], static_cast<DWORD>(toRead), &got, nullptr)) {
        CloseHandle(h);
        return {};
    }
    CloseHandle(h);
    buf.resize(got);
    if (truncated) {
        const size_t nl = buf.find('\n');
        if (nl != std::string::npos && nl + 1 < buf.size()) buf.erase(0, nl + 1);
        return util::fmt("... (truncated: showing last %zu KB of %llu KB)\n", buf.size() / 1024,
                         static_cast<unsigned long long>(total / 1024)) + buf;
    }
    return buf;
#else
    FILE* f = _wfopen(filePath.c_str(), L"rb");
    if (!f) return {};
    if (found) *found = true;
    fseek(f, 0, SEEK_END);
    const long total = ftell(f);
    if (total <= 0) {
        fclose(f);
        return {};
    }
    const bool truncated = static_cast<size_t>(total) > maxBytes;
    const size_t toRead = truncated ? maxBytes : static_cast<size_t>(total);
    if (truncated) fseek(f, total - static_cast<long>(toRead), SEEK_SET);
    else fseek(f, 0, SEEK_SET);
    std::string buf(toRead, '\0');
    buf.resize(fread(&buf[0], 1, toRead, f));
    fclose(f);
    return buf;
#endif
}

// Resolve the active Windows Desktop (via dynamic SHGetKnownFolderPath so we need no static shell32/ole32 link),
// falling back to %USERPROFILE%\Desktop, %OneDrive%\Desktop, or mods\Kerosene\.
std::wstring diagnosticExportDir(bool* isDesktop) {
    if (isDesktop) *isDesktop = false;
#if defined(_WIN32) && defined(_MSC_VER)
    auto dirExists = [](const std::wstring& d) {
        const DWORD a = GetFileAttributesW(d.c_str());
        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
    };
    struct RawGuid { uint32_t d1; uint16_t d2, d3; uint8_t d4[8]; };
    static const RawGuid kFolderDesktop = {0xB4BFCC3Au, 0xDB2Cu, 0x424Cu, {0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}};
    using GetKnownFn = long(WINAPI*)(const RawGuid*, DWORD, HANDLE, wchar_t**);
    using FreeFn = void(WINAPI*)(void*);
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    HMODULE ole = LoadLibraryW(L"ole32.dll");
    if (sh && ole) {
        auto getKnown = reinterpret_cast<GetKnownFn>(reinterpret_cast<void*>(GetProcAddress(sh, "SHGetKnownFolderPath")));
        auto freeMem = reinterpret_cast<FreeFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoTaskMemFree")));
        if (getKnown && freeMem) {
            wchar_t* raw = nullptr;
            if (getKnown(&kFolderDesktop, 0, nullptr, &raw) >= 0 && raw && *raw) {
                std::wstring d(raw);
                freeMem(raw);
                while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
                if (dirExists(d)) {
                    FreeLibrary(ole);
                    FreeLibrary(sh);
                    if (isDesktop) *isDesktop = true;
                    return d + L"\\";
                }
            } else if (raw) {
                freeMem(raw);
            }
        }
    }
    if (ole) FreeLibrary(ole);
    if (sh) FreeLibrary(sh);
    wchar_t buf[2048] = {};
    for (const wchar_t* env : {L"USERPROFILE", L"OneDrive"}) {
        const DWORD n = GetEnvironmentVariableW(env, buf, 2047);
        if (n > 0 && n < 2047) {
            std::wstring d(buf, n);
            while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
            d += L"\\Desktop";
            if (dirExists(d)) {
                if (isDesktop) *isDesktop = true;
                return d + L"\\";
            }
        }
    }
#endif
    return util::dataDir();
}

void exportDiagnosticLog() {
    if (!jobs::post("Export Diagnostic Log", [] {
            std::time_t now = std::time(nullptr);
            std::tm tm{};
#ifdef _WIN32
            localtime_s(&tm, &now);
#else
            localtime_r(&now, &tm);
#endif
            char stamp[32] = {};
            std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
            char iso[32] = {};
            std::strftime(iso, sizeof(iso), "%Y-%m-%d %H:%M:%S", &tm);

            const uint32_t gv = getGameVersion();
            const uint32_t vh = getHookVersion();
            const std::wstring mods = util::moduleDir();
            const std::wstring data = util::dataDir();
            const std::wstring tools = data + L"tools\\";
            for (int i = 0; i < 50 && vpreview::gameFolder().empty() && vpreview::gameFolderLooking(); ++i) WAIT(100);  // at most 5 s
            const std::wstring game = vpreview::gameFolder();

            std::string report;
            report.reserve(32768);
            report += "=== Kerosene Diagnostic Report ===\n";
            report += util::fmt("Generated:    %s\n", iso);
            report += util::fmt("Kerosene:     v%s (Addon API %u.%u)\n", KEROSENE_VERSION_STRING,
                                KEROSENE_ADDON_ABI_MAJOR, KEROSENE_ADDON_ABI_MINOR);
            report += util::fmt("Game Build:   %u (%s)\n", gv, gv == KEROSENE_GAME_BUILD ? KEROSENE_GAME_BUILD_STR " OK" : "untested");
            report += util::fmt("ViceHook:     %u.%u.%u\n", (vh >> 16) & 0xFF, (vh >> 8) & 0xFF, vh & 0xFF);
            report += util::fmt("Layer:        %s\n", ui::layerName());
            report += util::fmt("Wine/Proton:  %s (Gamescope: %s)\n", wine::detected() ? "yes" : "no",
                                wine::gamescope() ? "yes" : "no");
            report += util::fmt("One Copy:     %s\n", instance::status().c_str());
            report += util::fmt("Spawning:     %s\n", vspawn::status().c_str());
            report += "\n=== ViceHook Features ===\n";
            report += vhx::report();
            report += "\n=== Paths ===\n";
            report += "Mods:         " + util::toUtf8(mods) + "\n";
            report += "Data:         " + util::toUtf8(data) + "\n";
            report += "Tools:        " + util::toUtf8(tools) + "\n";
            report += "Game:         " + (game.empty() ? std::string("(not detected)") : util::toUtf8(game)) + "\n";
            report += "\n=== Addons ===\n";
            report += addons::diagnosticSummary();
            report += "\n=== Workshop ===\n";
            report += workshop::diagnosticSummary();

            auto parentOf = [](std::wstring d) {
                while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
                const size_t s = d.find_last_of(L"\\/");
                return s == std::wstring::npos ? std::wstring() : d.substr(0, s + 1);
            };
            const std::wstring parent = parentOf(mods);
            constexpr size_t kTailBytes = 256u * 1024u;
            const std::pair<const char*, std::wstring> logs[] = {
                {"ViceHook.log", mods + L"ViceHook.log"},
                {"ViceHook.log (parent)", parent.empty() ? L"" : parent + L"ViceHook.log"},
                {"vise.log", mods + L"vise.log"},
                {"vise.log (parent)", parent.empty() ? L"" : parent + L"vise.log"},
            };
            bool anyLog = false;
            for (const auto& [label, logPath] : logs) {
                if (logPath.empty()) continue;
                bool found = false;
                std::string tail = readLogTail(logPath, kTailBytes, &found);
                if (!found) continue;
                anyLog = true;
                report += util::fmt("\n=== %s (%s) ===\n", label, util::toUtf8(logPath).c_str());
                report += tail;
                if (!report.empty() && report.back() != '\n') report += '\n';
            }
            if (!anyLog) report += "\n=== Logs ===\n  (no ViceHook.log or vise.log found next to Kerosene.asi)\n";

            bool onDesktop = false;
            const std::wstring outDir = diagnosticExportDir(&onDesktop);
            auto tryWriteIn = [&](const std::wstring& dir, std::string* savedName, std::wstring* savedPath) {
                std::string name = util::fmt("Kerosene-Diagnostic-%s.txt", stamp);
                std::wstring p = dir + util::toWide(name);
                for (int seq = 2; util::fileExists(p) && seq < 100; ++seq) {
                    name = util::fmt("Kerosene-Diagnostic-%s-%d.txt", stamp, seq);
                    p = dir + util::toWide(name);
                }
                if (!util::writeFile(p, report)) return false;
                *savedName = std::move(name);
                *savedPath = std::move(p);
                return true;
            };
            std::string fileName;
            std::wstring outPath;
            bool ok = tryWriteIn(outDir, &fileName, &outPath);
            if (!ok && onDesktop) {
                onDesktop = false;
                ok = tryWriteIn(util::dataDir(), &fileName, &outPath);
            }
            if (ok) {
                util::log("diagnostic report exported to %s", util::toUtf8(outPath).c_str());
                util::toast(onDesktop ? "Diagnostic log saved to Desktop: %s" : "Diagnostic log saved to Kerosene folder: %s",
                            fileName.c_str());
            } else {
                util::notify("Couldn't export diagnostic log (ViceHook.log)");
            }
        })) {
        util::notify("Couldn't queue diagnostic log export (worker busy)");
    }
}

// Diagnostics > ViceHook Features (0.15.0): what the newer ViceHook calls (vhx.h) give Kerosene here, what's off first, with
// why. Built when it's opened.
void buildVhxPage(ui::Menu& m) {
    using vhx::Feature;
    using vhx::State;
    std::vector<Feature> order;
    for (State s : {State::OldViceHook, State::NotThisGame, State::Ready})
        for (int i = 0; i < int(Feature::Count); ++i)
            if (vhx::state(Feature(i)) == s) order.push_back(Feature(i));

    // What to do comes first. One update fixes every row an older ViceHook turns off: the newest version any of them needs.
    std::string what = "Everything Kerosene uses from ViceHook is ready.";
    const State worst = vhx::state(order.front());
    if (worst == State::OldViceHook) {
        Feature most = order.front();
        for (Feature f : order)
            if (vhx::state(f) == State::OldViceHook && vhx::needs(f) > vhx::needs(most)) most = f;
        what = i18n::tr("Some features are off.") + " " + vhx::why(most);
    } else if (worst == State::NotThisGame) {
        what = "ViceHook can't do some things in this game version yet. Nothing is wrong with your files.";
    }
    m.info("Ready to Use", what, [] { return util::fmt("%d of %d", vhx::readyCount(), int(Feature::Count)); });
    for (Feature f : order) {
        const State s = vhx::state(f);
        m.info(vhx::name(f), s == State::Ready ? "Your ViceHook.dll has this." : vhx::why(f),
               [s] { return i18n::tr(s == State::Ready ? "ready" : "off"); });
    }
}

struct NativeCheck { const char* feature; const char* name; uint64_t id; };
// The natives each feature group stands on, checked with nativeExists in the running game.
const NativeCheck kChecks[] = {
    {"Spawner", "spawnVehicle (ViceHook)", 0},
    {"Spawner", "IS_MODEL_A_VEHICLE", 0xD21824F5CAB09D98ull},
    {"Spawner", "SET_PED_INTO_VEHICLE", 0x61E3F9C208A4F29Dull},
    {"Spawner", "DELETE_VEHICLE", 0x73B58F071DF56F62ull},
    {"Vehicle", "SET_VEHICLE_FIXED", 0x562E51A9867EED7Dull},
    {"Vehicle", "SET_VEHICLE_CHEAT_POWER_INCREASE", 0xAD41E5E73182066Bull},
    {"Vehicle", "MODIFY_VEHICLE_TOP_SPEED", 0x8B353295CA526C73ull},
    {"Vehicle", "GET_ENTITY_SPEED (speedometer)", 0x5ACC207E04945AEFull},
    {"Model", "SET_PLAYER_MODEL", 0x895CEAF912BFC7FFull},
    {"Model", "IS_MODEL_A_PED", 0x292E82253C0F6216ull},
    {"Story", "_CREATE_PERSISTENT_CHARACTER", 0x9A7C26AEB0891C98ull},
    {"NPC", "GET_PED_NEARBY_PEDS", 0x8173B594DC070A03ull},
    {"NPC", "GET_CLOSEST_PED", 0x58807E9B3CC54789ull},
    {"NPC", "GET_SCREEN_COORD_FROM_WORLD_COORD", 0x3374F13934AF2850ull},
    {"NPC", "TASK_COMBAT_PED", 0xF8453B7B0E991B7Bull},
    {"NPC", "TASK_FLEE_PED", 0x9202831602BAE8A5ull},
    {"NPC", "_GIVE_WEAPON_COLLECTION_TO_PED", 0x338DA2FB7665FB50ull},
    {"Weapons", "VI_GIVE_ITEM_TO_PED_ASYNC", 0xF6B90B9A3B4F8493ull},
    {"Weapons", "IS_PED_CARRYING_WEAPON (loadouts)", 0x2BD74AAD0D65E791ull},
    {"Weapons", "_REMOVE_PED_WEAPONS_OF_TYPE (loadouts)", 0xEA2BB98924C11E6Cull},
    {"Freecam", "CREATE_CAMERA", 0x15B993B9A8320786ull},
    {"Freecam", "RENDER_SCRIPT_CAMS", 0x1B6BD1B0CCD7EE98ull},
    {"World", "SET_TIME_SCALE", 0xAF7AB7A9697D509Full},
    {"World", "SET_WEATHER_TYPE", 0x01F6A4A5A6E8B0E5ull},
    {"World", "_SET_WEATHER_TYPE_FROZEN (Keep This Weather)", 0x247EEB5028B53208ull},
    {"World", "_GET_FORCED_WEATHER", 0x0A2C87B322A9F541ull},
    {"World", "CLEAR_AREA", 0x15882A4EC477D569ull},
};
}  // namespace

// settings.ini's name for a hotkey's pad combo: menu_key -> menu_pad.
static std::string padIniKey(ui::Hotkey h) {
    std::string k = ui::hotkeyIniKey(h);
    if (k.size() > 4 && k.compare(k.size() - 4, 4, "_key") == 0) k.resize(k.size() - 4);
    return k + "_pad";
}

// A pad combo picked for h (0.11.0): not one another mod uses, not one another hotkey has (the menu's automatic RB +
// d-pad left included: pick another for the menu first).
static void bindPad(ui::Hotkey h, int combo) {
    std::string who;
    const std::string name = ui::padComboName(combo);
    if (ui::reservedPad(combo, &who)) {
        util::notify("%s is %s: pick another pair", name.c_str(), i18n::tr(who).c_str());
        return ui::refresh();
    }
    for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
        if (j == int(h) || !ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), combo)) continue;
        util::notify("%s is already %s: change that one first", name.c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
        return ui::refresh();
    }
    if (keybinds::padUsed(combo, &who)) {  // a key binding's (0.11.0)
        util::notify("%s: change that key binding first", who.c_str());
        return ui::refresh();
    }
    if (input::padUsed(combo, &who)) {  // an addon's hotkey (0.13.5)
        util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
        return ui::refresh();
    }
    ui::settings.pads[int(h)] = combo;
    save();
    if (combo & (0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x1000 | 0x2000)) {
        if (h == ui::Hotkey::Menu)
            util::notify("%s: %s on a pad", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
        else  // a combo with a button the open menu moves with: it runs with the menu closed
            util::notify("%s: %s on a pad (with the menu closed)", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
    } else {
        util::notify("%s: %s on a pad", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
    }
    ui::refresh();
}

// Reload Plugins (0.11.0): its key is ViceHook's own (Insert unless changed; ViceHook.ini), changed through ViceHook 0.3.3's
// setHookKey. Asked for on Discord: OptiScaler's overlay is on Insert too, so opening it reloaded every plugin.
static void rebindReload(int vk) {
    const ui::Hotkey h = ui::Hotkey::ReloadPlugins;
    const int now = ui::vhKey(1);
    if (!ui::vhKeysChangeable()) {
        util::notify("This ViceHook.dll keeps Insert for Reload Plugins: install Kerosene 0.11.0's ViceHook.dll (update.bat)");
        return ui::refresh();
    }
    if (vk == ui::kCaptureClear) vk = 0;  // Esc: no key
    if (vk == now) {
        util::notify("%s unchanged", i18n::tr(ui::hotkeyLabel(h)).c_str());
        return ui::refresh();
    }
    std::string who;
    if (vk) {
        if (ui::reservedKey(vk, &who)) {
            util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), i18n::tr(who).c_str());
            return ui::refresh();
        }
        for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
            if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
            if (ui::settings.keys[j] > 0) {  // picked: change that one first; automatic: it moves to a spare key
                util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
                return ui::refresh();
            }
        }
        if (keybinds::keyUsed(vk, -1, &who)) {
            util::notify("%s: change that key binding first", who.c_str());
            return ui::refresh();
        }
        if (input::keyUsed(vk, -1, &who)) {  // an addon's hotkey (0.13.5)
            util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
            return ui::refresh();
        }
    }
    if (!ui::vhSetKey(1, vk)) {
        util::notify("ViceHook didn't take %s for Reload Plugins", vk ? ui::keyName(vk).c_str() : i18n::tr("no key").c_str());
        return ui::refresh();
    }
    util::log("hotkeys: ViceHook's plugin reload: %s -> %s", now ? ui::keyName(now).c_str() : "none",
              vk ? ui::keyName(vk).c_str() : "none");
    if (vk)
        util::notify("%s: %s (kept in ViceHook.ini)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str());
    else
        util::notify("%s: no key (the console's reload command and a pad combo still work)", i18n::tr(ui::hotkeyLabel(h)).c_str());
    ui::refresh();
}

// Press a hotkey's row, then the new key, or hold two pad buttons together (0.11.0). Esc: no key (the menu's goes back
// to automatic); Backspace, - or B alone: cancelled. Two hotkeys can't share a key or a combo, nor a hotkey and a key
// binding. Also for the pages of the features a hotkey runs (Vehicle > Auto Drive, Vehicle Jump). From akarakalp's #92
// (0.11.0).
void rebindHotkey(ui::Hotkey h) {
    g_waiting = int(h);
    ui::refresh();
    ui::captureKey([h](int vk) {
        g_waiting = -1;
        if (!vk) {
            util::notify("%s unchanged", i18n::tr(ui::hotkeyLabel(h)).c_str());
            return ui::refresh();
        }
        if (vk & ui::kPadCaptured) return bindPad(h, vk & 0xFFFF);
        if (h == ui::Hotkey::ReloadPlugins) return rebindReload(vk);
        if (vk == ui::kCaptureClear) {  // Esc: no key; the menu can't be without one, so its goes back to automatic
            ui::settings.keys[int(h)] = h == ui::Hotkey::Menu ? 0 : -1;
            save();
            if (h == ui::Hotkey::Menu)
                util::notify("%s: back to %s (the menu always has a key)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(ui::hotkey(h)).c_str());
            else
                util::notify("%s: no key", i18n::tr(ui::hotkeyLabel(h)).c_str());
            return ui::refresh();
        }
        std::string who;
        if (ui::reservedKey(vk, &who)) {
            util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), i18n::tr(who).c_str());
            return ui::refresh();
        }
        if (keybinds::keyUsed(vk, -1, &who)) {  // a key binding's, with or without Ctrl / Alt / Shift (0.11.0)
            util::notify("%s: change that key binding first", who.c_str());
            return ui::refresh();
        }
        if (input::keyUsed(vk, -1, &who)) {  // an addon's hotkey, with any modifiers (0.13.5)
            util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
            return ui::refresh();
        }
        // A key you picked for another hotkey: change that one first. One an automatic hotkey has: that one moves to a
        // spare key.
        int moved = -1;
        for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
            if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
            if (ui::settings.keys[j] > 0) {
                util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
                return ui::refresh();
            }
            moved = j;
        }
        ui::settings.keys[int(h)] = vk;
        save();
        if (moved >= 0)
            util::notify("%s: %s (%s moves to %s)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str(),
                         i18n::tr(ui::hotkeyLabel(ui::Hotkey(moved))).c_str(),
                         ui::hotkey(ui::Hotkey(moved)) ? ui::keyName(ui::hotkey(ui::Hotkey(moved))).c_str() : i18n::tr("no key").c_str());
        else
            util::notify("%s: %s", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str());
        ui::refresh();
    });
}

// Its key and its pad combo, short enough for the row: "F11", "F4 (auto) / RB+Left", "- / LB+Down", "-".
std::string hotkeyValue(ui::Hotkey h) {
    if (g_waiting == int(h) && ui::capturingKey())
        return i18n::tr(ui::captureLonePad() ? "Hold one, press another" : "Key or 1-2 pad buttons...");
    const std::string name = ui::keyName(ui::hotkey(h));
    const bool own = ui::settings.keys[int(h)] > 0 || h == ui::Hotkey::ReloadPlugins;  // ViceHook's key isn't "auto"
    std::string out = name.empty() ? std::string("-") : own ? name : util::fmt(i18n::language()=="zh-CN"?"%s (自动)":"%s (auto)", name.c_str());
    const int combo = ui::padCombo(h);
    if (combo) {
        std::string pad = ui::padComboName(combo);
        for (size_t at; (at = pad.find(" + ")) != std::string::npos;) pad.replace(at, 3, "+");
        out += " / " + pad;
    }
    return out;
}

// Right on a hotkey's row: its key back to automatic (none for the hotkeys without one), and no pad combo (the menu's
// back to RB + d-pad left).
void clearHotkey(ui::Hotkey h) {
    if (h == ui::Hotkey::ReloadPlugins && ui::vhKeysChangeable() && ui::vhKey(1) != VK_INSERT) {
        // ViceHook's key back to Insert, unless a hotkey or a key binding has Insert now.
        std::string who;
        bool taken = keybinds::keyUsed(VK_INSERT, -1, &who) || input::keyUsed(VK_INSERT, -1, &who);
        for (int j = 0; j < int(ui::Hotkey::Count) && !taken; ++j)
            if (j != int(h) && ui::hotkey(ui::Hotkey(j)) == VK_INSERT)
                taken = true, who = util::fmt("Insert is the %s hotkey", i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
        if (taken)
            util::notify("%s: Reload Plugins keeps its key", who.c_str());
        else
            ui::vhSetKey(1, VK_INSERT);
    }
    ui::settings.keys[int(h)] = 0;
    ui::settings.pads[int(h)] = 0;
    save();
    const std::string v = hotkeyValue(h);
    util::notify("%s cleared: %s", i18n::tr(ui::hotkeyLabel(h)).c_str(), v == "-" ? i18n::tr("no key").c_str() : v.c_str());
    ui::refresh();
}

// A key or a pad combo a hotkey has (ViceHook's reload key too, as Reload Plugins): who names it. For Key Bindings
// (0.11.0). ViceHook's console key and the emulator's keys are ui::reservedKey's.
void hotkeyRow(ui::Menu& m, ui::Hotkey h, const char* label) {
    m.action(label, util::fmt(i18n::tr("The %s hotkey. Press this, then a key, or hold one pad button and press "
                                       "another. Esc: no key. Right: back to automatic.").c_str(), i18n::tr(ui::hotkeyLabel(h)).c_str()),
             [h] { rebindHotkey(h); })
        .val([h] { return hotkeyValue(h); })
        .right([h] { clearHotkey(h); }, "Clear Hotkey")
        .setsHotkey(h)
        .noSave();
}

bool hotkeyUses(int vk, std::string* who) {
    if (vk <= 0) return false;
    for (int j = 0; j < int(ui::Hotkey::Count); ++j)
        // (Add / Remove Favorite works only in the open menu, the Noclip speed keys only while flying: noclip::ownsKey)
        if (j != int(ui::Hotkey::FavoriteRow) && !ui::noclipSpeedKey(ui::Hotkey(j)) && ui::hotkey(ui::Hotkey(j)) == vk) {
            if (who) *who = util::fmt("%s is the %s hotkey", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
            return true;
        }
    return false;
}
bool hotkeyUsesPad(int combo, std::string* who) {
    std::string w;
    if (ui::reservedPad(combo, &w)) {
        if (who) *who = util::fmt("%s is %s", ui::padComboName(combo).c_str(), i18n::tr(w).c_str());
        return true;
    }
    for (int j = 0; j < int(ui::Hotkey::Count); ++j)
        if (ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), combo)) {
            if (who) *who = util::fmt("%s is the %s hotkey", ui::padComboName(ui::padCombo(ui::Hotkey(j))).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
            return true;
        }
    return false;
}

void load() {
    util::Ini ini;
    ini.load(path());
    i18n::setLanguage(ini.get("language", "zh-CN"));
    ui::Settings& s = ui::settings;
    s.language = i18n::language();
    s.x = std::max(0.f, std::min(0.75f, ini.getf("menu_x", s.x)));
    s.y = std::max(0.f, std::min(0.40f, ini.getf("menu_y", s.y)));
    s.width = std::max(0.20f, std::min(0.34f, ini.getf("menu_width", s.width)));
    ui::reloadThemes();
    s.accent = std::max(0, std::min(ui::themeCount() - 1, ini.geti("accent", s.accent)));
    if (int t = ui::themeByFile(ini.get("theme_file")); t >= 0) s.accent = t;  // custom themes are kept by file name
    // The 2026 holiday edition starts in the Christmas theme once; a theme picked after that is kept.
    if (!ini.geti("holiday_2026", 0)) s.accent = ui::kChristmasAccent;
    s.showLogo = ini.geti("show_logo", s.showLogo) != 0;
    // 0.11.1: off by default, for everyone once: it repainted the whole overlay 20 times a second while the menu was open.
    // Kept as snow2, so a settings.ini that saved snow=1 under the old default doesn't turn it back on; switching it on
    // in Settings > Appearance keeps it on.
    s.snow = ini.geti("snow2", s.snow) != 0;
    s.themeAnimations = ini.geti("theme_animations", s.themeAnimations ? 1 : 0) != 0;  // 0.13.5
    s.showHints = ini.geti("show_hints", s.showHints) != 0;
    s.menuSounds = ini.geti("menu_sounds", s.menuSounds) != 0;
    s.menuSoundVolume = std::max(0, std::min(100, ini.geti("menu_sound_volume", s.menuSoundVolume)));
    s.warnings = ini.geti("warning_notifications", s.warnings) != 0;  // 0.13.1
    s.pictures = ini.geti("picture_previews", s.pictures) != 0;
    s.scooterPreview = ini.geti("scooterbros_preview", s.scooterPreview) != 0;  // 0.14.2 (#257)
    s.padWindow = std::clamp(ini.geti("pad_combo_window", s.padWindow), 0, 400);
    s.pricedown = ini.geti("pricedown_headings", s.pricedown) != 0;
    s.textNudge = std::max(-0.3f, std::min(0.3f, ini.getf("text_nudge", s.textNudge)));
    s.experimental = ini.geti("experimental", s.experimental) != 0;
    s.newTags = ini.geti("new_tags", s.newTags) != 0;
    s.compareDetail = ini.geti("compare_detail", s.compareDetail) != 0;
    updates::enabled() = ini.geti("update_check", 1) != 0;
    vehicles::setPlate(ini.get("vehicle_plate"));
    keroradio::read(ini);
    ui::setSeenNewList(ini.get("new_seen"));
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        if (h == ui::Hotkey::ReloadPlugins) continue;  // ViceHook's key, kept in ViceHook.ini
        const std::string v = util::lower(util::trim(ini.get(ui::hotkeyIniKey(h), "auto")));
        if (v == "none" && h != ui::Hotkey::Menu) {  // 0.11.0: no key (Esc on its row); the menu always has one
            s.keys[i] = -1;
            continue;
        }
        s.keys[i] = (v.empty() || v == "auto") ? 0 : ui::keyFromName(v);
        if (!s.keys[i] && !v.empty() && v != "auto")
            util::log("settings: %s = %s is not a key Kerosene can use; using %s", ui::hotkeyIniKey(h), v.c_str(),
                      ui::keyName(ui::autoHotkey(h)).c_str());
    }
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {  // pad combos (0.11.0): two buttons, RB+Left, or one (0.15.0); none / auto: 0
        const ui::Hotkey h = ui::Hotkey(i);
        const std::string v = util::lower(util::trim(ini.get(padIniKey(h).c_str(), "none")));
        s.pads[i] = (v.empty() || v == "none" || v == "auto") ? 0 : ui::padComboFromName(v);
        if (s.pads[i] && ui::reservedPad(s.pads[i], nullptr)) s.pads[i] = 0;
        if (!s.pads[i] && !v.empty() && v != "none" && v != "auto")
            util::log("settings: %s = %s is not two pad buttons Kerosene knows; none", padIniKey(h).c_str(), v.c_str());
    }
    for (int i = 0; i < int(ui::Hotkey::Count); ++i)  // two hotkeys on one combo (an edited file): the later one gives way
        for (int j = 0; j < i; ++j)
            if (s.pads[i] && ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), s.pads[i])) {
                util::log("settings: %s = %s is %s's too; none", padIniKey(ui::Hotkey(i)).c_str(),
                          ui::padComboName(s.pads[i], true).c_str(), ui::hotkeyLabel(ui::Hotkey(j)));
                s.pads[i] = 0;
            }
    // A key the emulator uses would do both (F7 is larp's first-person view since larp 4.3: issue #5): back to
    // automatic, said once. After every key is read, so the key named is the one in effect.
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        std::string who;
        if (s.keys[i] <= 0 || !ui::reservedKey(s.keys[i], &who)) continue;
        const std::string was = ui::keyName(s.keys[i]);
        s.keys[i] = 0;
        util::log("settings: %s = %s is %s; using %s instead", ui::hotkeyIniKey(h), was.c_str(), who.c_str(),
                  ui::keyName(ui::hotkey(h)).c_str());
        util::toast("%s: %s is %s, so it's %s now", i18n::tr(ui::hotkeyLabel(h)).c_str(), was.c_str(), i18n::tr(who).c_str(), ui::keyName(ui::hotkey(h)).c_str());
    }
    addons::readSettings(ini);
    workshop::readSettings(ini);  // 0.13.5
    hud::readSettings(ini);       // 0.13.5: HUD widgets
    input::readSettings(ini);     // 0.13.5: addons' hotkeys
    wardrobe::readSettings(ini);  // 0.15.0 (#407)
    // Clean recording mode always starts off, so a fresh game never hides the menu's notifications.
}

void save() {
    util::Ini ini;
    ini.load(path());  // keep keys other modules store here (freecam_cam_hash)
    const ui::Settings& s = ui::settings;
    ini.setf("menu_x", s.x);
    ini.setf("menu_y", s.y);
    ini.setf("menu_width", s.width);
    ini.seti("accent", s.accent);
    ini.set("theme_file", ui::themeFile(s.accent));
    ini.seti("holiday_2026", 1);
    ini.seti("show_logo", s.showLogo);
    ini.seti("snow2", s.snow);
    ini.seti("theme_animations", s.themeAnimations);
    ini.seti("show_hints", s.showHints);
    ini.seti("menu_sounds", s.menuSounds);
    ini.seti("menu_sound_volume", s.menuSoundVolume);
    ini.seti("warning_notifications", s.warnings);
    ini.seti("picture_previews", s.pictures);
    ini.seti("scooterbros_preview", s.scooterPreview);
    ini.seti("pad_combo_window", s.padWindow);
    ini.seti("pricedown_headings", s.pricedown);
    ini.set("language", s.language.empty() ? "en-US" : s.language);
    ini.setf("text_nudge", s.textNudge);
    ini.seti("experimental", s.experimental);
    ini.seti("new_tags", s.newTags);
    ini.seti("compare_detail", s.compareDetail);
    ini.seti("update_check", updates::enabled());
    ini.set("new_seen", ui::seenNewList());
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        if (i != int(ui::Hotkey::ReloadPlugins))  // ViceHook keeps that key (ViceHook.ini [keys] reload_key)
            ini.set(ui::hotkeyIniKey(ui::Hotkey(i)), s.keys[i] > 0 ? ui::keyName(s.keys[i]) : std::string(s.keys[i] < 0 ? "none" : "auto"));
        ini.set(padIniKey(ui::Hotkey(i)).c_str(), s.pads[i] ? ui::padComboName(s.pads[i], true) : std::string(i ? "none" : "auto"));
    }
    ini.set("vehicle_plate", vehicles::plate());  // 0.15.0
    keroradio::write(ini);
    addons::writeSettings(ini);
    workshop::writeSettings(ini);  // 0.13.5
    hud::writeSettings(ini);       // 0.13.5
    input::writeSettings(ini);     // 0.13.5: addons' hotkeys
    ini.saveSoon(path(), "# Kerosene settings (written by the menu; safe to edit while the game is closed)\n"
                         "# Hotkeys (menu_key, clean_key, ghost_key, noclip_key, first_person_key, waypoint_key, undo_teleport_key,\n"
                         "# auto_drive_key, vehicle_jump_key, restore_character_key, spooner_key, search_key, favorites_key,\n"
                         "# favorite_row_key: the open menu's Add / Remove Favorite key, = unless changed; noclip_faster_key and\n"
                         "# noclip_slower_key: . and , unless changed, only while flying in Noclip; screenshot_key):\n"
                         "# F1-F12, B-Z (not W/A/S/D), 0-9, Home, End,\n"
                         "# Page Up, Page Down, Delete, Insert (once ViceHook's plugin reload has another key), Num 9, Num *, Num /,\n"
                         "# Num -, Num +, Num ., Scroll Lock, Pause, ; ' , . / [ ] =, none (no key; not for menu_key),\n"
                         "# or auto (F7/F8/F9/F11/F5; F6/F8/Home/F11/F5 under darner;\n"
                         "# F4/F3/F1/F11/F12 under larp (End for First Person under larp-more-better); F5/F8/Home/F11/F12 under\n"
                         "# Nerr (F11/Page Down/Page Up/End/F12 under Nerr 7); F4/F2/Home/F11/End under MiniXS;\n"
                         "# F4/F3/F2/F11/F12 under Vodka; F4/F3/F2/End/F12 under SHADDER;\n"
                         "# F9/Page Down/Home/F11/End under DarlingLucia). Not the emulator's own keys: darner\n"
                         "# F1-F4/F7/F9/F10/F12, larp F2/F5-F10, Nerr F1-F4/F6/F7/F9/F10, MiniXS F1/F3/F5-F8/F10/F12, Vodka F5-F10,\n"
                         "# SHADDER F5-F11/Insert, DarlingLucia F1/F3-F8/F10/F12/Insert.\n"
                         "# Pad combos (menu_pad, clean_pad, ...: two buttons held together): two of A B X Y LB RB LT RT LS RS\n"
                         "# View Menu Up Down Left Right, as RB+Left, or one alone (not A, B, Menu, LT or RT), as X; none (menu_pad: auto, RB+Left). Not RB+Right (ViceMenu's).\n"
                         "# Reload Plugins: its key is ViceHook's own (ViceHook.ini beside ViceHook.dll: [keys] reload_key=Insert, or\n"
                         "# none); reload_plugins_pad is Kerosene's.\n"
                         "# Key Bindings: keybind.N=<[Ctrl+][Alt+][Shift+]key, or none>|<pad combo, or none>|<when: 0 always, 1 on\n"
                         "# foot, 2 in a vehicle>|<keep from game: 0/1>|<page>|<row> (the page and row by their English names).\n");
}

int buildMenu() {
    // 0.11.0: Settings (was Menu Settings): what's changed often on its page, the menu's look on Appearance, and what's
    // rarely needed on Advanced (addon settings, diagnostics, reloading, unloading). Clean Recording Mode moved to
    // Creator & Freecam.
    int id = ui::create("Settings", "menu_settings");
    ui::get(id).remember = false;  // saved by settingsm::save itself
    const int appearanceM = ui::create("Appearance", "menu_appearance");
    const int valuesM=titleValues::menu();
    const int advancedM = ui::create("Advanced", "menu_advanced");
    ui::get(appearanceM).remember = false;
    ui::get(advancedM).remember = false;
    int diag = ui::create("Diagnostics", "diagnostics");
    const int vhxM = ui::create("ViceHook Features", "vicehook_features");
    ui::get(vhxM).rebuild = buildVhxPage;
    ui::get(vhxM).noSearch = true;  // "Radio stations: ready" is nothing to use: Search All finds the page itself
    int about = ui::create("About", "about");
    ui::get(about).noSearch = true;  // 0.13.1: Search All's results were landing people on About's rows
    const bool cn=i18n::language()=="zh-CN";
    int keysM = ui::create("Hotkeys", "hotkeys");
    if(cn)ui::get(keysM).title="快捷键管理";
    const int editM=ui::create(cn?"单项改键":"Edit Shortcut","hotkeys");
    const int resetM=ui::create(cn?"重置内置快捷键":"Reset Hotkeys","hotkeys");
    ui::get(editM).remember=ui::get(resetM).remember=false;
    ui::get(editM).noSearch=ui::get(resetM).noSearch=true;
    static ui::Hotkey chosen=ui::Hotkey::Menu;
    const int bindM = keybinds::buildMenu();  // Key Bindings (0.11.0, Gamen0ut's #109)
    std::vector<std::string> accents = ui::themeNames();
    ui::Settings& s = ui::settings;
    g_languageChoice = i18n::languageIndex(s.language);
    auto persist = [] { save(); };

    // 0.13.0: in the order people reach for them: the theme, where the menu sits and how big, what it shows, then the
    // fine adjustment and the reset.
    ui::get(appearanceM)
        .integer("HDR Menu White",&ui::hdrTarget,0,400,25,"%d nits","0 uses Windows settings. Menu white is capped by the HDR display SDR white level.",[]{
            if(ui::hdrTarget && ui::hdrTarget<100)ui::hdrTarget=ui::hdrTarget==25?100:0;
            ui::syncHdr();
        }).noSave()
        .integer("Overlay Brightness",&ui::overlayBrightness,40,160,5,"%d%%","Adjust menu RGB for HDR or SDR. White clips at the overlay limit.").noSave()
        .list("Theme", &s.accent, accents, "How the menu looks: Kerosene's own themes (Christmas adds a holiday banner), "
              "then yours, the Workshop's and your addons'. Your own: Theme Studio, just below, or a .ini file in "
              "Kerosene\\themes (see its README).", persist)
        .saveAs("Accent Color")  // 0.13.5: renamed; Key Bindings and Favorites made before still find it
        .link("Theme Studio", studio::buildMenu(), "Make your own theme, right here: copy the one you're wearing, then "
              "change any color, font, picture, sound, corner or size, and see it at once. Saved as you go, with Undo.")
        .markNew("0.13.5")
        .action("Reload Themes", "Re-scan Kerosene\\themes for theme files (also done every time the menu opens).", [] {
            int n = ui::reloadThemes();
            util::notify("%d custom theme%s found", n, i18n::plural(n));
        })
        .real("Position X", &s.x, 0.0f, 0.75f, 0.005f, "%.3f", "Horizontal position (0 = left edge). Saved automatically.", persist)
        .real("Position Y", &s.y, 0.0f, 0.40f, 0.005f, "%.3f", "Vertical position (0 = top edge).", persist)
        .real("Menu Width", &s.width, 0.20f, 0.34f, 0.005f, "%.3f", "Width as a fraction of the screen.", persist)
        // The picture options together (0.14.2): the menu's card, then the ScooterBros phone app's (Daniel210191's #257).
        // Each switch works on its own.
        .toggle("Picture Previews", &s.pictures, "Shows vehicle pictures beside the Kerosene menu. "
                "ScooterBros has its own switch.", persist)
        .markNew("0.13.0")
        .toggle("ScooterBros Preview", &s.scooterPreview, "Shows the vehicle on the left while browsing or requesting it in "
                "ScooterBros. Paint and upgrades may differ.", persist)
        .markNew("0.14.2")
        .toggle("Show Logo Banner", &s.showLogo, "The Kerosene banner (Kerosene\\banner.png) in the header, or the drawn wordmark.", persist)
        .toggle("Pricedown Headings", &s.pricedown, "Page titles in the GTA Pricedown font. Off: the overlay's Segoe UI.", persist)
        .toggle("Snow", &s.snow, "The Christmas banner's snow, twinkling lights and stars. Off: nothing moves, so "
                                 "the menu stays completely still.", persist)
        .toggle("Theme Animations", &s.themeAnimations, "A theme's particles (snow, rain, sparks, bubbles, stars, confetti) "
                "and its animated pictures (GIFs). Off: none of them move, so the menu stays still.", persist)
        .markNew("0.13.5")
        .toggle("Footer Key Hints", &s.showHints, "Show the controls under the menu.", persist)
        .toggle("Warning & Error Notifications", &s.warnings, "Notifications that say why something didn't work or what to "
                "watch out for. Off: only confirmations show, and ViceHook.log keeps every message.", persist)
        .markNew("0.13.1")
        .toggle("NEW Tags", &s.newTags, "A small NEW tag on what's new in this version until you've seen it, and a "
                "dot on pages that lead to something new.", persist)
        .action("Mark All as Seen", "Takes every NEW tag of this version away at once.", [] {
            ui::markAllNewSeen();
            save();
            util::notify("Every NEW tag marked as seen");
        })
        .val([] { const int n = ui::unseenNewCount(); return n ? util::fmt("%d", n) : std::string(); })
        .real("Text Vertical Nudge", &s.textNudge, -0.30f, 0.30f, 0.02f, "%+.2f", "Raise or lower text inside its rows if it sits off-centre on your setup.", persist)
        .toggle("Menu Sounds", &s.menuSounds, "The sounds of a theme that has them, as you move, select, go back, switch "
                "and open or close the menu. Kerosene's own themes have none.", persist)
        .markNew("0.13.5")
        .integer("Menu Sounds Volume", &s.menuSoundVolume, 0, 100, 5, "%d%%", "How loud a theme's sounds play.", persist)
        .markNew("0.13.5")
        .action("Reset UI", "Default position, size and colours.", [] {
            ui::Settings keep = ui::settings;
            ui::settings = ui::Settings{};
            ui::settings.experimental = keep.experimental;
            for (int i = 0; i < int(ui::Hotkey::Count); ++i) {  // Hotkeys has its own reset: keys and pad combos stay
                ui::settings.keys[i] = keep.keys[i];
                ui::settings.pads[i] = keep.pads[i];
            }
            ui::settings.newTags = keep.newTags;
            save();
            util::notify("Menu UI reset");
        });
    ui::get(advancedM)
        .link("Game Value Scanner",valuesM,"Editing an unknown value may crash the game or damage saves. Save first.")
        .integer("Frame Limit",&ui::frameLimit,0,240,5,"%d","0 disables pacing. Limits game ticks before frame generation. May increase input latency.",[]{
            if(ui::frameLimit>0 && ui::frameLimit<20)ui::frameLimit=ui::frameLimit==5?20:0;
        }).noSave()
        .toggle("Check for Updates", &updates::enabled(), "Checks for a new Kerosene version when the game starts. "
                "Green version in the banner: up to date. Red: an update is out. Nothing is downloaded or sent.", [] {
            save();
            if (updates::enabled()) updates::checkNow();
        })
        .markNew("0.11.0")
        .action("Latest Release", "The latest release, as git.kerosene.gg or GitHub said at this start. Press to check "
                "again.", [] {
            if (!updates::enabled()) return util::notify("Check for Updates is off");
            updates::checkNow();
            util::notify("Checking for updates...");
        })
        .val([] { return updates::status(); })
        .link("Addon Settings", addons::settingsMenu(), "Switch addons on and off, rescan for new ones, their limits.")
        .link("Workshop", workshop::settingsMenu(), "Themes and addons from kerosene.gg: on or off, automatic updates, "
              "the picture cache.")
        .markNew("0.13.5")
        .link("Diagnostics", diag, "What this game build supports, checked live.")
        .action("Reload Data Files", "Re-read vehicles.txt, peds.txt, bookmarks.txt and locations.txt from the Kerosene folder.", [] {
            models::load();
            bookmarks::load();
            locations::load();
            util::notify("Data files reloaded");
            addons::event(KEROSENE_EVENT_DATA_RELOADED);
        })
        .action("Unload Kerosene", "Turns everything off and ignores the menu key until the game restarts (or ViceHook's Insert reload).", [] {
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            spooner::off();
            firstperson::off();
            player::reset();
            world::reset();
            sandbox::reset();
            visuals::reset();
            npc::reset();
            drive::off();
            vautodrive::reset();
            vehicles::reset();  // 0.14.1: nothing left indestructible or boosted (#275, #320)
            shots::stop();
            keroradio::off();
            aimassist::off();
            surfaceGrip::off();
            wardrobe::alwaysShoelessOff();
            bodyshape::off();
            addons::shutdown();
            studio::flush();
            ui::close();
            g_unloaded = true;
            util::notify("Kerosene unloaded");
        });
    // 0.13.0, by what's reached for most: how the menu looks and the keys first, then the language, what's kept between
    // sessions and Experimental Options, then the ways out (Turn Everything Off, Reset Kerosene), and what's rarely
    // needed (Advanced, About). NEW Tags moved to Appearance, with the rest of what the menu shows.
    ui::get(id)
        .link(cn?"快捷键管理":"Hotkeys",keysM,cn?"键盘、手柄、自定义按键、驾驶和场景编辑器都在这里。":"Edit keys, pad combos, custom bindings and mode controls.").saveAs("Hotkeys")
        .link("Appearance", appearanceM, "Theme and Theme Studio, menu position and width, picture previews, banner, "
              "heading font, snow, key hints, NEW tags and menu sounds.")
        .link("HUD Widgets", hud::menu(), "What addons draw on the screen (speedometers, minimaps, custom HUDs): show or "
              "hide each one, move it, resize it, fade it, or hide them all.")
        .markNew("0.13.5")
        .list("Language", &g_languageChoice, i18n::languages(), "Saved to settings.ini; reload the plugin for the new language to take effect.", [] {
            ui::settings.language = i18n::languageCode(g_languageChoice);
            save();
            util::notify("Language saved: %s. Reload Kerosene to apply it.", ui::settings.language.c_str());
        })
        .toggle("Remember Options", &remember::enabled(),
                "Every switch, number and list you set comes back next time you play. A few, like Noclip and the "
                "freezes, always start off. Off: nothing comes back.",
                [] {
                    remember::setEnabled(remember::enabled());
                    util::notify(remember::enabled() ? "Remember Options on: what you have set comes back next time"
                                                     : "Remember Options off: your options start as usual next time");
                })
        .markNew("0.11.0")
        .action("Forget Remembered Options", "Clears every remembered option. What's on now stays on until you close "
                "the game.", [] {
            remember::forget();
            util::notify("Remembered options forgotten");
        })
        .val([] { return util::fmt("%d", remember::count()); })
        .toggle("Experimental Options", &s.experimental,
                "EXP options use natives whose GTA VI arguments aren't confirmed in game yet. Off: they're locked.", persist)
        .action("Turn Everything Off", "Turns off every Kerosene effect: player, world, visuals, NPCs, freecam, "
                                       "noclip, Spooner Mode and the Sandbox.", [] {
            remember::beforeOff();
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            spooner::off();
            firstperson::off();
            player::reset();
            world::reset();
            sandbox::reset();
            visuals::reset();
            npc::reset();
            drive::off();
            vautodrive::reset();
            vehicles::reset();  // 0.14.1: Indestructible, Auto Repair (#266, #275), Engine Power and Top Speed Boost (#320)
            vtuner::save();     // 0.15.0: the Handling Tuner stays off at the next start too
            keroradio::switchOff();
            save();
            aimassist::off();
            surfaceGrip::off();
            wardrobe::alwaysShoelessOff();
            util::notify("All Kerosene effects off");
            addons::effectsOff();  // 0.15.0: what addons changed goes back, then they're told
        })
        .link("Reset Kerosene", resetkero::buildMenu(), "Every setting back to default, and Jason and Lucia back to "
              "how they were before Kerosene, together or separately. Your saves stay.")
        .markNew("0.12.0")
        .link("Advanced", advancedM, "Updates, addon settings, diagnostics, reloading the data files, unloading Kerosene.")
        .link("About", about, "Version, credits and licences.");

    // Hotkeys: press a row, then the new key (Esc: no key; Backspace cancels). Two hotkeys can't share a key.
    // 0.12.1 (Maksim1235678901's #172): built once, here, instead of each time it opens. Its NEW dot (on Settings > Hotkeys)
    // then comes from its rows and what you've seen of them; it used to come from a version stamped on the page while it
    // wasn't built yet ("0.11.0"), so the dot came back at every start once you had seen every row (0.11.x), and showed
    // nothing for the 0.12.0 row (Spooner Mode). Nothing on it needs rebuilding: every value is read when it's drawn.
    {
        const int addonM=input::menu();
        if(cn){
            ui::get(bindM).title="自定义菜单快捷键";
            ui::get(addonM).title="扩展快捷键";
            ui::get(drive::shortcutControls()).title="驾驶与换挡按键";
            ui::get(spooner::shortcutControls()).title="场景编辑器按键";
        }
        ui::Menu& m = ui::get(keysM);
        using H=ui::Hotkey;
        struct KeyRow {H h;const char* name;const char* tip;};
        static constexpr KeyRow rows[]={
            {H::Menu,"开关修改器","保留一个开菜单的键。"},
            {H::Search,"全局搜索","打开菜单并输入搜索词。"},
            {H::Favorites,"打开收藏","再按一次关闭收藏。"},
            {H::FavoriteRow,"收藏当前项","菜单内使用，按住 Shift 可收藏整页。"},
            {H::Noclip,"穿墙飞行","开关自由穿行。"},
            {H::NoclipFaster,"穿墙加速","穿墙飞行时加速，Num + 也可。"},
            {H::NoclipSlower,"穿墙减速","穿墙飞行时减速，Num - 也可。"},
            {H::Ghost,"幽灵观察","切换观察模式。"},
            {H::FirstPerson,"第一人称","切换第一人称视角。"},
            {H::Waypoint,"传送到导航点","前往地图标记处。"},
            {H::UndoTeleport,"撤销传送","返回上次传送前的位置。"},
            {H::AutoDrive,"自动驾驶","开始或停止自动驾驶。"},
            {H::VehicleJump,"载具跳跃","驾驶时让车跳起。"},
            {H::RestoreCharacter,"恢复主角","恢复杰森或露西亚。"},
            {H::Screenshot,"截图","保存游戏画面为 PNG，菜单不入画。"},
            {H::Spooner,"场景编辑器","进入或退出场景编辑。"},
            {H::CleanMode,"无界面录制","关菜单后隐藏修改器叠加层。"},
            {H::ReloadPlugins,"重载全部插件","使用 ViceHook 的重载键。"}
        };
        static_assert(std::size(rows)==size_t(H::Count));
        for(auto row:rows){
            auto h=row.h;
            std::string hint=cn?std::string(row.tip)+" A / 回车录入，方向右管理。":"Enter / A to bind. Right for device options.";
            m.action(cn?row.name:ui::hotkeyLabel(h),hint,[h]{rebindHotkey(h);})
             .saveAs(ui::hotkeyLabel(h)).noSave()
             .desc([h,hint,cn]{
                if(cn&&g_waiting==int(h)&&ui::capturingKey())return std::string("按键盘键或手柄双键。B / 退格取消，Esc 清键盘。");
                return hint;
             })
             .val([h]{return hotkeyValue(h);})
             .right([h,editM]{chosen=h;ui::push(editM);},cn?"单项管理":"Manage");
            if(h==H::Menu){
                m.link(cn?"自定义菜单快捷键":"Key Bindings",bindM,cn?"给任意菜单项添加按键，可用 Ctrl、Alt、Shift 组合或手柄双键。":"Bind any menu row to a key or combo.").saveAs("Key Bindings");
                m.link(cn?"扩展快捷键":"Addon Hotkeys",addonM,cn?"修改 Kerosene 扩展注册的按键。独立插件有自己的设置。":"Edit registered addon shortcuts.").saveAs("Addon Hotkeys");
                m.link(cn?"驾驶与换挡按键":"Controller & Keyboard",drive::shortcutControls(),cn?"手柄和键盘换挡、离合、分动箱与高低挡。":"Shift, clutch and range controls.").saveAs("Controller & Keyboard");
                m.link(cn?"场景编辑器按键":"Spooner Controls",spooner::shortcutControls(),cn?"调整编辑器内移动、旋转和放置物体的键盘操作。":"Edit Spooner controls.").saveAs("Controls");
            }
        }
        m.integer(cn?"手柄组合键间隔":"Pad Combo Window",&ui::settings.padWindow,0,400,10,"%d ms",
            cn?"两键在这个时间内按下才算组合。太短容易漏按，太长会延迟游戏按键。0 表示不限时。":"Time allowed between buttons. Zero disables the window.",[]{save();}).noSave().saveAs("Pad Combo Window");
        m.info(cn?"改键说明":"Binding help",cn?"按一个键盘键，或按住一个手柄键再按另一个。B 或退格取消。Esc 清键盘。":"Press a key or hold one pad button and press another. B or Backspace cancels.");
        m.info(cn?"运行器":"Emulator",cn?"自动键位会避开运行器保留键。":"Automatic keys depend on your emulator.",[]{return std::string(ui::layerName());});
        m.link(cn?"重置内置快捷键":"Reset Hotkeys",resetM,cn?"进入确认页。自定义绑定、扩展及驾驶按键不受影响。":"Review before resetting built-in shortcuts.");
        ui::get(editM).rebuild=[cn](ui::Menu& page){
            auto h=chosen;
            page.title=i18n::tr(ui::hotkeyLabel(h));
            if(cn)for(auto r:rows)if(r.h==h)page.title=r.name;
            page.action(cn?"重新绑定":"Rebind",cn?"按一个键盘键，或按住一个手柄键再按另一个。B / 退格取消。":"Press a key or pad combo. B / Backspace cancels.",[h]{rebindHotkey(h);}).val([h]{return hotkeyValue(h);});
            page.action(cn?(h==H::Menu?"键盘恢复自动":"仅清除键盘"):"Clear keyboard",cn?"保留手柄组合。菜单开关键会恢复自动。":"Keep the pad combo.",[h]{
                if(h==H::ReloadPlugins){rebindReload(ui::kCaptureClear);return;}
                ui::settings.keys[int(h)]=h==H::Menu?0:-1;save();ui::refresh();
            }).val([h]{auto k=ui::keyName(ui::hotkey(h));return k.empty()?std::string("-"):k;});
            page.action(cn?(h==H::Menu?"手柄恢复默认":"仅清除手柄"):"Clear pad",cn?"保留键盘。菜单组合恢复 RB 加左。":"Keep keyboard. Menu returns to RB + Left.",[h]{
                if(h==H::Menu){bindPad(h,0x0204);return;}
                ui::settings.pads[int(h)]=0;save();ui::refresh();
            }).val([h]{auto c=ui::padCombo(h);return c?ui::padComboName(c):std::string("-");});
            if(h!=H::Menu)page.action(cn?"恢复此项默认值":"Restore default",cn?(h==H::ReloadPlugins?"重载键改回 Insert，并移除手柄组合。":"恢复自动键位，清除手柄组合。"):"Restore this key and clear its pad combo.",[h]{clearHotkey(h);});
        };
        ui::get(resetM).action(cn?"取消并返回":"Cancel","",[]{ui::pop();})
            .action(cn?"确认重置内置键位":"Confirm reset",cn?"清除内置自选键及手柄组合。保留插件重载键和其他分类。":"Reset built-in keys and pad combos. Keeps ViceHook reload key.",[]{
                std::string who;
                if(keybinds::padUsed(0x0204,&who)||input::padUsed(0x0204,&who)){
                    util::notify("%s","默认菜单组合 RB 加左已被占用，请先更改对应绑定。");return;
                }
                for(auto& k:ui::settings.keys)k=0;
                for(auto& k:ui::settings.pads)k=0;
                save();ui::pop();
            });
    }

    ui::get(diag).rebuild = [vhxM](ui::Menu& m) {
        m.action("Export Diagnostic Log", "Save Kerosene version, paths, loaded addons, Workshop state and the recent ViceHook/VISE log to a single text file on your Desktop (or Kerosene folder) for support. It names folders on your PC, so look through it before you share it.",
                 [] { exportDiagnosticLog(); })
            .info("Kerosene", "Plugin version.", [] { return std::string("v" KEROSENE_VERSION_STRING); })
            .info("Game Build", "Kerosene was built and checked against " KEROSENE_GAME_BUILD_STR ".", [] {
                uint32_t v = getGameVersion();
                return v == KEROSENE_GAME_BUILD ? std::string(KEROSENE_GAME_BUILD_STR " (OK)") : util::fmt("%u (untested)", v);
            })
            .info("ViceHook", "Hook version.", [] {
                uint32_t v = getHookVersion();
                return util::fmt("%u.%u.%u", (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            })
            .link("ViceHook Features", vhxM, "What Kerosene can use from your ViceHook.dll, and why anything is off.")
            .val([] { return util::fmt("%d of %d", vhx::readyCount(), int(vhx::Feature::Count)); })
            .markNew("0.15.0")
            .info("One Copy Check", "Only one copy of Kerosene runs: any other copy in the mods folder waits, so "
                  "nothing happens twice.", [] { return instance::status(); })
            .info("Spawning", "Whether the game script Kerosene runs in can create vehicles, peds and objects: yes, lent (a "
                  "script program it imports lends its own for each create, 0.13.1) or NO (spawning and model changes fail here).", [] {
                static double at = -10;
                static std::string text;
                if (util::now() - at > 5) { at = util::now(); text = vspawn::status(); }
                return text;
            })
            .info("Vehicle Models", "Accepted by the game / checked / listed. A model the game doesn't accept isn't in this "
                  "game build: it can't be spawned or become (the same for everyone).", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::VEHICLES), models::checked(models::VEHICLES), models::list(models::VEHICLES).size());
            })
            .info("Ped Models", "Accepted by the game / checked / listed. A model the game doesn't accept isn't in this game "
                  "build: it can't be spawned or become (the same for everyone).", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::PEDS), models::checked(models::PEDS), models::list(models::PEDS).size());
            })
            .info("Camera Rotation Units", "Learned in game from the gameplay camera.", [] { return i18n::tr(game::rotIsDegrees() ? "degrees" : "radians"); })
            .info("Background Job", "", [] { return jobs::busy() ? i18n::tr(jobs::current()) : i18n::tr("idle"); })
            .info("Weapon Carry Classes", "Loadouts sort weapons into long guns, handguns and melee by the class the "
                  "game itself uses (build 1.0.2.1).", [] {
                std::string why;
                return carry::supported(&why) ? i18n::tr("read from the game") : util::fmt("by weapon group (%s)", i18n::tr(why).c_str());
            });
        for (const NativeCheck& c : kChecks) {
            bool ok = c.id == 0 || game::nativeOk(c.id);
            m.info(util::fmt("%s: %s", i18n::tr(c.feature).c_str(), c.name), ok ? "Bound in this game build." : "NOT found in this game build: the feature can't work.",
                   [ok] { return i18n::tr(ok ? "bound" : "MISSING"); });
            if (!ok) m.na();
        }
    };

    // 0.13.1: what powers Kerosene (libraries, data, research), not who helped: contributors and issue reporters are in
    // docs/CREDITS.md and the changelog.
    ui::get(about)
        .info("Kerosene", "A story-mode menu for GTA VI, built on the ViceHook SDK.", [] { return std::string("v" KEROSENE_VERSION_STRING); })
        .info("Target", "", [] { return std::string(KEROSENE_GAME_BUILD_STR); })
        .info("ViceHook", "Script hook, overlay and spawn calls: github.com/0x000NULL/vicehook (MIT).")
        .info("GTA VI NativeDB", "Native names and signatures: ScriptHook VI's NativeDB (CC BY 4.0), github.com/modpapi/scripthook-vi.")
        .info("Model Names", "Public GTA VI name list (ViceViewerVI, MIT; OpenVI-CE file list). Keys are MurmurHash3 of the names.")
        .info("Ped Categories", "Peds sorted by DurtyFree's GTA VI data dumps (github.com/DurtyFree/gta-vi-data-dumps, the game's ped data) and the public name list.")
        .info("Research", "Methods and natives studied, no code taken: VISE by letilav0 (MIT), the Protagonist Swap Mod by Sweet-Victory, "
              "VIper's Ped Shared Assets, worldsmith by worldsmithh, the Modmee Character Editor by Modmee, SixNG by holdmysocks, "
              "oakboat/gta6master (MIT), and the weather fixes of lowbit, ZiZc3, sov87 and larp.")
        .info("Vehicle Pictures", "The picture reader is a port of bcpack-rs by Ahmet Dedeler (MIT), with Microsoft's silicon-rans tables (MIT).")
        .info("SDL 3", "In the larp zip, for larp builds without one: the official SDL3.dll (zlib licence), libsdl.org.")
        .info("Offline Only", "Story mode only. Kerosene never touches online play.");
    return id;
}

}  // namespace settingsm
