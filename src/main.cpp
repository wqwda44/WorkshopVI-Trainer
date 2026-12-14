// Kerosene - entry point. Two script fibers: the UI fiber (input, menu, per-frame features, HUD) never
// waits; the worker fiber (jobs.cpp) runs anything that has to wait for the game. Only one copy of Kerosene runs a
// game (instance.cpp): any other copy's UI fiber waits in instance::waitForTurn and does nothing.
#include "kerosene.h"
#include "workshop_input_gate.hpp"
#include "workshop_drive.hpp"
#include "workshop_performance.hpp"
#include "workshop_cheats.hpp"

#include <shellapi.h>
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

void moveCommands(int source, int destination, std::initializer_list<const char*> names) {
    auto& from = ui::get(source).items;
    auto& to = ui::get(destination).items;
    for (auto item = from.begin(); item != from.end();) {
        const bool selected = std::any_of(names.begin(), names.end(), [&](const char* name) { return item->label == name; });
        if (selected) { to.push_back(std::move(*item)); item = from.erase(item); }
        else ++item;
    }
}

void quickLink(int quick, int target, const char* label, const char* description) { ui::get(quick).link(label, target, description); }

void buildMenus() {
    const int home = ui::create("Workshop Trainer");  // root menu, id 0
    const int quick = ui::create("Quick Actions");
    const int garage = ui::create("Vehicles");
    const int environment = ui::create("World");
    const int camera = ui::create("Camera & Display");
    const int map = ui::create("Map");
    const int drives = drive::buildMenu();
    const int playerM = player::buildMenu();
    extras::playerRows(playerM);
    extras::rewindRows(playerM);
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
    const int vextras = extras::buildVehicleExtras();
    const int chaosM = extras::buildChaos();
    extras::chaosRows(chaosM);
    wsport3::chaosRows(chaosM);
    const int challenges = extras::buildChallenges();
    modes::challengeRows(challenges);
    const int objectsM = objects::buildMenu();
    const int jobsM = ui::create("Jobs");
    police::rows(jobsM);
    taxi::rows(jobsM);
    jobs2::rows(jobsM);
    modes::weaponRows(weaponsM);
    modes::worldRows(timeM);
    fun2::timeRows(timeM);
    fun2::worldRows(chaosM);
    const int liveM = live::buildMenu();
    const int achievementsM = achievements::buildMenu();
    const int funGuns = extras::buildFunWeapons();
    fun2::weaponRows(funGuns);
    ui::get(weaponsM).link("Fun Weapons & Airstrikes", funGuns, "Silent aim, vehicle gun, gravity, freeze and levitation guns, sticky bombs, airstrikes.");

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

    extras::teleportRows(marks);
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

    // ================= Menu layout (0.11.0) =================
    // Home: Search, Favorites, then one entry per area. Each area opens a short list of sections; every section holds
    // one kind of thing. A menu is reached from one place only (Quick Actions excepted), so "where is X" has one answer.

    // ---- Player ----
    const int police = extractCommands(playerM, "Wanted & Police", {"Police Ignore You", "Everyone Ignores You", "Never Wanted",
        "Clear Wanted Level", "Wanted Level", "Set Wanted Level", "Current Wanted Level", "Wanted Score", "Active Witnesses"});
    const int money = extractCommands(playerM, "Money", {"Cash", "Cash Amount", "Add Cash", "Top Up Cash",
        "BuckMe", "BuckMe Amount", "Add BuckMe", "Set BuckMe", "Money Status", "Check Wallet", "Fill Wallet", "Top Up Bank Account", "Bank Total (includes savings)"});
    const int health = extractCommands(playerM, "Health & Protection", {"God Mode", "Heal & Restore Vitals", "Auto Heal", "Health Boost",
        "No Ragdoll", "Seatbelt", "Put Out Fire", "Clean Up", "Always Clean"});
    wsport::healthRows(health);
    wsport::policeRows(police);
    wsport2::policeRows(police);
    wsport2::healthRows(health);
    const int bond = wsport2::buildBond();
    wsport::weaponRows(weaponsM);
    const int moves = extractCommands(playerM, "Movement & Abilities", {"Run Speed", "Unlimited Stamina", "Super Jump", "Jump Height",
        "Noclip", "Noclip Speed", "Noclip Transparency", "Invisible", "Freeze Player", "Time Rewind", "Rewind Key", "Rewind Now"});
    wsport3::moveRows(moves);
    wsport3::weaponRows(weaponsM);
    wsport3::moneyRows(money);
    const int firstPerson = extractCommands(playerM, "First Person", {"First Person", "First Person In Vehicles", "First Person View"});
    const int looks = ui::create("Appearance & Model");
    ui::get(looks)
        .link("Wardrobe & Appearance", wardrobeM, "Clothes, hairstyles and accessories for Jason and Lucia.")
        .link("Change Player Model", pedM, "Become any character model of the game, or spawn one.")
        .link("Animations", animsM, "Scenario animations for you or the people around you.")
        .link("Body", body::buildMenu(), "Jason or Lucia's weight, muscle and body type.");
    {
        auto rest = std::move(ui::get(playerM).items);  // what's left: Bring Other Protagonist and anything new
        ui::get(playerM).items.clear();
        ui::get(playerM)
            .link("Health & Protection", health, "God mode, bullet/fire/explosion proof, fall damage, healing, seatbelt.")
            .link("Movement & Abilities", moves, "Run speed, stamina, super jump, time rewind, noclip, invisibility.")
            .link("Wanted & Police", police, "Wanted stars and how police react to you.")
            .link("Money", money, "Cash and BuckMe bank balance.")
            .link("Appearance & Model", looks, "Clothes, character model and animations.")
            .link("Jason & Lucia", bond, "Hold their relationship and each one's temper.");
        for (auto& item : rest) ui::get(playerM).items.push_back(std::move(item));
    }
    ui::get(playerM).title = "Player";

    // ---- Vehicles ----
    const int care = extractCommands(vopts, "Repairs & Protection", {"Instant Repair", "Fix Tyres", "Auto Repair", "Indestructible",
        "Stop", "Flip Upright", "Delete Current Vehicle"});
    moveCommands(vextras, care, {"Auto Flip"});
    const int performance = extractCommands(vopts, "Power & Speed", {"Speedometer", "Engine Power", "Top Speed Boost",
        "Max Performance", "Speed Boost"});
    moveCommands(vextras, performance, {"Speed Limiter"});
    modes::vehicleRows(vextras);
    fun2::vehicleRows(vextras);
    const int tricks = extractCommands(vextras, "Driving Tricks", {"Nitro", "Nitro Key", "Nitro Power", "Car Jump", "Car Jump Key", "Flying Car", "Lift Key", "Flying Top Speed", "Moon Car", "Stunt Tracker", "Fire Trail", "Battering Ram", "Car Magnet", "Ejector Seat", "Instant Getaway"});
    const int autopilot = extractCommands(vextras, "Autopilot", {"Autopilot Speed", "Autopilot Style", "Drive to Waypoint", "Cruise Around", "Stop Autopilot"});
    ui::get(vextras).title = "Doors, Windows & Lights";
    const int looks2 = wsport::buildLooks();
    tuning::rows(looks2);
    const int variants = extractCommands(vopts, "Factory Variants & Tracker", {"Next Preset", "Previous Preset", "Remove Tracker"});
    const int unsupported = ui::create("Unsupported Customization");
    ui::get(unsupported).items = std::move(ui::get(vopts).items);
    ui::get(vopts).items.clear();
    ui::get(garage)
        .link("Vehicle Spawner", spawner, "Every car, bike, boat and aircraft of the game, by category or by name.")
        .link("My Garage", garage::buildMenu(), "Your owned cars: bring one, copy, remove, or make the car you're in yours.")
        .link("Repairs & Protection", care, "Repair, tyres, indestructible, stop, flip, auto flip.")
        .link("Power & Speed", performance, "Engine power, top speed, boost, speed limiter, speedometer.")
        .link("Fuel, Paint & Looks", looks2, "Fuel, game nitrous, paint colour and finish, clean or filthy.")
        .link("Driving Tricks", tricks, "Nitro, car jump, moon car, stunts, fire trail, ram, magnet, ejector seat, getaway.")
        .link("Doors, Windows & Lights", vextras, "Doors, bonnet, boot, windows, headlights, hazards, cabin light.")
        .link("Autopilot", autopilot, "Let the game drive you to your waypoint or around the city.")
        .link("Vehicle Remote", remoteM, "Control another vehicle from a distance, freeze it or hold it in front of you.")
        .link("Factory Variants & Tracker", variants, "Cycle factory versions and remove a tracker.")
        .link("Time Trials", drives, "Create a route, beat your record and measure 0-100 km/h.")
        .link("Unsupported Customization", unsupported, "Paint and parts the game doesn't allow from outside its mod shop, with explanations.");

    // ---- World ----
    const int people = ui::create("People & NPCs");
    ui::get(people)
        .link("NPC Inspector", npcM, "Pick a nearby NPC and freeze, clone, arm or command it.")
        .link("Spawn NPC", pedM, "Spawn a character from the model catalogue.")
        .link("Bodyguards", guardsM, "Recruit companions and control how they fight.");
    wsport2::peopleRows(people);
    modes::peopleRows(people);
    ui::get(environment)
        .link("Time & Weather", timeM, "Weather, clock, wind, snow and slow motion.")
        .link("Traffic & Pedestrians", worldM, "Density, frozen traffic, riot and clearing the area.")
        .link("People & NPCs", people, "NPC inspector, spawning people and bodyguards.")
        .link("Chaos & Fun", chaosM, "Hurricane, Florida Man, road rage, meteor shower, black hole, force field.")
        .link("Challenges", challenges, "Survival waves and zombies, treasure hunt, speed bomb and bounty contracts.")
        .link("Jobs", jobsM, "Police officer, firefighter, paramedic, taxi driver, courier and car delivery, paid in cash.")
        .link("Object Editor", objectsM, "Place any of the game's 11,000+ objects: ramps, barriers, containers, furniture. Move, turn, save scenes.")
        .link("Mission", mission, "Controls for the current mission.");

    // ---- Teleport & Map ----
    ui::get(map).title = "Teleport & Map";
    ui::get(map)
        .link("Teleport & Bookmarks", marks, "Waypoint, coordinates, saved places, teleport forward, nearest vehicle.")
        .link("Location Catalogue", locs, "1,400+ named places by region, district or distance.");

    // ---- ESP & Camera ----
    ui::get(camera).title = "ESP & Camera";
    ui::get(camera)
        .link("ESP & Radar", visualsM, "People and vehicle ESP, loot, radar, crosshair and info panel.")
        .link("Free Camera", creator, "Free camera flight, ghost observer and saved camera spots.")
        .link("First Person", firstPerson, "The game's own first-person view, on foot and in vehicles.");
    wsport::screenRows(camera);
    wsport::missionRows(mission);
    wsport2::missionRows(mission);
    wsport2::weatherRows(timeM);
    wsport2::teleportRows(marks);

    // ---- Quick Actions extras ----
    quickAction(quick, marks, "Teleport to Waypoint", "Teleport to Waypoint", "Travel to your map waypoint.");
    quickAction(quick, marks, "Enter Nearest Vehicle", "Enter Nearest Vehicle", "Puts you in the nearest vehicle.");

    // ---- Home ----
    navigation::buildMenu();  // Search Commands and Favorites come first
    ui::get(home)
        .link("Quick Actions", quick, "Heal, repair, clear wanted level, teleport, cheat presets, turn everything off.")
        .link("Player", playerM, "Health, movement, wanted level, money, clothes and model.")
        .link("Weapons", weaponsM, "Weapons, loadouts, ammo, gun modes, silent aim, vehicle gun, airstrikes.")
        .link("Vehicles", garage, "Spawn, repair, tune, drive tricks, autopilot and time trials.")
        .link("World", environment, "Weather and time, traffic, NPCs, bodyguards, chaos.")
        .link("Stream Mode (TikTok & Twitch)", liveM, "Viewers of your TikTok LIVE or Twitch stream set off effects with gifts, bits, subs, likes and chat votes; Auto-Chaos without a stream.")
        .link("Achievements", achievementsM, "32 achievements for driving, stunts, challenges and streams, with points and popups.")
        .link("Teleport & Map", map, "Waypoint, bookmarks and the location catalogue.")
        .link("ESP & Camera", camera, "ESP, radar, free camera, first person, hide the game HUD.")
        .link("Settings", settingsM, "Controls, appearance, hotkeys and diagnostics.")
        .action("Telegram: WorkshopVI", "News, new versions and betas first, help and votes on new features. Opens t.me/WorkshopVI in your browser.", [] {
            ShellExecuteW(nullptr, L"open", L"https://t.me/WorkshopVI", nullptr, nullptr, SW_SHOWNORMAL);
            util::notify("Telegram channel opened in your browser");
        })
        .val([] { return std::string("t.me/WorkshopVI"); });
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
    settingsm::steadyPictureLog();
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

    util::toast("News and betas first: t.me/WorkshopVI (main menu > Telegram)");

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
            extras::tick(now);
            wsport::tick(now);
            wsport2::tick(now);
            wsport3::tick(now);
            modes::tick(now);
            fun2::tick(now);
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
            extras::draw();
            modes::draw();
            live::draw();
            achievements::draw();
            taxi::draw();
            police::draw();
            objects::draw();
            jobs2::draw();
            drive::draw();
            performance::stamp(2);
            settingsm::tick(now);
            updates::tick(now);
            live::tick(now);
            achievements::tick(now);
            taxi::tick(now);
            police::tick(now);
            objects::tick(now);
            jobs2::tick(now);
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
        settingsm::steadyPictureAtLoad();  // before larp places its window (see settings.cpp)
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
