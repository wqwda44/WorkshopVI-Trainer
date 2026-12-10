// Workshop Trainer - extras for the world around you: area actions (explode, launch, burst tyres...), Meteor Shower,
// Black Hole, Earthquake, Bouncy Cars, Hurricane, Florida Man, Road Rage and Force Field.
#include "workshop_extras_internal.hpp"

namespace extras {
namespace {
using namespace detail;

float g_chaosRadius = 50.f;
bool g_meteors = false, g_blackHole = false, g_quake = false, g_bouncy = false;
double g_nextMeteor = 0, g_nextChaos = 0;

std::vector<Vehicle> areaVehicles() {
    std::vector<Vehicle> out;
    if (!game::exists(game::me())) return out;
    const Vector3 c = game::coords(game::me());
    for (const Vehicle& v : game::nearbyVehicles(g_chaosRadius, 80))
        if (game::exists(v) && !keptVehicle(v) && game::dist(game::coords(v), c) <= g_chaosRadius) out.push_back(v);
    return out;
}

std::vector<Ped> areaPeds() {
    std::vector<Ped> out;
    if (!game::exists(game::me())) return out;
    const Vector3 c = game::coords(game::me());
    for (const Ped& p : game::nearbyPeds(g_chaosRadius, 80))
        if (game::exists(p) && !keptPed(p) && game::dist(game::coords(p), c) <= g_chaosRadius) out.push_back(p);
    return out;
}

void meteorTick(double now) {
    if (now < g_nextMeteor) return;
    g_nextMeteor = now + rnd(0.35f, 0.9f);
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const Vector3 c = game::coords(me);
    const float ang = rnd(0.f, 6.2831853f), d = rnd(18.f, std::max(25.f, g_chaosRadius + 20.f));
    Vector3 at = game::vec(c.x + std::cos(ang) * d, c.y + std::sin(ang) * d, c.z + 30.f);
    float gz = 0;
    if (game::groundZ(at, &gz)) at.z = gz; else at.z = c.z;
    FIRE::ADD_EXPLOSION(at, 0, 1.5f, TRUE, FALSE, 1.0f);
}

void chaosTick(double now) {
    if (now < g_nextChaos) return;
    g_nextChaos = now + 0.15;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const Vector3 hole = game::offset(me, 0.f, 25.f, 8.f);
    for (const Vehicle& v : areaVehicles()) {
        if (g_blackHole) {
            const Vector3 at = game::coords(v);
            float dx = hole.x - at.x, dy = hole.y - at.y, dz = hole.z - at.z;
            const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (l > 2.f) {
                const float s = std::min(25.f, 4.f + l * 0.6f) / l;
                ENTITY::SET_ENTITY_VELOCITY(v, game::vec(dx * s, dy * s, dz * s));
            }
        } else if (g_quake) {
            if (rnd(0.f, 1.f) < 0.35f) ENTITY::SET_ENTITY_VELOCITY(v, game::vec(rnd(-2.5f, 2.5f), rnd(-2.5f, 2.5f), rnd(1.0f, 3.5f)));
        } else if (g_bouncy) {
            if (rnd(0.f, 1.f) < 0.06f) ENTITY::SET_ENTITY_VELOCITY(v, game::vec(0, 0, rnd(6.f, 11.f)));
        }
    }
}

// Runs an action on every vehicle and/or ped in the chaos radius, then says how many. `done` is English: the
// notification's format is translated, its %s argument is not, so it goes through ru() here.
void forArea(const char* done, const std::function<void(const Vehicle&)>& onVeh, const std::function<void(const Ped&)>& onPed) {
    int n = 0;
    if (onVeh) for (const Vehicle& v : areaVehicles()) { onVeh(v); ++n; }
    if (onPed) for (const Ped& p : areaPeds()) { onPed(p); ++n; }
    util::notify("%s: %d", ru(done).c_str(), n);
}

// ---- Hurricane: the game's hurricane weather, a gale, lightning, and traffic pushed by the wind ----
bool g_hurricane = false;
double g_nextGust = 0, g_nextBolt = 0;
float g_windAng = 0;

void hurricaneSet(bool on) {
    if (on) {
        weather::applyName("am_hurricane");
        MISC::SET_WIND_SPEED(12.f);
        g_windAng = rnd(0.f, 6.2831853f);
        MISC::SET_WIND_DIRECTION(g_windAng);
        util::notify("Hurricane warning: get indoors");
    } else {
        weather::backToNormal();
    }
}

void hurricaneTick(double now) {
    if (now >= g_nextBolt) { g_nextBolt = now + rnd(3.f, 9.f); MISC::FORCE_LIGHTNING_FLASH(); }
    if (now < g_nextGust) return;
    g_nextGust = now + 0.2;
    g_windAng += 0.004f;
    const float gust = 0.6f + 0.4f * std::sin(float(now) * 0.7f);
    const float wx = std::cos(g_windAng), wy = std::sin(g_windAng);
    const Vector3 c = game::coords(game::me());
    for (const Vehicle& v : game::nearbyVehicles(80.f, 60)) {
        if (!game::exists(v) || keptVehicle(v) || game::dist(game::coords(v), c) > 80.f) continue;
        if (ENTITY::GET_ENTITY_SPEED(v) > 25.f) continue;
        const Vector3 vel = velocityOf(v);
        ENTITY::SET_ENTITY_VELOCITY(v, game::vec(vel.x + wx * 1.4f * gust, vel.y + wy * 1.4f * gust, vel.z + (rnd(0.f, 1.f) < 0.05f ? 3.f : 0.f)));
    }
}

// ---- Florida Man: every 25-45 s something very Florida happens near you, with a headline ----
bool g_floridaMan = false;
double g_nextFM = 0;

uint64_t gatorKey() {
    std::vector<uint64_t> keys;
    for (const models::Model& m : models::list(models::PEDS))
        if (m.state != -1 && m.name.find("alligator") != std::string::npos) keys.push_back(m.key);
    if (keys.empty()) return 0;
    return pick(keys);
}

bool floridaManEvent(int kind) {
    const Ped me = game::me();
    const Vector3 c = game::coords(me);
    std::vector<Vehicle> cars;
    for (const Vehicle& v : game::nearbyVehicles(70.f, 60))
        if (game::exists(v) && !keptVehicle(v) && game::dist(game::coords(v), c) > 12.f) cars.push_back(v);
    std::vector<Ped> crowd;
    for (const Ped& q : game::nearbyPeds(60.f, 60))
        if (game::exists(q) && !keptPed(q) && !PED::IS_PED_DEAD_OR_DYING(q, TRUE)) crowd.push_back(q);
    switch (kind) {
    case 0:
        if (cars.empty()) return false;
        ENTITY::SET_ENTITY_VELOCITY(pick(cars), game::vec(rnd(-3, 3), rnd(-3, 3), 22.f));
        util::notify("FLORIDA MAN: local man tests if a car can fly. It can, briefly");
        return true;
    case 1:
        if (cars.empty()) return false;
        FIRE::START_SCRIPT_FIRE(game::coords(pick(cars)), 6.f, Any(0), 1.0f, 0);
        util::notify("FLORIDA MAN: barbecue moved onto a parked car \"for the vibes\"");
        return true;
    case 2: {
        if (crowd.size() < 2) return false;
        const Ped a = pick(crowd);
        Ped b = pick(crowd);
        for (int i = 0; i < 6 && b == a; ++i) b = pick(crowd);
        if (a == b) return false;
        TASK::TASK_COMBAT_PED(a, b, 0, 0, 0, 0);
        TASK::TASK_COMBAT_PED(b, a, 0, 0, 0, 0);
        util::notify("FLORIDA MAN: two locals settle a parking dispute the old way");
        return true;
    }
    case 3: {
        const uint64_t key = gatorKey();
        if (!key || jobs::busy()) return false;
        jobs::post("Florida Man", [key] {
            const Vector3 at = game::offset(game::me(), rnd(-8.f, 8.f), rnd(12.f, 18.f), 0.f);
            float gz = 0;
            const Vector3 pos = game::vec(at.x, at.y, game::groundZ(at, &gz) ? gz + 0.5f : at.z);
            if (!game::loadModel(key, 5000)) return;
            Ped g;
            game::createPed(key, pos, rnd(0.f, 6.2831853f), &g);
            game::releaseModel(key);
        });
        util::notify("FLORIDA MAN: pet alligator \"just wanted to say hi\"");
        return true;
    }
    case 4:
        if (cars.size() < 3) return false;
        for (const Vehicle& v : cars) VEHICLE::SET_VEHICLE_ALARM(v, TRUE);
        util::notify("FLORIDA MAN: every car alarm on the block goes off at once. Nobody knows why");
        return true;
    case 5: {
        std::vector<Vehicle> distant;
        for (const Vehicle& v : cars) if (game::dist(game::coords(v), c) > 25.f) distant.push_back(v);
        if (distant.empty()) return false;
        VEHICLE::EXPLODE_VEHICLE(pick(distant), TRUE, FALSE, Entity{});
        util::notify("FLORIDA MAN: fireworks stored in a car trunk \"for safety\"");
        return true;
    }
    case 6: {
        const float ang = rnd(0.f, 6.2831853f);
        Vector3 at = game::vec(c.x + std::cos(ang) * 30.f, c.y + std::sin(ang) * 30.f, c.z);
        float gz = 0;
        if (game::groundZ(at, &gz)) at.z = gz;
        MISC::FORCE_LIGHTNING_FLASH();
        FIRE::ADD_EXPLOSION(at, 0, 1.0f, TRUE, FALSE, 1.0f);
        util::notify("FLORIDA MAN: man challenges lightning to a duel. Lightning wins");
        return true;
    }
    default:
        if (crowd.size() < 3) return false;
        for (const Ped& q : crowd) TASK::TASK_FLEE_PED(q, me, 0, 0);
        util::notify("FLORIDA MAN: you were recognised. Everyone runs");
        return true;
    }
}

void floridaManTick(double now) {
    if (g_nextFM == 0) g_nextFM = now + 8.0;  // the first one soon after switching on
    if (now < g_nextFM) return;
    g_nextFM = now + rnd(25.f, 45.f);
    const int first = std::uniform_int_distribution<int>(0, 7)(rng());
    for (int i = 0; i < 8; ++i)
        if (floridaManEvent((first + i) % 8)) return;
}

// ---- Road Rage: drivers around you turn their cars on you ----
bool g_roadRage = false;
double g_nextRage = 0;
std::vector<Ped> g_ragers;

void roadRageTick(double now) {
    if (now < g_nextRage) return;
    g_nextRage = now + 2.0;
    const Vector3 c = game::coords(game::me());
    int n = 0;
    for (const Vehicle& v : game::nearbyVehicles(90.f, 40)) {
        if (n >= 6) break;
        if (!game::exists(v) || keptVehicle(v)) continue;
        const Ped d = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
        if (!d.valid() || !game::exists(d) || keptPed(d) || PED::IS_PED_DEAD_OR_DYING(d, TRUE)) continue;
        TASK::TASK_VEHICLE_DRIVE_TO_COORD(d, v, c, 32.f, 1, Hash(uint32_t(game::modelOf(v))), kDriveStyleRushed, 1.f, 1.f);
        if (std::find(g_ragers.begin(), g_ragers.end(), d) == g_ragers.end()) g_ragers.push_back(d);
        ++n;
    }
}

void calmRagers() {
    for (const Ped& d : g_ragers) {
        if (!game::exists(d)) continue;
        Vehicle v = Vehicle{};
        for (const Vehicle& cand : game::vehiclesNear(d, 8))
            if (Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(cand, -1)) == d) { v = cand; break; }
        if (v.valid()) TASK::TASK_VEHICLE_DRIVE_WANDER(d, v, 15.f, Hash(kDriveStyleNormal), FALSE);
    }
    g_ragers.clear();
}

// ---- Force Field: vehicles that come close are thrown away from you ----
bool g_forceField = false;
float g_ffRadius = 8.f;
double g_nextFF = 0;

void forceFieldTick(double now) {
    if (now < g_nextFF) return;
    g_nextFF = now + 0.05;
    const Vector3 c = game::coords(game::me());
    for (const Vehicle& v : game::nearbyVehicles(g_ffRadius + 10.f, 40)) {
        if (!game::exists(v) || keptVehicle(v)) continue;
        const Vector3 at = game::coords(v);
        float dx = at.x - c.x, dy = at.y - c.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > g_ffRadius || d < 0.1f) continue;
        const float push = 14.f + (g_ffRadius - d) * 3.f;
        ENTITY::SET_ENTITY_VELOCITY(v, game::vec(dx / d * push, dy / d * push, 4.f));
    }
}
}  // namespace

namespace detail::chaos {
void tick(double now) {
    if (g_meteors && game::nativeOk(kExplosion)) meteorTick(now);
    if ((g_blackHole || g_quake || g_bouncy) && game::nativeOk(kVelocity)) chaosTick(now);
    if (g_hurricane) hurricaneTick(now);
    if (g_floridaMan) floridaManTick(now);
    if (g_roadRage) roadRageTick(now);
    if (g_forceField) forceFieldTick(now);
}

void reset() {
    g_meteors = g_blackHole = g_quake = g_bouncy = false;
    if (g_hurricane) hurricaneSet(false);
    if (g_roadRage) calmRagers();
    g_hurricane = g_floridaMan = g_roadRage = g_forceField = false;
}
}  // namespace detail::chaos

int buildChaos() {
    settingsm::keepFloat("x_chaos_radius", &g_chaosRadius, 10.f, 150.f);
    int id = ui::create("Chaos & Fun");
    ui::Menu& m = ui::get(id);
    m.real("Chaos Radius", &g_chaosRadius, 10.f, 150.f, 5.f, "%.0f m",
           "How far around you the actions below reach. You, your bodyguards and your vehicles are always left alone.");
    m.action("Explode Nearby Vehicles", "Blows up every vehicle around you.", [] {
        forArea("Vehicles exploded", [](const Vehicle& v) { VEHICLE::EXPLODE_VEHICLE(v, TRUE, FALSE, Entity{}); }, {});
    });
    needs(m, {kExplodeVeh});
    m.action("Launch Nearby Vehicles", "Throws every vehicle around you into the air.", [] {
        forArea("Vehicles launched", [](const Vehicle& v) { ENTITY::SET_ENTITY_VELOCITY(v, game::vec(rnd(-3, 3), rnd(-3, 3), rnd(15.f, 25.f))); }, {});
    });
    needs(m, {kVelocity});
    m.action("Burst Nearby Tyres", "Pops every tyre of the vehicles around you.", [] {
        forArea("Vehicles with burst tyres", [](const Vehicle& v) { for (int t = 0; t < 8; ++t) VEHICLE::SET_VEHICLE_TYRE_BURST(v, t, TRUE, 1000.f); }, {});
    });
    needs(m, {kTyreBurst});
    m.action("Set Off Car Alarms", "Every vehicle around you starts its alarm.", [] {
        forArea("Alarms", [](const Vehicle& v) { VEHICLE::SET_VEHICLE_ALARM(v, TRUE); }, {});
    });
    needs(m, {kAlarm});
    m.action("Set Nearby Peds on Fire", "Starts a fire at the feet of everyone around you.", [] {
        forArea("Peds set on fire", {}, [](const Ped& p) { FIRE::START_SCRIPT_FIRE(game::coords(p), 2.f, Any(0), 1.0f, 0); });
    });
    m.action("Kill Nearby Peds", "Everyone around you drops dead (not you, players or your bodyguards).", [] {
        forArea("Peds killed", {}, [](const Ped& p) { ENTITY::SET_ENTITY_HEALTH(p, 0, Entity{}, FALSE, FALSE); });
    });
    m.toggle("Meteor Shower", &g_meteors, "Explosions keep landing around you (never closer than 18 m).");
    needs(m, {kExplosion});
    m.toggle("Black Hole", &g_blackHole, "Pulls every vehicle around you into a spinning cluster 25 m ahead of you.", [] {
        if (g_blackHole) { g_quake = false; g_bouncy = false; }
    });
    needs(m, {kVelocity});
    m.toggle("Earthquake", &g_quake, "Vehicles around you shake and hop.", [] {
        if (g_quake) { g_blackHole = false; g_bouncy = false; }
    });
    needs(m, {kVelocity});
    m.toggle("Bouncy Cars", &g_bouncy, "Vehicles around you jump now and then.", [] {
        if (g_bouncy) { g_blackHole = false; g_quake = false; }
    });
    needs(m, {kVelocity});
    m.action("Stop All Chaos", "Switches Meteor Shower, Black Hole, Earthquake and Bouncy Cars off.", [] {
        g_meteors = g_blackHole = g_quake = g_bouncy = false;
        util::notify("Chaos stopped");
    });
    return id;
}

void chaosRows(int menu) {
    settingsm::keepFloat("x_force_field_m", &g_ffRadius, 4.f, 25.f);
    ui::Menu& m = ui::get(menu);
    m.toggle("Hurricane", &g_hurricane, "The game's hurricane weather, a gale, lightning, and traffic pushed around by the wind. "
             "Switching it off hands the weather back to the game.", [] { hurricaneSet(g_hurricane); });
    m.toggle("Florida Man", &g_floridaMan, "Every 25-45 seconds something very Florida happens near you, with a headline: flying "
             "cars, a brawl over parking, a pet alligator, exploding trunks...", [] { g_nextFM = 0; });
    m.toggle("Road Rage", &g_roadRage, "Drivers around you turn their cars on you. Switching it off sends them on their way.", [] {
        if (!g_roadRage) calmRagers();
    });
    needs(m, {kDriveTo});
    m.toggle("Force Field", &g_forceField, "Vehicles that come close are thrown away from you.");
    needs(m, {kVelocity});
    m.real("Force Field Radius", &g_ffRadius, 4.f, 25.f, 1.f, "%.0f m", "How close a vehicle may come.");
}

}  // namespace extras
