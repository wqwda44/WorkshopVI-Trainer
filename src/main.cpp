// Kerosene - entry point. Two script fibers: the UI fiber (input, menu, per-frame features, HUD) never
// waits; the worker fiber (jobs.cpp) runs anything that has to wait for the game. Only one copy of Kerosene runs a
// game (instance.cpp): any other copy's UI fiber waits in instance::waitForTurn and does nothing.
#include "kerosene.h"
#include "workshop_input_gate.hpp"
#include "workshop_drive.hpp"
#include "workshop_performance.hpp"
#include "workshop_cheats.hpp"
#include "workshop_remote.hpp"
#include "workshop_navigation.hpp"
#include "workshop_loot.hpp"
#include "workshop_dualsense.hpp"

HMODULE g_module = nullptr;
bool g_unloaded = false;

namespace {
void quickAction(int quick, int source, const char* original, const char* label, const char* description) {
    const auto& items = ui::get(source).items;
    const auto action = std::find_if(items.begin(), items.end(), [original](const ui::Item& item) {
        return item.type == ui::Type::Action && item.label == original;
    });
    if (action == items.end()) {
        util::log("Quick action missing: %s", original);
        return;
    }
    ui::get(quick).action(label, description, action->fn);
}

int extractCommands(int source, const char* title, std::initializer_list<const char*> names) {
    const int destination = ui::create(title);
    auto& from = ui::get(source).items;
    auto& to = ui::get(destination).items;
    for (auto item = from.begin(); item != from.end();) {
        const bool selected = std::any_of(names.begin(), names.end(), [&](const char* name) { return item->label == name; });
        if (selected) { to.push_back(std::move(*item)); item = from.erase(item); }
        else ++item;
    }
    return destination;
}

void buildMenus() {
    const int home = ui::create("Workshop Trainer");  // root menu, id 0
    const int quick = ui::create("Quick Actions");
    const int character = ui::create("Character");
    const int garage = ui::create("Vehicles");
    const int environment = ui::create("World");
    const int camera = ui::create("Camera & Display");
    const int map = ui::create("Map");
    const int drives = drive::buildMenu();
    const int playerM = player::buildMenu();
    const int spawner = vehicles::buildSpawner();
    const int vopts = vehicles::buildOptions();
    const int weaponsM = weapons::buildMenu();
    const int pedM = peds::buildMenu();
    const int wardrobeM = wardrobe::buildMenu();
    const int animsM = anims::buildMenu();
    const int npcM = npc::buildMenu();
    const int guardsM = bodyguards::buildMenu();
    const int creator = freecam::buildMenu();
    const int locs = locations::buildMenu();
    const int marks = bookmarks::buildMenu();
    const int worldM = world::buildWorld();
    const int visualsM = visuals::buildMenu();
    const int lootM = loot::buildMenu();
    ui::get(visualsM).link("Loot ESP", lootM, "Safes, drug packages and cash props loaded around you.");
    const int timeM = world::buildTime();
    const int mission = world::buildMission();
    const int settingsM = settingsm::buildMenu();
    const int cheatsM = workshop::buildCheatMenu();
    const int remoteM = remote::buildMenu();

    ui::get(playerM).title = "Health, Wanted & Money";
    ui::get(spawner).title = "Vehicle Spawner";
    ui::get(vopts).title = "Vehicle Controls & Tuning";
    ui::get(weaponsM).title = "Weapons";
    ui::get(pedM).title = "Character Models";
    ui::get(wardrobeM).title = "Wardrobe & Appearance";
    ui::get(animsM).title = "Animations";
    ui::get(npcM).title = "NPC Inspector";
    ui::get(guardsM).title = "Bodyguards";
    ui::get(creator).title = "Free Camera";
    ui::get(locs).title = "Location Catalogue";
    ui::get(marks).title = "Teleport & Bookmarks";
    ui::get(worldM).title = "Traffic & Pedestrians";
    ui::get(visualsM).title = "ESP & Radar";
    ui::get(timeM).title = "Time & Weather";
    ui::get(mission).title = "Mission";

    ui::get(creator).link("Saved Locations", marks, "Your named X, Y, Z bookmarks.");
    ui::get(pedM).link("Wardrobe (Jason & Lucia)", wardrobeM, "Every piece of clothing, hairstyle, tattoo and accessory in the game.");
    ui::get(pedM).link("Animations", animsM, "Every scenario animation in the game, on you or the peds around you.");
    quickAction(quick, playerM, "Heal & Restore Vitals", "Heal & Restore Vitals", "Restores health and vitals.");
    quickAction(quick, vopts, "Instant Repair", "Repair Vehicle", "Repairs the engine, body and fuel tank, then washes the vehicle.");
    quickAction(quick, playerM, "Clear Wanted Level", "Clear Wanted Level", "Clears your current wanted level.");
    ui::get(quick).link("Teleport & Bookmarks", marks, "Travel to your map waypoint or a saved location.");
    ui::get(quick).link("Cheat Presets", cheatsM, "Apply several player, weapon and vehicle cheats at once.");
    ui::get(quick).action("Turn All Modes Off", "Turns off active effects and overlays, and cancels the race. Routes and records are kept.", [] {
        settingsm::resetEffects();
        util::notify("Trainer modes are off");
    });

    const int police = extractCommands(playerM, "Wanted & Police", {"Police Ignore You", "Everyone Ignores You", "Never Wanted",
        "Clear Wanted Level", "Wanted Level", "Set Wanted Level", "Current Wanted Level", "Wanted Score", "Active Witnesses"});
    const int money = extractCommands(playerM, "Money", {"Cash", "Cash Amount", "Add Cash", "Top Up Cash",
        "BuckMe", "BuckMe Amount", "Add BuckMe", "Set BuckMe", "Money Status", "Check Wallet", "Fill Wallet", "Top Up Bank Account", "Bank Total (includes savings)"});
    ui::get(playerM).title = "Abilities & Movement";
    const int care = extractCommands(vopts, "Repairs & Protection", {"Instant Repair", "Fix Tyres", "Auto Repair", "Indestructible",
        "Stop", "Flip Upright", "Delete Current Vehicle"});
    const int performance = extractCommands(vopts, "Power & Speed", {"Speedometer", "Engine Power", "Top Speed Boost",
        "Max Performance", "Speed Boost"});
    const int variants = extractCommands(vopts, "Factory Variants & Tracker", {"Next Preset", "Previous Preset", "Remove Tracker"});
    const int unsupported = ui::create("Unsupported Customization");
    ui::get(unsupported).items = std::move(ui::get(vopts).items);
    ui::get(vopts).items.clear();
    ui::get(vopts)
        .link("Repairs & Protection", care, "Repair, tyres, protection, stop and flip.")
        .link("Power & Speed", performance, "Engine multiplier, top speed, boost and speedometer.")
        .link("Factory Variants & Tracker", variants, "Cycle factory versions and remove a tracker.")
        .link("Unsupported Customization", unsupported, "Unavailable paint and parts commands, kept here with explanations.");

    ui::get(character)
        .link("Abilities & Movement", playerM, "Health, invincibility, invisibility, stamina, movement and first person.")
        .link("Wanted & Police", police, "Wanted stars and how police and NPCs react to you.")
        .link("Money", money, "Wallet cash and BuckMe bank balance.")
        .link("Weapons", weaponsM, "Weapons, loadouts, ammunition and shooting effects.")
        .link("Wardrobe & Appearance", wardrobeM, "Clothes, hairstyles and accessories for Jason and Lucia.")
        .link("Animations", animsM, "Actions for your character and nearby NPCs.")
        .link("Change Player Model", pedM, "Become one of the game's character models.");
    ui::get(garage)
        .link("Vehicle Spawner", spawner, "Cars, motorcycles, boats and other vehicles.")
        .link("Vehicle Controls & Tuning", vopts, "Repairs, performance, paint and speedometer.")
        .link("Vehicle Remote", remoteM, "Control another vehicle from a distance, freeze it or hold it in front of you.");
    ui::get(environment)
        .link("Time & Weather", timeM, "Weather, clock and slow motion.")
        .link("Traffic & Pedestrians", worldM, "Density, frozen traffic and clearing the area.")
        .link("Spawn NPC", pedM, "Spawn a character from the model catalogue.")
        .link("NPC Inspector", npcM, "Select a nearby NPC and choose an action.")
        .link("Bodyguards", guardsM, "Recruit companions and control their behaviour.")
        .link("Mission", mission, "Controls for the current mission.");
    ui::get(camera)
        .link("Free Camera", creator, "Free camera flight and observation.")
        .link("Markers & Display", visualsM, "World markers, crosshair, radar and information panel.");
    ui::get(map)
        .link("Location Catalogue", locs, "Find a location by name, region or distance.")
        .link("Teleport & Bookmarks", marks, "Travel to a waypoint, coordinates or bookmark.");
    navigation::buildMenu();
    ui::get(home)
        .link("ESP & Radar", visualsM, "People and vehicle ESP, quick presets, radar and crosshair.")
        .link("Quick Actions", quick, "Health, repairs, wanted level and teleport.")
        .link("Character", character, "Abilities, weapons, clothes and animations.")
        .link("Vehicles", garage, "Vehicle spawning, repairs and tuning.")
        .link("World", environment, "Time, weather, traffic and NPCs.")
        .link("Camera & Display", camera, "Free camera, markers and display.")
        .link("Map", map, "Locations, teleport and bookmarks.")
        .link("Time Trials", drives, "Create a route, beat your record and measure 0-100 km/h.")
        .link("Settings", settingsM, "Controls, appearance and diagnostics.");
}

void uiMain() {
    // One UI per copy: a host that starts this script twice gets one menu, not two that both act on every key.
    static bool started = false;
    if (started) {
        util::log("UI script started a second time in this copy: the second one stops");
        return;
    }
    started = true;
    if (getGameVersion() != KEROSENE_GAME_BUILD) {
        logLine("[Workshop Trainer] Unsupported game build: gameplay is disabled; no build-specific native calls will run.");
        showNotification("Workshop Trainer: unsupported game build. Please check the compatibility table.");
        return;
    }
    instance::waitForTurn();  // another copy of Kerosene may already run this game: then nothing below runs
    srand(GetTickCount());
    settingsm::load();
    speedometer::load();
    visuals::load();
    models::load();
    bookmarks::load();
    locations::load();
    buildMenus();

    // One log line for the start (the notification says the same, so it isn't logged a second time).
    const uint32_t ver = getGameVersion();
    const std::string key = ui::keyName(ui::hotkey(ui::Hotkey::Menu));
    util::log("v%s ready (game %u, ViceHook %06X, %s): %s opens the menu", KEROSENE_VERSION_STRING, ver, getHookVersion(),
              ui::layerName(), key.c_str());
    if (ver != KEROSENE_GAME_BUILD)
        util::toast(KEROSENE_NAME " v%s: untested game build %u (tested target " KEROSENE_GAME_BUILD_STR ")", KEROSENE_VERSION_STRING, ver);
    else
        util::toast(KEROSENE_NAME " v%s · %s · RB + ←", KEROSENE_VERSION_STRING, key.c_str());

    util::toast("WorkshopVI: t.me/WorkshopVI");

    bool recovered = false;
    double last = util::now();
    for (;;) {
        const double now = util::now();
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        if (!instance::heartbeat(now)) {  // another copy took this game over: stand by until it's ours again
            instance::waitForTurn();
            last = util::now();
            continue;
        }
        if (!g_unloaded) {
            performance::begin(now);
            if (!recovered && game::me().valid()) {
                freecam::recoverAfterReload();
                noclip::recoverAfterReload();
                recovered = true;
            }
            ui::tick(now, dt);  // input first: features below read this frame's keys
            performance::stamp(0);
            if (ui::keyPressed(ui::hotkey(ui::Hotkey::CleanMode)) && !ui::textInputActive() && !ui::capturingKey()) {
                ui::settings.cleanMode = !ui::settings.cleanMode;
                if (!ui::settings.cleanMode) util::notify("Clean recording mode off");
            }
            models::validateSome(40);
            game::learnRotationUnits();
            game::trackAim(now);
            player::tick(now);
            weapons::tick(now);
            vehicles::tick(now);
            remote::tick(now);
            wardrobe::tick(now);
            teleport::tick(now);
            speedometer::tick(now);
            visuals::tick(now);
            loot::tick(now);
            peds::tick();
            game::transformTick(now);
            npc::tick(now);
            bodyguards::tick(now);
            world::tick(now);
            noclip::tick(now, dt);
            freecam::tick(now, dt);
            firstperson::tick(now);
            drive::tick(now);
            performance::stamp(1);
            npc::drawHud();
            freecam::drawHud();
            noclip::drawHud();
            visuals::draw();
            loot::draw();
            speedometer::draw();
            drive::draw();
            performance::stamp(2);
            settingsm::tick(now);
        }
        if(g_unloaded)inputgate::tick(false);
        WAIT(0);
    }
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        DisableThreadLibraryCalls(module);
        scriptRegister(module, uiMain);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(ui::onKeyboard);
        break;
    case DLL_PROCESS_DETACH:
        inputgate::shutdown();
        if (!reserved) dualsense::shutdown();
        firstperson::shutdown();  // puts the game's camera call and view request back (no natives)
        keyboardHandlerUnregister(ui::onKeyboard);
        scriptUnregister(module);
        instance::release();      // a copy that waits can take the game over (no natives)
        break;
    }
    return TRUE;
}
