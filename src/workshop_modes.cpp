// Workshop Trainer - game modes (0.11.0): Survival Waves, Treasure Hunt, Stunt Tracker, Kill Cam, Weather Roulette,
// Fan Club. Built on natives and helpers the trainer already uses; nothing here writes game memory.
#include "kerosene.h"
#include "workshop_achievements.hpp"
#include "workshop_language.hpp"

#include <cstring>
#include <random>

namespace modes {
namespace {

std::mt19937 g_rng{std::random_device{}()};
float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }
std::string ru(const char* s) { return workshop::russian(s); }

const uint64_t* raw(uint64_t id, std::initializer_list<uint64_t> cells) {
    if (!game::nativeOk(id)) return nullptr;
    nativeInit(id);
    for (uint64_t c : cells) nativePush64(c);
    return nativeCall();
}
bool yes(const uint64_t* r) { return r && (r[0] & 0xFF) != 0; }

// natives (worldsmith by worldsmithh's ids for the hostile set-up, as in workshop_worldsmith_port2.cpp)
constexpr uint64_t kRelGroup = 0x7D62226D37F58B53ull, kBlockEvents = 0x9268240B607556B2ull, kCombatInfo = 0x65906998C42CE8FFull,
                   kCombat = 0xF8453B7B0E991B7Bull, kKeepTask = 0xF043FD1068E2C789ull, kMission = 0xF7D1A79123E63D77ull,
                   kRegisterTarget = 0x05CB045DD0DA2651ull, kIsCop = 0xCC532654BF7AE433ull, kIsHuman = 0x566D8862467FF9E2ull;

void banner(const std::string& line, uint32_t rgba, float y) {
    const float w = ui::PX(600), h = ui::PY(38);
    ui::rect(0.5f - w * 0.5f, y, w, h, 0x0A0713C8);
    ui::rect(0.5f - w * 0.5f, y, w, ui::PY(2), rgba);
    ui::text(line, 0.5f, y + h * 0.5f, 0.026f, rgba, 1);
}

bool kept(const Ped& p) {
    return p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p);
}

// ================= Survival Waves =================
bool g_survival = false;
int g_survivalStyle = 0;  // 0 gangs, 1 zombies (1.2.0)
bool g_zombies = false;   // the style of the run going on
int g_wave = 0, g_kills = 0, g_bestWave = 0;
double g_nextWave = 0;
bool g_spawning = false;
std::vector<Ped> g_foes, g_fallen;  // fallen: dead, counted, removed when the next wave comes

uint64_t foeModel() {
    std::vector<uint64_t> keys;
    for (const Ped& p : game::nearbyPeds(80.f, 64))
        if (game::exists(p) && !kept(p) && !yes(raw(kIsCop, {p.a, p.b})) && (!game::nativeOk(kIsHuman) || yes(raw(kIsHuman, {p.a, p.b}))))
            keys.push_back(game::modelOf(p));
    if (keys.empty())
        for (const models::Model& m : models::list(models::PEDS))
            if (m.state == 1 && m.category.find("Civilian") != std::string::npos) keys.push_back(m.key);
    if (keys.empty()) return 0;
    return keys[std::uniform_int_distribution<size_t>(0, keys.size() - 1)(g_rng)];
}

void waveJob(int wave, uint64_t key) {
    const Ped me = game::me();
    if (!game::exists(me) || !game::loadModel(key, 6000)) { g_spawning = false; return; }
    // Zombies: more of them, from closer, unarmed (they come at you with their fists) and three times as tough.
    const int n = g_zombies ? std::min(30, 4 + wave * 3) : std::min(20, 2 + wave * 2);
    const Vector3 c = game::coords(me);
    for (int i = 0; i < n && g_survival; ++i) {
        const float a = rnd(0.f, 6.2831853f), r = g_zombies ? rnd(22.f, 40.f) : rnd(35.f, 55.f);
        Vector3 at = game::vec(c.x + r * std::cos(a), c.y + r * std::sin(a), c.z);
        float gz = 0;
        at.z = game::groundZ(at, &gz) ? gz + 1.f : c.z;
        Ped p;
        if (!game::createPed(key, at, 0.f, &p) || !p.valid()) continue;
        raw(kMission, {p.a, p.b, 1, 1});
        raw(kRelGroup, {p.a, p.b, util::joaat("rel_player_enemy")});
        raw(kBlockEvents, {p.a, p.b, 1});
        raw(kCombatInfo, {p.a, p.b, util::joaat("aggressive")});
        if (g_zombies) {
            const int hp = 300 + std::min(wave, 10) * 30;
            ENTITY::SET_ENTITY_MAX_HEALTH(p, hp);
            ENTITY::SET_ENTITY_HEALTH(p, hp, Entity{}, FALSE, FALSE);
        } else {
            game::giveWeaponSet(p, wave >= 4 ? 2 : 1);
        }
        raw(kRegisterTarget, {p.a, p.b, me.a, me.b, 1});
        raw(kCombat, {p.a, p.b, me.a, me.b, 0, 0, 0xFFFFFFFF, 0});
        raw(kKeepTask, {p.a, p.b, 1});
        g_foes.push_back(p);
    }
    game::releaseModel(key);
    g_spawning = false;
}

void endSurvival(const char* why) {
    for (Ped p : g_foes) if (game::exists(p)) game::deleteEntity(p);
    for (Ped p : g_fallen) if (game::exists(p)) game::deleteEntity(p);
    g_foes.clear();
    g_fallen.clear();
    g_bestWave = std::max(g_bestWave, g_wave);
    if (why) util::notify("%s: wave %d, %d kills (best wave %d)", workshop::russian(why).c_str(), g_wave, g_kills, g_bestWave);
    g_survival = false;
}

void survivalTick(double now) {
    const Ped me = game::me();
    if (PED::IS_PED_DEAD_OR_DYING(me, TRUE)) return endSurvival("Survival over");
    int alive = 0;
    for (auto it = g_foes.begin(); it != g_foes.end();) {
        if (!game::exists(*it)) { it = g_foes.erase(it); continue; }
        if (PED::IS_PED_DEAD_OR_DYING(*it, TRUE)) {
            ++g_kills;
            achievements::add(workshop::ach::Stat::SurvivalKills);
            if (g_zombies) achievements::add(workshop::ach::Stat::ZombieKills);
            g_fallen.push_back(*it);
            it = g_foes.erase(it);
            continue;
        }
        ++alive;
        ++it;
    }
    if (alive || g_spawning) return;
    if (g_nextWave == 0) { g_nextWave = now + (g_wave == 0 ? 3.0 : 8.0); return; }
    if (now < g_nextWave || jobs::busy()) return;
    const uint64_t key = foeModel();
    if (!key) return endSurvival("No one to copy for enemies here");
    g_nextWave = 0;
    for (Ped p : g_fallen) if (game::exists(p)) game::deleteEntity(p);
    g_fallen.clear();
    ++g_wave;
    achievements::add(workshop::ach::Stat::SurvivalWave, g_wave);
    g_spawning = true;
    const int wave = g_wave;
    jobs::post("Survival wave", [wave, key] { waveJob(wave, key); });
    util::notify("Wave %d", g_wave);
}

// ================= Treasure Hunt =================
struct Treasure { Vector3 at; bool got; int blip; };
std::vector<Treasure> g_treasure;
double g_huntEnd = 0, g_huntStart = 0, g_bestHunt = 0;

void stopHunt() {
    for (Treasure& t : g_treasure) engine::blips::remove(t.blip);
    g_treasure.clear();
}

void startHunt() {
    stopHunt();
    const Vector3 c = game::coords(game::me());
    for (int i = 0; i < 8; ++i) {
        const float a = rnd(0.f, 6.2831853f), r = rnd(150.f, 600.f);
        Vector3 at = game::vec(c.x + r * std::cos(a), c.y + r * std::sin(a), c.z);
        float gz = 0;
        if (game::groundZ(at, &gz)) at.z = gz;
        int b = 0;
        if (engine::blips::available()) {
            engine::Vec3 v{at.x, at.y, at.z};
            b = engine::blips::addAt(v, util::joaat("blip_style_objective"));
        }
        g_treasure.push_back({at, false, b});
    }
    g_huntStart = util::now();
    g_huntEnd = g_huntStart + 300.0;
    util::notify("Treasure hunt: 8 treasures on your map, 5 minutes");
}

void huntTick(double now) {
    if (g_treasure.empty()) return;
    const Vector3 me = game::coords(game::me());
    int left = 0;
    for (Treasure& t : g_treasure) {
        if (t.got) continue;
        const float dx = t.at.x - me.x, dy = t.at.y - me.y;
        if (dx * dx + dy * dy < 7.f * 7.f) {
            t.got = true;
            achievements::add(workshop::ach::Stat::Treasures);
            engine::blips::remove(t.blip);
            util::notify("Treasure found!");
        } else {
            ++left;
        }
    }
    if (!left) {
        const double took = now - g_huntStart;
        if (g_bestHunt == 0 || took < g_bestHunt) g_bestHunt = took;
        util::notify("All treasures found in %.0f s (best %.0f s)", took, g_bestHunt);
        stopHunt();
    } else if (now > g_huntEnd) {
        util::notify("Time's up: %d treasures left", left);
        stopHunt();
    }
}

// ================= Stunt Tracker =================
bool g_stunts = false;
Vehicle g_stuntVeh{};
bool g_inAir = false;
double g_airStart = 0, g_groundSince = 0, g_showUntil = 0;
Vector3 g_takeoff{};
float g_lastRoll = 0, g_lastPitch = 0, g_spin = 0, g_peak = 0;
std::string g_stuntText;
float g_bestDist = 0;

// Units of GET_ENTITY_ROTATION on this build, learnt from what it returns: an angle over 6.5 can only be degrees.
// Not game::rotIsDegrees(), which is learnt from the camera and may differ. Until a big angle is seen, radians;
// a car's heading leaves ±6.5 within moments of driving, and a flip in degrees always does.
bool g_entityDegrees = false;
float rotPeriod(const Vector3& rot) {
    if (!g_entityDegrees && (std::fabs(rot.x) > 6.5f || std::fabs(rot.y) > 6.5f || std::fabs(rot.z) > 6.5f)) {
        g_entityDegrees = true;
        util::log("modes: entity rotation is in degrees");
    }
    return g_entityDegrees ? 360.f : 6.2831853f;
}

float wrapDelta(float d, float period) {
    while (d > period * 0.5f) d -= period;
    while (d < -period * 0.5f) d += period;
    return d;
}

void stuntTick(double now) {
    const Vehicle v = game::vehicle();
    if (!v.valid()) { g_inAir = false; return; }
    const bool air = ENTITY::IS_ENTITY_IN_AIR(v) != FALSE;
    const Vector3 rot = ENTITY::GET_ENTITY_ROTATION(v, 2), pos = game::coords(v);
    const float period = rotPeriod(rot);
    if (air && !g_inAir) {
        g_inAir = true;
        g_airStart = now;
        g_takeoff = pos;
        g_peak = pos.z;
        g_spin = 0;
        g_lastRoll = rot.y;
        g_lastPitch = rot.x;
        g_groundSince = 0;
        return;
    }
    if (!g_inAir) return;
    g_peak = std::max(g_peak, pos.z);
    g_spin += std::fabs(wrapDelta(rot.y - g_lastRoll, period)) + std::fabs(wrapDelta(rot.x - g_lastPitch, period));
    g_lastRoll = rot.y;
    g_lastPitch = rot.x;
    if (air) { g_groundSince = 0; return; }
    if (g_groundSince == 0) { g_groundSince = now; return; }
    if (now - g_groundSince < 0.2) return;
    g_inAir = false;
    const double airTime = g_groundSince - g_airStart;
    if (airTime < 0.7) return;
    const float dx = pos.x - g_takeoff.x, dy = pos.y - g_takeoff.y, dist = std::sqrt(dx * dx + dy * dy);
    const int flips = int(g_spin / period + 0.25f);
    const bool record = dist > g_bestDist;
    if (record) g_bestDist = dist;
    g_stuntText = util::fmt(ru("STUNT: %.1f s in the air  |  %.0f m  |  %.0f m high  |  %d flips%s").c_str(), airTime, dist,
                            g_peak - g_takeoff.z, flips, record ? ru("  |  NEW RECORD").c_str() : "");
    g_showUntil = now + 4.0;
    util::log("modes: stunt %.1f s, %.0f m, %d flips", airTime, dist, flips);
}

// ================= Kill Cam =================
bool g_killCam = false, g_slowed = false;
double g_slowUntil = 0;
Ped g_watch{};

void killCamTick(double now) {
    if (g_slowed && now >= g_slowUntil) { MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }
    const Ped p = game::recentAimedPed(1.5);
    if (p.valid() && game::exists(p) && !PED::IS_PED_DEAD_OR_DYING(p, TRUE)) g_watch = p;
    if (g_watch.valid() && game::exists(g_watch) && PED::IS_PED_DEAD_OR_DYING(g_watch, TRUE)) {
        g_watch = Ped{};
        MISC::SET_TIME_SCALE(0.25f);
        g_slowed = true;
        g_slowUntil = now + 1.4;
    }
}

// ================= Weather Roulette =================
const char* const kRoulette[] = {"am_clear", "am_sunny", "am_scattered_clouds", "am_mixed_heavy", "am_overcast", "am_haze",
                                 "am_misty", "am_fog", "am_seafog", "am_drizzle", "am_rain", "am_heavyrain",
                                 "am_thunder_lightning", "am_thunder_storm", "am_tropical_storm", "am_hurricane", "sandstorm"};
bool g_roulette = false;
int g_rouletteEvery = 1;  // index into {30, 60, 120, 300} s
const int kEvery[4] = {30, 60, 120, 300};
double g_nextWeather = 0;

void rouletteTick(double now) {
    if (now < g_nextWeather) return;
    g_nextWeather = now + kEvery[g_rouletteEvery];
    const char* w = kRoulette[std::uniform_int_distribution<int>(0, int(sizeof kRoulette / sizeof *kRoulette) - 1)(g_rng)];
    weather::applyName(w);
}

// ================= Fan Club =================
bool g_fans = false;
std::vector<Ped> g_fanList;
double g_nextFans = 0;

void fansTick(double now) {
    if (now < g_nextFans) return;
    g_nextFans = now + 3.0;
    const Ped me = game::me();
    g_fanList.erase(std::remove_if(g_fanList.begin(), g_fanList.end(), [](const Ped& p) { return !game::exists(p) || PED::IS_PED_DEAD_OR_DYING(p, TRUE); }), g_fanList.end());
    for (const Ped& p : game::nearbyPeds(30.f, 32)) {
        if (g_fanList.size() >= 10) break;
        if (!game::exists(p) || kept(p) || PED::IS_PED_DEAD_OR_DYING(p, TRUE) || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) continue;
        if (game::nativeOk(kIsHuman) && !yes(raw(kIsHuman, {p.a, p.b}))) continue;
        if (std::find(g_fanList.begin(), g_fanList.end(), p) != g_fanList.end()) continue;
        g_fanList.push_back(p);
    }
    for (size_t i = 0; i < g_fanList.size(); ++i) {
        const float a = 3.14159f * (0.6f + 0.8f * float(i) / std::max<size_t>(1, g_fanList.size() - 1)), r = 2.5f + float(i % 3);
        const Ped& p = g_fanList[i];
        raw(kBlockEvents, {p.a, p.b, 1});
        TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(p, me, game::vec(std::cos(a) * r, std::sin(a) * r, 0), 2.0f, -1, 1.5f, TRUE, FALSE, FALSE, FALSE, FALSE);
    }
}

void releaseFans() {
    for (const Ped& p : g_fanList) {
        if (!game::exists(p)) continue;
        raw(kBlockEvents, {p.a, p.b, 0});
        TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
    }
    g_fanList.clear();
}
}  // namespace

void challengeRows(int menu) {
    ui::get(menu)
        .toggle("Survival Waves", &g_survival, "Enemies come in waves from every side, each wave bigger and better armed. Your "
                "wave and kills are at the top of the screen; dying ends the run.", [] {
            if (g_survival) { g_wave = 0; g_kills = 0; g_nextWave = 0; g_foes.clear(); g_zombies = g_survivalStyle == 1; }
            else endSurvival(nullptr);
        })
        .list("Survival Enemies", &g_survivalStyle, {"Gangs", "Zombies"}, "Gangs: armed, with better guns from wave 4. Zombies: "
              "unarmed but three times as tough, many more of them and from closer. Takes effect from the next run.")
        .info("Best Wave", "Your best Survival Waves run this session.", [] { return std::to_string(g_bestWave); })
        .action("Start Treasure Hunt", "8 treasures are marked on your map, 150-600 m away. Reach them all within 5 minutes.", startHunt)
        .action("Stop Treasure Hunt", "Ends the hunt and removes the marks.", [] { stopHunt(); util::notify("Treasure hunt stopped"); })
        .info("Best Treasure Hunt", "Your fastest full hunt this session.", [] { return g_bestHunt > 0 ? util::fmt("%.0f s", g_bestHunt) : std::string("-"); });
}

void vehicleRows(int menu) {
    ui::get(menu).toggle("Stunt Tracker", &g_stunts, "Every jump in a vehicle is measured: time in the air, distance, height and "
                         "flips, with your record distance.");
}

void weaponRows(int menu) {
    ui::get(menu).toggle("Kill Cam", &g_killCam, "The game slows down for a moment when someone you aimed at goes down.", [] {
        if (!g_killCam && g_slowed) { MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }
    });
}

void worldRows(int menu) {
    settingsm::keepInt("x_roulette_every", &g_rouletteEvery, 0, 3);
    ui::get(menu)
        .toggle("Weather Roulette", &g_roulette, "The weather changes to a random one every so often, from sunshine to hurricanes. "
                "Switching it off hands the weather back to the game.", [] {
            if (g_roulette) g_nextWeather = 0; else weather::backToNormal();
        })
        .list("Roulette Every", &g_rouletteEvery, {"30 s", "1 min", "2 min", "5 min"}, "How often Weather Roulette changes the weather.");
}

void peopleRows(int menu) {
    ui::get(menu).toggle("Fan Club", &g_fans, "Up to 10 people around you drop everything and follow you around in a crowd.", [] {
        if (!g_fans) releaseFans();
    });
}

void tick(double now) {
    if (!game::exists(game::me())) return;
    if (g_survival) survivalTick(now);
    if (!g_treasure.empty()) huntTick(now);
    if (g_stunts) stuntTick(now);
    if (g_killCam || g_slowed) killCamTick(now);
    if (g_roulette) rouletteTick(now);
    if (g_fans) fansTick(now);
}

void draw() {
    if (ui::hidden()) return;
    const double now = util::now();
    float y = 0.125f;
    if (g_survival) {
        banner(util::fmt(ru(g_zombies ? "ZOMBIES: wave %d  |  %d left  |  %d kills" : "SURVIVAL: wave %d  |  %d left  |  %d kills").c_str(),
                         g_wave, int(g_foes.size()), g_kills),
               g_zombies ? 0x7CFF4FFF : 0xFF4FA3FF, y);
        y += 0.05f;
    }
    if (!g_treasure.empty()) {
        const Vector3 me = game::coords(game::me());
        int left = 0;
        float nearest = 1e9f;
        for (const Treasure& t : g_treasure) {
            if (t.got) continue;
            ++left;
            const float dx = t.at.x - me.x, dy = t.at.y - me.y;
            nearest = std::min(nearest, std::sqrt(dx * dx + dy * dy));
            Vector3 mark = t.at;
            mark.z += 2.f;
            float sx = 0, sy = 0;
            if (game::worldToScreen(mark, &sx, &sy)) {
                ui::rect(sx - ui::PX(8), sy - ui::PY(8), ui::PX(16), ui::PY(16), 0xFFC46BE0);
                ui::text(util::fmt("%.0f m", util::meters10(std::sqrt(dx * dx + dy * dy))), sx, sy - ui::PY(18), 0.02f, 0xFFC46BFF, 1);
            }
        }
        banner(util::fmt(ru("TREASURE: %d left  |  nearest %.0f m  |  %.0f s").c_str(), left, util::meters10(nearest), std::max(0.0, g_huntEnd - now)), 0xFFC46BFF, y);
        y += 0.05f;
    }
    if (now < g_showUntil) banner(g_stuntText, 0x35E8F0FF, y);
}

void reset() {
    if (g_survival) endSurvival(nullptr);
    stopHunt();
    g_stunts = false;
    g_killCam = false;
    if (g_slowed) { MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }
    if (g_roulette) { g_roulette = false; weather::backToNormal(); }
    if (g_fans) { g_fans = false; releaseFans(); }
}

}  // namespace modes
