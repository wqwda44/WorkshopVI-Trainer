// Kerosene - Menu settings, diagnostics, about. Settings live in Kerosene\settings.ini.
#include "kerosene.h"
#include "workshop_drive.hpp"
#include "workshop_language.hpp"
#include "workshop_performance.hpp"
#include "workshop_remote.hpp"
#include "workshop_loot.hpp"
#include "workshop_dualsense.hpp"

#include <shellapi.h>

extern bool g_unloaded;  // main.cpp

namespace settingsm {
namespace {
std::wstring path() { return util::dataDir() + L"settings.ini"; }

// Steady Picture (1.3.1). The menu and banners are drawn in ViceHook's own see-through window over the game. larp
// presents with tearing to a borderless window, which Windows shows straight from the game (Independent Flip) while
// nothing covers it; each time that window appears or changes, Windows switches to composing the screen and back, and
// on NVIDIA laptops / VRR monitors that switch shows as a black flash or the picture dimming (reported 1.3.0, taxi
// banner). larp has an option for this, LARP_BORDERLESS_COMPOSED=1: its borderless window then stays a pixel short of
// the monitor and always composed, so nothing switches. larp reads it when it places the window, after plugins load,
// so setting it in our own process at load is enough. Not set when the player chose either larp option themselves.
bool g_steadyByUs = false;
bool envSet(const wchar_t* name) { return GetEnvironmentVariableW(name, nullptr, 0) > 0; }
void setSteadyEnv(bool on) {
    if (on) {
        if (envSet(L"LARP_BORDERLESS_COMPOSED") || envSet(L"LARP_BORDERLESS_EXACT")) return;
        g_steadyByUs = SetEnvironmentVariableW(L"LARP_BORDERLESS_COMPOSED", L"1") != FALSE;
    } else if (g_steadyByUs) {
        SetEnvironmentVariableW(L"LARP_BORDERLESS_COMPOSED", nullptr);
        g_steadyByUs = false;
    }
}
// Preferences of the 0.11+ modules (keys, speeds, radii), kept in settings.ini: read when a module registers one,
// written whenever one changes (checked once a second). Modes themselves are never switched on at start.
struct Kept { std::string key; int* i; float* f; float lo, hi; double last; };
std::vector<Kept> g_kept;
double g_nextKeptCheck = 0;
double keptValue(const Kept& k) { return k.i ? double(*k.i) : double(*k.f); }
int g_waiting = -1;  // the hotkey waiting for a key press (Menu Settings > Hotkeys), or -1
bool g_savePending = false;
double g_saveAt = 0;

// ---- language files (WorkshopTrainer\lang\*.json; the format is in lang\README.txt) ----
std::wstring langDir() { return util::dataDir() + L"lang\\"; }
std::string g_langCode = "ru";  // the language picked, as saved; kept while its file is missing or broken
int g_settingsMenu = -1;
bool g_langLoaded = false;

bool readSmallFile(const std::wstring& file, std::string* out, size_t limit) {
    FILE* f = _wfopen(file.c_str(), L"rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        if (out->size() + n > limit) { ok = false; break; }
        out->append(buf, n);
    }
    fclose(f);
    return ok;
}

// Reads every lang\*.json (names starting with _ are templates) and puts the Language list in step. Returns how many
// files couldn't be used; each reason is in the log.
int loadLanguages() {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((langDir() + L"*.json").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'_') names.push_back(fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(names.begin(), names.end());
    std::vector<workshop::LanguageFile> files;
    int bad = 0;
    for (const std::wstring& n : names) {
        const std::string name = util::toUtf8(n);
        std::string text, why;
        if (!readSmallFile(langDir() + n, &text, size_t(4) << 20)) {
            util::log("language file %s: unreadable or larger than 4 MB", name.c_str());
            ++bad;
            continue;
        }
        workshop::LanguageFile f;
        f.file = name;
        if (!workshop::parseLanguageFile(text, &f, &why)) {
            util::log("language file %s: %s", name.c_str(), why.c_str());
            ++bad;
            continue;
        }
        if (workshop::languageIndex(f.code) >= 2 ||
            std::any_of(files.begin(), files.end(), [&](const workshop::LanguageFile& o) { return o.code == f.code; })) {
            util::log("language file %s: code \"%s\" is already used by another file; skipped", name.c_str(), f.code.c_str());
            ++bad;
            continue;
        }
        util::log("language file %s: %s (%s) by %s, %d texts%s", name.c_str(), f.name.c_str(), f.code.c_str(),
                  f.author.empty() ? "unknown" : f.author.c_str(), int(f.words.size()),
                  f.refused ? util::fmt(", %d left out: they change a %%d / %%s placeholder", f.refused).c_str() : "");
        files.push_back(std::move(f));
    }
    workshop::languageFiles() = std::move(files);
    g_langLoaded = true;
    workshop::language = workshop::languageIndex(g_langCode);
    if (g_settingsMenu >= 0)
        for (ui::Item& it : ui::get(g_settingsMenu).items)
            if (it.type == ui::Type::List && it.i == &workshop::language) it.opts = workshop::languageNames();
    return bad;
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

void load() {
    util::Ini ini;
    if (!ini.load(path())) return;
    ui::Settings& s = ui::settings;
    if (!g_langLoaded) loadLanguages();
    g_langCode = util::lower(util::trim(ini.get("language", "ru")));
    workshop::language = workshop::languageIndex(g_langCode);
    if (workshop::language == 0 && g_langCode != "ru") {
        util::log("settings: language \"%s\" has no usable file in WorkshopTrainer\\lang; Russian until it has", g_langCode.c_str());
        util::toast("Language \"%s\": its file in WorkshopTrainer\\lang is missing or has an error (see the log)", g_langCode.c_str());
    }
    updates::enabled = ini.geti("check_updates", 1) != 0;
    s.x = std::max(0.f, std::min(0.75f, ini.getf("menu_x", s.x)));
    s.y = std::max(0.f, std::min(0.40f, ini.getf("menu_y", s.y)));
    s.width = std::max(0.20f, std::min(0.46f, ini.getf("menu_width", s.width)));
    ui::reloadThemes();
    s.accent = std::max(0, std::min(ui::themeCount() - 1, ini.geti("accent", s.accent)));
    if (int t = ui::themeByFile(ini.get("theme_file")); t >= 0) s.accent = t;  // custom themes are kept by file name
    if (ini.geti("style", 0) < 2) s.accent = ui::defaultTheme();  // 0.11: everyone moves to Vice Night once
    s.showLogo = ini.geti("show_logo", s.showLogo) != 0;
    s.snow = ini.geti("snow", s.snow) != 0;
    s.showHints = ini.geti("show_hints", s.showHints) != 0;
    s.pricedown = ini.geti("pricedown_headings", s.pricedown) != 0;
    s.fastMenu = ini.geti("fast_menu", s.fastMenu) != 0;
    s.showPreviews = ini.geti("show_previews", s.showPreviews) != 0;
    s.textNudge = std::max(-0.3f, std::min(0.3f, ini.getf("text_nudge", s.textNudge)));
    s.experimental = ini.geti("experimental", s.experimental) != 0;
    s.steadyPicture = ini.geti("steady_picture", s.steadyPicture) != 0;
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        const std::string v = util::lower(util::trim(ini.get(ui::hotkeyIniKey(h), "auto")));
        s.keys[i] = (v.empty() || v == "auto") ? 0 : ui::keyFromName(v);
        if (!s.keys[i] && !v.empty() && v != "auto")
            util::log("settings: %s = %s is not a key Kerosene can use; using %s", ui::hotkeyIniKey(h), v.c_str(),
                      ui::keyName(ui::autoHotkey(h)).c_str());
    }
    // A key the emulator uses would do both (F7 is larp's first-person view since larp 4.3: issue #5): back to
    // automatic, said once. After every key is read, so the key named is the one in effect.
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        std::string who;
        if (!s.keys[i] || !ui::reservedKey(s.keys[i], &who)) continue;
        const std::string was = ui::keyName(s.keys[i]);
        s.keys[i] = 0;
        util::log("settings: %s = %s is %s; using %s instead", ui::hotkeyIniKey(h), was.c_str(), who.c_str(),
                  ui::keyName(ui::hotkey(h)).c_str());
        util::toast("%s: %s is %s, so it's %s now", ui::hotkeyLabel(h), was.c_str(), who.c_str(), ui::keyName(ui::hotkey(h)).c_str());
    }
    // Clean recording mode always starts off, so a fresh game never hides the menu's notifications.
}

void save() {
    g_savePending = true;
    g_saveAt = util::now() + 0.35;
}
void tick(double now) {
    if (now >= g_nextKeptCheck) {
        g_nextKeptCheck = now + 1.0;
        for (Kept& k : g_kept) {
            const double v = keptValue(k);
            if (v != k.last) { k.last = v; save(); }
        }
    }
    if (g_savePending && now >= g_saveAt) flush();
}

// DllMain: only the one key, read straight from the file (no natives, no notifications).
void steadyPictureAtLoad() {
    util::Ini ini;
    bool on = ui::settings.steadyPicture;
    if (ini.load(path())) on = ini.geti("steady_picture", on ? 1 : 0) != 0;
    ui::settings.steadyPicture = on;
    if (on) setSteadyEnv(true);
}
void steadyPictureLog() {
    if (g_steadyByUs)
        util::log("picture: Steady Picture on: asked larp to keep its borderless window composed (LARP_BORDERLESS_COMPOSED=1), "
                  "so the menu and banners can't make the screen flicker or dim (Menu Settings > Steady Picture)");
    else if (envSet(L"LARP_BORDERLESS_COMPOSED") || envSet(L"LARP_BORDERLESS_EXACT"))
        util::log("picture: larp's borderless mode was chosen outside the trainer (LARP_BORDERLESS_COMPOSED / _EXACT set); left as it is");
    else util::log("picture: Steady Picture off");
}
void keepInt(const char* key, int* v, int lo, int hi) {
    util::Ini ini;
    if (ini.load(path())) *v = std::max(lo, std::min(hi, ini.geti(key, *v)));
    g_kept.push_back({key, v, nullptr, float(lo), float(hi), double(*v)});
}
void keepFloat(const char* key, float* v, float lo, float hi) {
    util::Ini ini;
    if (ini.load(path())) *v = std::max(lo, std::min(hi, ini.getf(key, *v)));
    g_kept.push_back({key, nullptr, v, lo, hi, double(*v)});
}
void flush() {
    if (!g_savePending) return;
    g_savePending = false;
    util::Ini ini;
    ini.load(path());  // keep keys other modules store here (freecam_cam_hash)
    const ui::Settings& s = ui::settings;
    ini.set("language", g_langCode);
    ini.seti("check_updates", updates::enabled);
    for (const Kept& k : g_kept) { if (k.i) ini.seti(k.key, *k.i); else ini.setf(k.key, *k.f); }
    ini.setf("menu_x", s.x);
    ini.setf("menu_y", s.y);
    ini.setf("menu_width", s.width);
    ini.seti("accent", s.accent);
    ini.seti("style", 2);
    ini.set("theme_file", ui::themeFile(s.accent));
    ini.seti("show_logo", s.showLogo);
    ini.seti("snow", s.snow);
    ini.seti("show_hints", s.showHints);
    ini.seti("pricedown_headings", s.pricedown);
    ini.seti("fast_menu", s.fastMenu);
    ini.seti("show_previews", s.showPreviews);
    ini.setf("text_nudge", s.textNudge);
    ini.seti("experimental", s.experimental);
    ini.seti("steady_picture", s.steadyPicture);
    for (int i = 0; i < int(ui::Hotkey::Count); ++i)
        ini.set(ui::hotkeyIniKey(ui::Hotkey(i)), s.keys[i] ? ui::keyName(s.keys[i]) : std::string("auto"));
    ini.save(path(), "# Workshop Trainer settings (written by the menu; safe to edit while the game is closed)\n"
                     "# Hotkeys (menu_key, clean_key, ghost_key, noclip_key, first_person_key): F1-F12, Home, End, Page Up, Page Down, Delete,\n"
                     "# Num *, Num /, Num -, Num +, Scroll Lock, Pause, or auto (F7/F8/F9/F11/F5; F6/F10/F9/F11/F5 under darner;\n"
                     "# F3/F8/F4/F11/F12 under larp). Not the emulator's own keys: darner F1-F3/F7/F8, larp F6/F7/F9/F10 (and F2).\n");
}

void resetEffects() {
    ui::settings.cleanMode = false;
    freecam::ghost(false);
    freecam::setActive(false);
    noclip::off();
    firstperson::off();
    player::reset();
    extras::reset();
    wsport::reset();
    wsport2::reset();
    wsport3::reset();
    modes::reset();
    taxi::reset();
    police::reset();
    objects::reset();
    jobs2::reset();
    fun2::reset();
    weapons::reset();
    vehicles::reset();
    remote::reset();
    world::reset();
    visuals::reset();
    loot::reset();
    live::reset();
    npc::reset();
    wardrobe::reset();
    speedometer::off();
    drive::stop();
    performance::off();
}

int buildMenu() {
    int id = ui::create("Settings", "menu_settings");
    g_settingsMenu = id;
    if (!g_langLoaded) loadLanguages();
    const int updatesM = updates::buildMenu();
    int diag = ui::create("Diagnostics", "diagnostics");
    int about = ui::create("About", "about");
    int keysM = ui::create("Hotkeys", "hotkeys");
    const int appearance = ui::create("Appearance");
    const int profiler = performance::buildMenu();
    std::vector<std::string> accents = ui::themeNames();
    ui::Settings& s = ui::settings;
    auto persist = [] { save(); };

    ui::get(appearance)
        .toggle("Fast Menu", &s.fastMenu, "Flat drawing and instant navigation. Disables gradients, glow, snow and image-based title fonts.", persist)
        .toggle("Catalogue Previews", &s.showPreviews, "Show a picture beside supported vehicle and weapon entries.", persist)
        .real("Position X", &s.x, 0.0f, 0.75f, 0.005f, "%.3f", "Horizontal position (0 = left edge). Saved automatically.", persist)
        .real("Position Y", &s.y, 0.0f, 0.40f, 0.005f, "%.3f", "Vertical position (0 = top edge).", persist)
        .real("Menu Width", &s.width, 0.20f, 0.46f, 0.005f, "%.3f", "Width as a fraction of the screen.", persist)
        .list("Accent Color", &s.accent, accents, "Neon accent for the selection bar, sliders and gradients. Christmas (Limited) adds a red and green banner, falling snow and a candy-cane title bar. "
              "Custom themes: put a .ini file in WorkshopTrainer\\themes. "
              "A theme file you're editing is re-read as soon as you save it.", persist)
        .action("Reload Themes", "Re-scan WorkshopTrainer\\themes for theme files (also done every time the menu opens).", [] {
            int n = ui::reloadThemes();
            util::notify("Custom themes found: %d", n);
        })
        .toggle("Show Logo Banner", &s.showLogo, "Use your own WorkshopTrainer\\banner.png or the theme's logo file.", persist)
        .toggle("Snow", &s.snow, "Falling snow in the banner on the Christmas theme (and custom themes with snow=1). Off: the menu is completely still while you aren't moving through it.", persist)
        .toggle("Footer Key Hints", &s.showHints, "Show the controls under the menu.", persist)
        .toggle("Pricedown Headings", &s.pricedown, "Page titles in the GTA Pricedown font. Off: the overlay's Segoe UI.", persist)
        .real("Text Vertical Nudge", &s.textNudge, -0.30f, 0.30f, 0.02f, "%+.2f", "Vertical alignment of text inside rows.", persist);
    ui::get(id)
        .list("Language", &workshop::language, workshop::languageNames(),
              "Saved immediately. More languages: a translation file in WorkshopTrainer\\lang (how to make one: lang\\README.txt).", [] {
                  g_langCode = workshop::languageCode(workshop::language);
                  save();
                  flush();
              })
        .action("Reload Languages", "Re-reads the translation files in WorkshopTrainer\\lang (do this after editing one).", [] {
            const int bad = loadLanguages();
            if (bad) util::notify("Languages: %d, files with errors: %d (see the log)", workshop::languageCount(), bad);
            else util::notify("Languages: %d", workshop::languageCount());
        })
        .action("Open Language Folder", "Opens WorkshopTrainer\\lang in Explorer: the translation files and the templates for a new one.", [] {
            CreateDirectoryW(langDir().c_str(), nullptr);
            ShellExecuteW(nullptr, L"open", langDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        })
        .link("Appearance", appearance, "Menu position, width, colours, themes and fonts.")
        .toggle("Experimental Options", &s.experimental,
                "Unlocks EXP commands that are still being checked in game.", persist)
        .toggle("Steady Picture", &s.steadyPicture,
                "Stops the screen from flickering or dimming when the menu or a job banner shows over the game (larp / Vodka). "
                "Applies the next time the game starts, or after Alt+Enter twice.", [] {
                    setSteadyEnv(ui::settings.steadyPicture);
                    save();
                    flush();
                    util::notify("Steady Picture: applies after a game restart or Alt+Enter twice");
                })
        .toggle("Clean Recording Mode", &s.cleanMode,
                "Hides overlays and notifications while the menu is closed. See Hotkeys for its shortcut.")
        .link("Hotkeys", keysM, "Shortcuts for menu, recording, camera, noclip and first-person view.")
        .link("Diagnostics", diag, "Feature support in the current game build.")
        .link("Performance Monitor", profiler, "Measure elapsed time spent inside the trainer.")
        .action("Reload Data Files", "Re-read vehicles.txt, peds.txt, bookmarks.txt and locations.txt from the Kerosene folder.", [] {
            models::load();
            bookmarks::load();
            locations::load();
            util::notify("Data files reloaded");
        })
        .action("Turn Everything Off", "Disables abilities, weapon effects, tuning, weather, cameras and overlays. Cancels the race; keeps routes and records.", [] {
            resetEffects();
            util::notify("Trainer modes are off");
        })
        .action("Reset UI", "Default position, size and colours.", [] {
            ui::Settings keep = ui::settings;
            ui::settings = ui::Settings{};
            ui::settings.experimental = keep.experimental;
            for (int i = 0; i < int(ui::Hotkey::Count); ++i) ui::settings.keys[i] = keep.keys[i];  // Hotkeys has its own reset
            save();
            util::notify("Menu UI reset");
        })
        .action("Unload Workshop Trainer", "Disables the trainer until the game restarts or Insert reloads the plugin.", [] {
            flush();
            resetEffects();
            live::shutdown();
            achievements::flush();
            ui::close();
            g_unloaded = true;
            util::notify("Workshop Trainer unloaded");
        })
        .link("Updates", updatesM, "Is there a newer version, and how to update.")
        .link("About", about, "Version, authors and licences.");

    // Hotkeys: press a row, then the new key (Esc cancels). Two hotkeys can't share a key.
    ui::get(keysM).rebuild = [](ui::Menu& m) {
        for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
            const ui::Hotkey h = ui::Hotkey(i);
            m.action(ui::hotkeyLabel(h),
                     "Press this, then the key you want: F1-F12, Home, End, Page Up/Down, Delete, numpad * / - +, Scroll Lock "
                     "or Pause. Esc cancels.",
                     [h] {
                         g_waiting = int(h);
                         ui::refresh();
                         ui::captureKey([h](int vk) {
                             g_waiting = -1;
                             if (!vk) {
                                 util::notify("%s unchanged", ui::hotkeyLabel(h));
                                 return ui::refresh();
                             }
                             std::string who;
                             if (ui::reservedKey(vk, &who)) {
                                 util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), who.c_str());
                                 return ui::refresh();
                             }
                             // A key you picked for another hotkey: change that one first. One an automatic hotkey has:
                             // that one moves to a spare key.
                             int moved = -1;
                             for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
                                 if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
                                 if (ui::settings.keys[j]) {
                                     util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(),
                                                  ui::hotkeyLabel(ui::Hotkey(j)));
                                     return ui::refresh();
                                 }
                                 moved = j;
                             }
                             ui::settings.keys[int(h)] = vk;
                             save();
                             if (moved >= 0)
                                 util::notify("%s: %s (%s moves to %s)", ui::hotkeyLabel(h), ui::keyName(vk).c_str(),
                                              ui::hotkeyLabel(ui::Hotkey(moved)), ui::keyName(ui::hotkey(ui::Hotkey(moved))).c_str());
                             else
                                 util::notify("%s: %s", ui::hotkeyLabel(h), ui::keyName(vk).c_str());
                             ui::refresh();
                         });
                     })
                .val([h] {
                    if (g_waiting == int(h) && ui::capturingKey()) return std::string("Press a key...");
                    const std::string name = ui::keyName(ui::hotkey(h));
                    return ui::settings.keys[int(h)] ? name : name + " (auto)";
                });
        }
        m.action("Reset Hotkeys", "Back to automatic: F7 / F8 / F9 / F11 / F5 under VIctory, F6 / F10 / F9 / F11 / F5 under darner (it uses F7 and F8), "
                 "F3 / F8 / F4 / F11 / F12 under larp (it uses F6, F7, F9 and F10), F3 / F9 / F4 / F11 / F12 under vodka (it uses F5, F6, F8 and F10).", [] {
                for (int& k : ui::settings.keys) k = 0;
                save();
                util::notify("Hotkeys reset: %s / %s / %s / %s / %s", ui::keyName(ui::hotkey(ui::Hotkey::Menu)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::CleanMode)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::Ghost)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::Noclip)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::FirstPerson)).c_str());
                ui::refresh();
            })
            .info("Pad", "On a pad the menu opens with RB + d-pad left (R1 + left on PlayStation). Not changeable.",
                  [] { return std::string("RB + Left"); })
            .info("Emulator", "The automatic keys depend on it: darner uses F1-F3, F7 and F8 for its own menus; larp F6 (mouse), "
                  "F7 (first person), F9 and F10 (GIMZZY's build F2 too). Those keys can't be hotkeys.",
                  [] { return std::string(ui::layerName()); });
    };

    ui::get(diag).rebuild = [](ui::Menu& m) {
        m.info("Workshop Trainer", "Mod version.", [] { return std::string("v" KEROSENE_VERSION_STRING); })
            .info("Game Build", "Kerosene was built and checked against " KEROSENE_GAME_BUILD_STR ".", [] {
                uint32_t v = getGameVersion();
                return v == KEROSENE_GAME_BUILD ? std::string(KEROSENE_GAME_BUILD_STR " (OK)") : util::fmt("%u (untested)", v);
            })
            .info("ViceHook", "Hook version.", [] {
                uint32_t v = getHookVersion();
                return util::fmt("%u.%u.%u", (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            })
            .info("One Copy Check", "Only one copy of Kerosene runs a game: any other copy in the mods folder waits (or, if it's older "
                  "than 0.9.1, is stopped and named in a notification), so nothing happens twice.", [] { return instance::status(); })
            .info("Vehicle Models", "Accepted by the game / checked / listed.", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::VEHICLES), models::checked(models::VEHICLES), models::list(models::VEHICLES).size());
            })
            .info("Ped Models", "Accepted by the game / checked / listed.", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::PEDS), models::checked(models::PEDS), models::list(models::PEDS).size());
            })
            .info("Camera Rotation Units", "Learned in game from the gameplay camera.", [] { return std::string(game::rotIsDegrees() ? "degrees" : "radians"); })
            .info("Background Job", "", [] { return jobs::busy() ? std::string(jobs::current()) : std::string("idle"); })
            .info("Weapon Carry Classes", "Loadouts sort weapons into long guns, handguns and melee by the class the game itself reads "
                  "(game build 1.0.2.1). Without it they go by weapon group.", [] {
                std::string why;
                return carry::supported(&why) ? std::string("read from the game") : "by weapon group (" + why + ")";
            });
        for (const NativeCheck& c : kChecks) {
            bool ok = c.id == 0 || game::nativeOk(c.id);
            m.info(util::fmt("%s: %s", c.feature, c.name), ok ? "Bound in this game build." : "NOT found in this game build: the feature can't work.",
                   [ok] { return std::string(ok ? "bound" : "MISSING"); });
            if (!ok) m.na();
        }
    };

    ui::get(about)
        .info("Workshop Trainer", "Story-mode trainer for Windows runners with the compatible ViceHook ABI.", [] { return std::string("v" KEROSENE_VERSION_STRING); })
        .action("WorkshopVI Community", "News, betas, help and votes on new features: opens https://t.me/WorkshopVI in your browser.", [] {
            ShellExecuteW(nullptr, L"open", L"https://t.me/WorkshopVI", nullptr, nullptr, SW_SHOWNORMAL);
        })
        .val([] { return std::string("t.me/WorkshopVI"); })
        .info("Compatibility", "Game 1.0.2.1. CNF verified; other ViceHook-compatible Windows runners require runtime testing. Unsupported game builds are blocked.")
        .info("worldsmith by worldsmithh", "Cash and bank transaction methods adapted from WorldSmithTrainerVI (GPL-3.0-or-later). See WorldSmith attribution notice.")
        .info("Kerosene", "Original trainer features by ACDevkit and Kerosene contributors. MIT licence.")
        .info("Target", "", [] { return std::string(KEROSENE_GAME_BUILD_STR); })
        .info("ViceHook", "Script hook, overlay and spawn calls: github.com/0x000NULL/vicehook (MIT).")
        .info("GTA VI NativeDB", "Native names and signatures: ScriptHook VI's NativeDB (CC BY 4.0), github.com/modpapi/scripthook-vi.")
        .info("Model Names", "Public GTA VI name list (ViceViewerVI, MIT; OpenVI-CE file list). Keys are MurmurHash3 of the names.")
        .info("Offline Only", "Story mode only. Kerosene never touches online play.");
    return id;
}

}  // namespace settingsm
