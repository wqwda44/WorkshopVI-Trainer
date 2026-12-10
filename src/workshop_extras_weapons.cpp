// Workshop Trainer - extras for weapons: Silent Aim, Vehicle Gun (with its hidden magazine), Vehicle Rain, Ped Rain,
// Airstrikes, Gravity Gun and Bullet Time.
#include "workshop_extras_internal.hpp"

namespace extras {
namespace {
using namespace detail;

bool g_silentAim = false, g_vehicleGun = false, g_vehicleRain = false;
int g_aimTargets = 0;    // 0 everyone, 1 only peds fighting you
float g_aimFov = 0.10f;  // screen distance from the crosshair (0-1)
int g_aimDamage = 60;
float g_gunSpeed = 70.f;
double g_nextShot = 0, g_nextGun = 0, g_nextRain = 0;

std::vector<Vehicle> g_funVehs;  // made by Vehicle Gun / Vehicle Rain, oldest first
constexpr size_t kFunCap = 10;

struct Strike { double at; Vector3 pos; };
std::vector<Strike> g_strikes;

uint32_t weaponOf(const Ped& p) {
    alignas(16) uint64_t out[2] = {};
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, out, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool), as weapons.cpp
    return uint32_t(out[0]);
}

// The ped nearest the crosshair: on screen and within g_aimFov of its centre.
Ped aimTarget() {
    const Ped me = game::me();
    Ped best{};
    float bestD = g_aimFov;
    for (const Ped& p : game::nearbyPeds(120.f, 64)) {
        if (!game::exists(p) || keptPed(p) || PED::IS_PED_DEAD_OR_DYING(p, TRUE)) continue;
        if (g_aimTargets == 1 && !PED::IS_PED_IN_COMBAT(p, me)) continue;
        Vector3 at = game::coords(p);
        at.z += 0.5f;  // chest
        float sx = 0, sy = 0;
        if (!game::worldToScreen(at, &sx, &sy)) continue;
        const float d = std::sqrt((sx - 0.5f) * (sx - 0.5f) + (sy - 0.5f) * (sy - 0.5f));
        if (d < bestD) { bestD = d; best = p; }
    }
    return best;
}

void silentAimTick(double now, const Ped& me) {
    if (now < g_nextShot || !PED::IS_PED_SHOOTING(me)) return;
    g_nextShot = now + 0.12;
    const Ped t = aimTarget();
    if (!t.valid()) return;
    Vector3 to = game::coords(t);
    to.z += 0.5f;
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
    float dx = to.x - cam.x, dy = to.y - cam.y, dz = to.z - cam.z;
    const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (l < 0.5f) return;
    const float back = std::min(1.5f, l * 0.5f) / l;  // start just short of the target, so walls in between don't stop it
    const Vector3 from = game::vec(to.x - dx * back, to.y - dy * back, to.z - dz * back);
    MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, g_aimDamage, TRUE, weaponOf(me), me, TRUE, -1.0f, FALSE);
}

void pruneFun(size_t keep) {
    g_funVehs.erase(std::remove_if(g_funVehs.begin(), g_funVehs.end(), [](const Vehicle& v) { return !game::exists(v); }), g_funVehs.end());
    while (g_funVehs.size() > keep) {
        Vehicle v = g_funVehs.front();
        g_funVehs.erase(g_funVehs.begin());
        if (v != game::vehicle()) game::deleteEntity(v);
    }
}

// A random road vehicle the game accepts (no boats, aircraft, trains or trailers).
uint64_t randomCarKey() {
    std::vector<uint64_t> keys;
    for (const models::Model& m : models::list(models::VEHICLES)) {
        if (m.state != 1) continue;
        const std::string& c = m.category;
        if (c.find("Boat") != std::string::npos || c.find("Heli") != std::string::npos || c.find("Plane") != std::string::npos ||
            c.find("Train") != std::string::npos || c.find("Trailer") != std::string::npos || c.find("Captured") != std::string::npos)
            continue;
        keys.push_back(m.key);
    }
    if (keys.empty()) return 0;
    return pick(keys);
}

// Vehicle Gun and Vehicle Rain use a few models streamed in once, when one of them is switched on: streaming a new
// model for every shot took seconds. Released when both are off.
std::vector<uint64_t> g_pool;
bool g_poolLoading = false;
constexpr int kPoolSize = 4;

void ensurePool() {
    if (!g_pool.empty() || g_poolLoading || jobs::busy()) return;
    g_poolLoading = true;
    jobs::post("Loading cars", [] {
        const double t0 = util::now();
        for (int tries = 0; tries < kPoolSize * 3 && int(g_pool.size()) < kPoolSize; ++tries) {
            const uint64_t key = randomCarKey();
            if (!key || std::find(g_pool.begin(), g_pool.end(), key) != g_pool.end()) continue;
            if (game::loadModel(key, 5000)) g_pool.push_back(key);
            else game::releaseModel(key);
        }
        util::log("extras: %d car models streamed in for Vehicle Gun / Rain in %.2f s", int(g_pool.size()), util::now() - t0);
        g_poolLoading = false;
    });
}

void releasePool() {
    if (g_poolLoading) return;  // the job finishes first; released on a later tick
    for (uint64_t key : g_pool) game::releaseModel(key);
    g_pool.clear();
}

uint64_t poolKey() { return g_pool.empty() ? 0 : pick(g_pool); }

// Worker fiber: make a vehicle (its model already streamed in) at `pos`, then throw it with `vel`.
void spawnFun(uint64_t key, Vector3 pos, float heading, Vector3 vel) {
    if (!key) return;
    const double t0 = util::now();
    Vehicle v;
    const bool ok = game::createVehicle(key, pos, heading, &v);
    static int logged = 0;
    if (logged < 5) {
        ++logged;
        util::log("extras: fun vehicle 0x%016llX created %d in %.2f s", (unsigned long long)key, ok ? 1 : 0, util::now() - t0);
    }
    if (!ok || !v.valid()) return;
    ENTITY::SET_ENTITY_VELOCITY(v, vel);
    g_funVehs.push_back(v);
    pruneFun(kFunCap);
}

// Vehicle Gun magazine: three cars made ahead of time and parked 30 m under you, frozen, hidden and without
// collision (the way game.cpp hides your story character). A shot moves one to the muzzle and throws it, so it
// leaves at once; the game's own create takes 0.3-4.5 s, which is now spent refilling the magazine.
std::vector<Vehicle> g_mag;
bool g_magFilling = false;
constexpr size_t kMagSize = 3;

void parkHidden(const Vehicle& v) {
    const Vector3 c = game::coords(game::me());
    ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
    ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, game::vec(c.x, c.y, c.z - 30.f), TRUE, TRUE, FALSE, -1.0f);
}

void fillMag() {
    g_mag.erase(std::remove_if(g_mag.begin(), g_mag.end(), [](const Vehicle& v) { return !game::exists(v); }), g_mag.end());
    if (g_mag.size() >= kMagSize || g_magFilling || g_pool.empty() || jobs::busy()) return;
    const uint64_t key = poolKey();
    g_magFilling = true;
    jobs::post("Loading Vehicle Gun", [key] {
        const Vector3 c = game::coords(game::me());
        Vehicle v;
        if (game::createVehicle(key, game::vec(c.x, c.y, c.z - 30.f), 0.f, &v) && v.valid()) {
            parkHidden(v);
            g_mag.push_back(v);
        }
        g_magFilling = false;
    });
}

void emptyMag() {
    for (Vehicle v : g_mag)
        if (game::exists(v)) game::deleteEntity(v);
    g_mag.clear();
}

// Fires a magazine car; false when the magazine is empty.
bool fireFromMag() {
    while (!g_mag.empty()) {
        Vehicle v = g_mag.front();
        g_mag.erase(g_mag.begin());
        if (!game::exists(v)) continue;
        const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
        const Vector3 d = camDir();
        const Vector3 pos = game::vec(cam.x + d.x * 8.f, cam.y + d.y * 8.f, cam.z + d.z * 8.f);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, pos, TRUE, TRUE, FALSE, -1.0f);
        // Headings are in game::heading's units (what the game's heading getter returns), so the car points where it flies.
        ENTITY::SET_ENTITY_HEADING(v, std::atan2(-d.x, d.y));
        ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
        ENTITY::SET_ENTITY_COLLISION(v, TRUE, TRUE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(v, TRUE);
        ENTITY::SET_ENTITY_VELOCITY(v, game::vec(d.x * g_gunSpeed, d.y * g_gunSpeed, d.z * g_gunSpeed));
        g_funVehs.push_back(v);
        pruneFun(kFunCap);
        return true;
    }
    return false;
}

void vehicleGunTick(double now, const Ped& me) {
    ensurePool();
    fillMag();
    if (now < g_nextGun || !PED::IS_PED_SHOOTING(me)) return;
    if (fireFromMag()) { g_nextGun = now + 0.25; return; }
    if (jobs::busy()) return;
    const uint64_t key = poolKey();
    if (!key) return;
    g_nextGun = now + 0.3;
    jobs::post("Vehicle Gun", [key] {
        const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
        const Vector3 d = camDir();
        const Vector3 pos = game::vec(cam.x + d.x * 8.f, cam.y + d.y * 8.f, cam.z + d.z * 8.f);
        const float heading = std::atan2(-d.x, d.y);  // radians, the game's convention (0 = north)
        spawnFun(key, pos, heading, game::vec(d.x * g_gunSpeed, d.y * g_gunSpeed, d.z * g_gunSpeed));
    });
}

void vehicleRainTick(double now) {
    ensurePool();
    if (now < g_nextRain || jobs::busy()) return;
    const uint64_t key = poolKey();
    if (!key) return;
    g_nextRain = now + 1.2;
    jobs::post("Vehicle Rain", [key] {
        const Ped me = game::me();
        if (!game::exists(me)) return;
        const Vector3 c = game::coords(me);
        const float ang = rnd(0.f, 6.2831853f), d = rnd(10.f, 45.f);
        Vector3 pos = game::vec(c.x + std::cos(ang) * d, c.y + std::sin(ang) * d, c.z);
        float gz = 0;
        pos.z = (game::groundZ(pos, &gz) ? gz : c.z) + 35.f;
        spawnFun(key, pos, rnd(0.f, 6.2831853f), game::vec(0, 0, -5.f));
    });
}

void airstrike(Vector3 at, int bombs) {
    const double now = util::now();
    for (int i = 0; i < bombs; ++i) {
        Vector3 p = game::vec(at.x + rnd(-12.f, 12.f), at.y + rnd(-12.f, 12.f), at.z + 30.f);
        float gz = 0;
        p.z = game::groundZ(p, &gz) ? gz : at.z;
        g_strikes.push_back({now + 0.6 + i * 0.22, p});
    }
}

void strikesTick(double now) {
    const Vector3 me = game::coords(game::me());
    for (auto it = g_strikes.begin(); it != g_strikes.end();) {
        if (now < it->at) { ++it; continue; }
        if (game::dist(it->pos, me) > 8.f) FIRE::ADD_EXPLOSION(it->pos, 0, 2.0f, TRUE, FALSE, 1.0f);  // never on top of you
        it = g_strikes.erase(it);
    }
}

// Bullet Time: the game slows down while you aim (only while World > Game Speed is at 1.0x; that one wins).
bool g_bulletTime = false, g_btOn = false;
float g_btScale = 0.35f;

void bulletTimeTick() {
    const bool aiming = g_bulletTime && PLAYER::IS_PLAYER_FREE_AIMING(game::player()) && !ui::isOpen();
    if (aiming) { MISC::SET_TIME_SCALE(g_btScale); g_btOn = true; }
    else if (g_btOn) { MISC::SET_TIME_SCALE(1.0f); g_btOn = false; }
}

// Gravity Gun: aim at a vehicle to pick it up; it floats where you aim, Hold Distance away. Shoot to throw it,
// stop aiming to drop it.
bool g_gravityGun = false;
float g_gravDist = 12.f;
Vehicle g_held{};

void gravityGunTick() {
    const Ped me = game::me();
    const bool aiming = PLAYER::IS_PLAYER_FREE_AIMING(game::player()) != FALSE;
    if (!aiming) { g_held = Vehicle{}; return; }
    if (!g_held.valid() || !game::exists(g_held)) {
        g_held = Vehicle{};
        const Entity e = game::aimedEntity();
        if (e.valid() && game::exists(e) && !game::isPed(e) && !keptVehicle(e)) g_held = e;
        if (!g_held.valid()) return;
    }
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), d = camDir();
    if (PED::IS_PED_SHOOTING(me)) {
        ENTITY::SET_ENTITY_VELOCITY(g_held, game::vec(d.x * 70.f, d.y * 70.f, d.z * 70.f));
        g_held = Vehicle{};
        return;
    }
    const Vector3 want = game::vec(cam.x + d.x * g_gravDist, cam.y + d.y * g_gravDist, cam.z + d.z * g_gravDist);
    const Vector3 at = game::coords(g_held);
    ENTITY::SET_ENTITY_VELOCITY(g_held, game::vec((want.x - at.x) * 8.f, (want.y - at.y) * 8.f, (want.z - at.z) * 8.f));
}

// Ped Rain: random people fall from the sky around you; at most 10 stay.
bool g_pedRain = false;
double g_nextPedRain = 0;
std::vector<Ped> g_rainPeds;

void pedRainTick(double now) {
    if (now < g_nextPedRain || jobs::busy()) return;
    g_nextPedRain = now + 1.5;
    std::vector<uint64_t> keys;
    for (const models::Model& m : models::list(models::PEDS))
        if (m.state == 1 && m.category.find("Animal") == std::string::npos) keys.push_back(m.key);
    if (keys.empty()) return;
    const uint64_t key = pick(keys);
    jobs::post("Ped Rain", [key] {
        const Ped me = game::me();
        if (!game::exists(me) || !game::loadModel(key, 4000)) return;
        const Vector3 c = game::coords(me);
        const float ang = rnd(0.f, 6.2831853f), d = rnd(6.f, 30.f);
        Vector3 pos = game::vec(c.x + std::cos(ang) * d, c.y + std::sin(ang) * d, c.z);
        float gz = 0;
        pos.z = (game::groundZ(pos, &gz) ? gz : c.z) + 25.f;
        Ped p;
        const bool ok = game::createPed(key, pos, rnd(0.f, 6.2831853f), &p);
        game::releaseModel(key);
        if (!ok || !p.valid()) return;
        g_rainPeds.push_back(p);
        g_rainPeds.erase(std::remove_if(g_rainPeds.begin(), g_rainPeds.end(), [](const Ped& e) { return !game::exists(e); }), g_rainPeds.end());
        while (g_rainPeds.size() > 10) {
            Ped old = g_rainPeds.front();
            g_rainPeds.erase(g_rainPeds.begin());
            game::deleteEntity(old);
        }
    });
}
}  // namespace

namespace detail {
bool isMag(const Vehicle& v) { return std::find(g_mag.begin(), g_mag.end(), v) != g_mag.end(); }
}  // namespace detail

namespace detail::guns {
void tick(double now, const Ped& me) {
    if (g_silentAim && game::nativeOk(kShootBullet)) silentAimTick(now, me);
    if (g_vehicleGun) vehicleGunTick(now, me);
    if (g_vehicleRain) vehicleRainTick(now);
    if (!g_vehicleGun && !g_mag.empty() && !g_magFilling) emptyMag();
    if (!g_vehicleGun && !g_vehicleRain && !g_pool.empty() && g_mag.empty()) releasePool();
    if (g_bulletTime || g_btOn) bulletTimeTick();
    if (g_gravityGun) gravityGunTick(); else g_held = Vehicle{};
    if (g_pedRain) pedRainTick(now);
    if (!g_strikes.empty()) strikesTick(now);
}

void reset() {
    g_silentAim = g_vehicleGun = g_vehicleRain = false;
    if (!g_magFilling) emptyMag();
    g_bulletTime = false;
    if (g_btOn) { MISC::SET_TIME_SCALE(1.0f); g_btOn = false; }
    g_gravityGun = g_pedRain = false;
    g_held = Vehicle{};
    g_strikes.clear();
}
}  // namespace detail::guns

int buildFunWeapons() {
    settingsm::keepFloat("x_aim_field", &g_aimFov, 0.03f, 0.40f);
    settingsm::keepInt("x_aim_damage", &g_aimDamage, 10, 500);
    settingsm::keepInt("x_aim_targets", &g_aimTargets, 0, 1);
    settingsm::keepFloat("x_vehicle_gun_speed", &g_gunSpeed, 20.f, 150.f);
    settingsm::keepFloat("x_bullet_time", &g_btScale, 0.1f, 0.8f);
    settingsm::keepFloat("x_gravity_gun_m", &g_gravDist, 5.f, 40.f);
    int id = ui::create("Fun Weapons & Airstrikes");
    ui::Menu& m = ui::get(id);
    m.toggle("Silent Aim", &g_silentAim, "While you shoot, a bullet also hits the ped nearest your crosshair. You, players and "
             "your bodyguards are never targeted.");
    needs(m, {kShootBullet});
    m.list("Silent Aim Targets", &g_aimTargets, {"Everyone", "Only Fighting You"}, "Who Silent Aim may hit.");
    needs(m, {kInCombat});
    m.real("Silent Aim Field", &g_aimFov, 0.03f, 0.40f, 0.01f, "%.2f", "How far from the crosshair a target may be (share of the screen).");
    m.integer("Silent Aim Damage", &g_aimDamage, 10, 500, 10, "%d", "Damage of each extra bullet.");
    m.toggle("Vehicle Gun", &g_vehicleGun, "Every shot fires a random car from the camera. At most 10 stay in the world; the oldest go first.");
    m.toggle("Gravity Gun", &g_gravityGun, "Aim at a vehicle to pick it up: it floats where you aim. Shoot to throw it, stop aiming to drop it.");
    needs(m, {kVelocity});
    m.real("Gravity Gun Distance", &g_gravDist, 5.f, 40.f, 1.f, "%.0f m", "How far in front of you a held vehicle floats.");
    m.toggle("Bullet Time", &g_bulletTime, "The game slows down while you aim. Works while World > Game Speed is at 1.0x.");
    m.real("Bullet Time Speed", &g_btScale, 0.1f, 0.8f, 0.05f, "%.2fx", "Game speed while you aim.");
    m.real("Vehicle Gun Speed", &g_gunSpeed, 20.f, 150.f, 5.f, "%.0f m/s", "How fast Vehicle Gun fires the cars.");
    m.toggle("Vehicle Rain", &g_vehicleRain, "Random cars fall from the sky around you. At most 10 stay in the world.");
    m.toggle("Ped Rain", &g_pedRain, "Random people fall from the sky around you. At most 10 stay in the world.");
    m.action("Remove Thrown Vehicles", "Deletes every car Vehicle Gun and Vehicle Rain made (not the one you sit in).", [] {
        const size_t n = g_funVehs.size();
        pruneFun(0);
        util::notify("Removed: %d", int(n));
    });
    m.action("Airstrike on Waypoint", "A row of explosions lands around your map waypoint.", [] {
        if (!HUD::IS_WAYPOINT_ACTIVE()) return util::notify("Set a waypoint on the map first");
        Vector3 at = MAP::_GET_WAYPOINT_COORDS();
        float gz = 0;
        if (game::groundZ(at, &gz)) at.z = gz;
        airstrike(at, 14);
        util::notify("Airstrike incoming");
    });
    needs(m, {kExplosion});
    m.action("Airstrike on Aimed Spot", "Aim at something, then pick this: a row of explosions lands there (never within 8 m of you).", [] {
        Entity e = game::aimedEntity();
        Vector3 at;
        if (e.valid() && game::exists(e)) at = game::coords(e);
        else {
            const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), d = camDir();
            at = game::vec(cam.x + d.x * 60.f, cam.y + d.y * 60.f, cam.z + d.z * 60.f);
            float gz = 0;
            if (game::groundZ(at, &gz)) at.z = gz;
        }
        airstrike(at, 10);
        util::notify("Airstrike incoming");
    });
    needs(m, {kExplosion});
    return id;
}

}  // namespace extras
