// Workshop Trainer - extra abilities, vehicle extras, autopilot and Chaos & Fun (0.11.0).
//
// Everything here is built on natives from the bundled NativeDB. A row whose native this build doesn't have is
// shown N/A (game::nativeOk). A row whose native is only "corroborated" / "inferred" (name from code layout, never
// checked in game) carries EXP until it is. Per-frame work is throttled; nothing here waits.
//
// Kept out of every area effect (Chaos & Fun): you, your story character while you're another ped, players, your
// bodyguards, the vehicle you're in, your last vehicle and anything carrying one of those peds.
#include "kerosene.h"
#include "workshop_cheats.hpp"
#include "workshop_language.hpp"
#include "workshop_money_transaction.hpp"

#include <deque>

#include <random>

namespace extras {
namespace {

// ---- native ids (availability checks) ----
constexpr uint64_t kIsPedJumping = 0xFF5F4068312543A6ull, kDoorOpen = 0x5B98DBEDAAF31C6Dull, kDoorsShut = 0xA4EE0DA55B00329Bull,
                   kLights = 0x6AD351829D60F5F1ull, kExplodeVeh = 0x13A896288A231261ull, kVehGravity = 0x588ADBCC60B33179ull,
                   kTyreBurst = 0x7EBEF0D1E7E88C8Dull, kAlarm = 0xAF1B44ADE11A2AB3ull, kStopFire = 0x3BF3E1677C6F8AE2ull,
                   kClearBlood = 0x5A5BA7E8701DD98Aull, kClearWet = 0x255BC181638DF889ull, kKnockOff = 0xE4B883B7859ACA96ull,
                   kMaxHealth = 0xB0CBE62C0A09C873ull, kIndicators = 0x1561A233A564614Aull, kInteriorLight = 0x0A0EB658A09199B2ull,
                   kRollDown = 0x96BAA334B9DDFC73ull, kRollUp = 0xDA11EA31D6B94BA3ull, kDriveTo = 0x9A6288581D5D55D0ull,
                   kWander = 0x62CC82FFB7FEBD6Aull, kClearTasks = 0xE9500D321E10C3EDull, kExplosion = 0x6256DACF8290A709ull,
                   kVelocity = 0x91692E90E3664484ull, kUpsideDown = 0xBE5526B5EF621C25ull;

constexpr int kDriveStyleNormal = 786603;  // stop for lights and traffic, steer around cars and peds
constexpr int kDriveStyleRushed = 1074528293;

std::mt19937 g_rng{std::random_device{}()};
float rnd(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(g_rng); }

// ---- state ----
bool g_superJump = false, g_autoHeal = false, g_alwaysClean = false, g_seatbelt = false;
float g_jumpHeight = 8.0f;  // metres
int g_healthBoost = 0;  // index into kHealthMult
const float kHealthMult[] = {1.f, 2.f, 5.f, 10.f};
int g_baseMaxHealth = 0;
Ped g_boostedPed{};

bool g_jumpArmed = true, g_jumpInvuln = false;
double g_jumpUntil = 0, g_jumpSafeUntil = 0, g_groundSince = 0;
float g_jumpStartZ = 0, g_jumpPeakZ = 0;
int g_jumpMethod = 0;  // 1 velocity held, 2 force fallback

int g_lights = 0;  // 0 game, 1 off, 2 on
bool g_hazards = false, g_interior = false, g_moonCar = false, g_autoFlip = false;
Vehicle g_lightsVeh{}, g_moonVeh{};
double g_upsideSince = 0;

int g_autopilotStyle = 0;  // 0 normal, 1 rushed
float g_autopilotKmh = 80.f;
bool g_autopilotOn = false;

float g_chaosRadius = 50.f;
bool g_meteors = false, g_blackHole = false, g_quake = false, g_bouncy = false;
double g_nextSlow = 0, g_nextMeteor = 0, g_nextChaos = 0;

// ---- helpers ----
Vehicle currentVehicle(bool tell = true) {
    Vehicle v = game::vehicle();
    if (!v.valid() && tell) util::notify("Get in a vehicle first");
    return v;
}

bool driving(const Vehicle& v) { return v.valid() && Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1)) == game::me(); }

bool keptPed(const Ped& p) {
    return p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p);
}

bool isMag(const Vehicle& v);  // a hidden Vehicle Gun magazine car (third batch, below)

bool keptVehicle(const Vehicle& v) {
    if (!v.valid()) return true;
    if (isMag(v)) return true;
    if (v == game::vehicle() || v == Vehicle(PLAYER::GET_PLAYERS_LAST_VEHICLE())) return true;
    for (int seat = -1; seat < 3; ++seat) {
        const Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
        if (occ.valid() && game::exists(occ) && keptPed(occ)) return true;
    }
    return false;
}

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

// Marks the last row N/A when the build lacks any of the natives it needs.
void needs(ui::Menu& m, std::initializer_list<uint64_t> ids) {
    for (uint64_t id : ids)
        if (!game::nativeOk(id)) { m.na(); return; }
}

// ---- player ----
void restoreHealth() {
    Ped p = g_boostedPed;
    if (g_baseMaxHealth > 0 && game::exists(p) && game::nativeOk(kMaxHealth)) {
        PED::SET_PED_MAX_HEALTH(p, g_baseMaxHealth);
        if (ENTITY::GET_ENTITY_HEALTH(p) > g_baseMaxHealth) ENTITY::SET_ENTITY_HEALTH(p, g_baseMaxHealth, Entity{}, FALSE, FALSE);
    }
    g_baseMaxHealth = 0;
    g_boostedPed = Ped{};
}

void applyHealthBoost() {
    Ped p = game::me();
    if (!game::exists(p) || !game::nativeOk(kMaxHealth)) return;
    if (g_boostedPed.valid() && g_boostedPed != p) restoreHealth();  // a new model: start from its own maximum
    if (g_healthBoost == 0) { restoreHealth(); return; }
    if (!g_boostedPed.valid()) {
        g_baseMaxHealth = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
        g_boostedPed = p;
    }
    if (g_baseMaxHealth <= 0) return;
    const int want = int(g_baseMaxHealth * kHealthMult[g_healthBoost]);
    if (ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE) != want) {
        PED::SET_PED_MAX_HEALTH(p, want);
        ENTITY::SET_ENTITY_HEALTH(p, want, Entity{}, FALSE, FALSE);
    }
}

void cleanUp(const Ped& p) {
    if (game::nativeOk(kClearBlood)) PED::CLEAR_PED_BLOOD_DAMAGE(p);
    if (game::nativeOk(kClearWet)) PED::CLEAR_PED_WETNESS(p);
}

// The ped's velocity: the getter lab uses (0x95BE623A0D24F67E, GET_ENTITY_VELOCITY under another name).
Vector3 velocityOf(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }

void endJumpProtection(const Ped& p) {
    if (g_jumpInvuln && !player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(p, FALSE);
    if (!player::state().noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, TRUE);
    g_jumpInvuln = false;
    g_jumpSafeUntil = 0;
}

// A jump is the jump task (IS_PED_JUMPING) or leaving the ground upward on foot. For its first 0.3 s the ped is held
// at the vertical speed that reaches Jump Height (v = sqrt(2 g h)); if the game ignores the velocity (still slow after
// 0.1 s), an upward force does it instead. The peak reached is logged, so the height can be checked.
void superJumpTick(double now, const Ped& p) {
    const bool air = ENTITY::IS_ENTITY_IN_AIR(p) != FALSE;
    const bool onFoot = PED::IS_PED_ON_FOOT(p) && !PED::IS_PED_RAGDOLL(p) && !PED::IS_PED_SWIMMING(p) && !PED::IS_PED_CLIMBING(p);
    if (!air) {
        if (g_groundSince == 0) g_groundSince = now;
        if (now - g_groundSince > 0.15) g_jumpArmed = true;
    } else {
        g_groundSince = 0;
    }
    const Vector3 vel = velocityOf(p);
    const bool jumpTask = game::nativeOk(kIsPedJumping) && PED::IS_PED_JUMPING(p);
    if (g_jumpArmed && onFoot && (jumpTask || (air && vel.z > 1.5f))) {
        g_jumpArmed = false;
        g_jumpUntil = now + 0.3;
        g_jumpSafeUntil = now + 6.0;
        g_jumpMethod = 0;
        g_jumpStartZ = g_jumpPeakZ = game::coords(p).z;
        if (!player::state().god) { ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE); g_jumpInvuln = true; }
        PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    }
    if (g_jumpSafeUntil > 0) g_jumpPeakZ = std::max(g_jumpPeakZ, game::coords(p).z);
    if (now < g_jumpUntil) {
        const float want = std::sqrt(2.f * 9.81f * std::max(1.f, g_jumpHeight));
        if (g_jumpMethod != 2) {
            ENTITY::SET_ENTITY_VELOCITY(p, game::vec(vel.x, vel.y, want));
            if (g_jumpMethod == 0 && now > g_jumpUntil - 0.2) g_jumpMethod = vel.z > want * 0.6f ? 1 : 2;
        }
        if (g_jumpMethod == 2 && vel.z < want)
            ENTITY::APPLY_FORCE_TO_ENTITY(p, 1, game::vec(0.f, 0.f, 0.12f * want), game::vec(0, 0, 0), 0, TRUE, TRUE, TRUE, FALSE, TRUE);
    }
    // Landing: protection stays until you're on the ground again (or 6 s passed).
    if (g_jumpSafeUntil > 0 && now > g_jumpUntil + 0.3 && (!air || now > g_jumpSafeUntil)) {
        util::log("extras: super jump peak %.1f m (wanted %.1f), %s", g_jumpPeakZ - g_jumpStartZ, g_jumpHeight,
                  g_jumpMethod == 1 ? "velocity" : g_jumpMethod == 2 ? "force" : "not started");
        endJumpProtection(p);
    }
}

// ---- vehicle ----
void setLights(const Vehicle& v, int mode) {
    if (v.valid() && game::nativeOk(kLights)) VEHICLE::SET_VEHICLE_LIGHTS(v, mode);
}

void setHazards(const Vehicle& v, bool on) {
    if (!v.valid() || !game::nativeOk(kIndicators)) return;
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, FALSE, on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, TRUE, on ? TRUE : FALSE);
}

void setMoon(const Vehicle& v, bool on) {
    if (v.valid() && game::exists(v) && game::nativeOk(kVehGravity)) VEHICLE::SET_VEHICLE_GRAVITY(v, on ? FALSE : TRUE);
}

void flipUpright(const Vehicle& v) {
    const Vector3 r = ENTITY::GET_ENTITY_ROTATION(v, 2);
    ENTITY::SET_ENTITY_ROTATION(v, game::vec(0, 0, r.z), 2, TRUE);
}

void vehicleTick(double now) {
    Vehicle v = game::vehicle();
    // Settings follow you into the next vehicle and are undone on the one you left.
    if (v != g_lightsVeh) {
        if (g_lightsVeh.valid() && game::exists(g_lightsVeh)) {
            if (g_lights) setLights(g_lightsVeh, 0);
            if (g_hazards) setHazards(g_lightsVeh, false);
        }
        g_lightsVeh = v;
        if (v.valid()) {
            if (g_lights) setLights(v, g_lights);
            if (g_hazards) setHazards(v, true);
            if (g_interior && game::nativeOk(kInteriorLight)) VEHICLE::SET_VEHICLE_INTERIORLIGHT(v, TRUE);
        }
    }
    if (g_moonCar && v != g_moonVeh) {
        setMoon(g_moonVeh, false);
        g_moonVeh = v;
        setMoon(v, true);
    }
    if (!v.valid()) { g_upsideSince = 0; return; }
    if (g_autoFlip && game::nativeOk(kUpsideDown)) {
        const bool stuck = ENTITY::IS_ENTITY_UPSIDEDOWN(v) && ENTITY::GET_ENTITY_SPEED(v) < 2.f;
        if (!stuck) g_upsideSince = 0;
        else if (g_upsideSince == 0) g_upsideSince = now;
        else if (now - g_upsideSince > 1.5) { flipUpright(v); g_upsideSince = 0; }
    }
    if (g_autopilotOn && !driving(v)) g_autopilotOn = false;
}

void stopAutopilot(bool tell) {
    Ped p = game::me();
    Vehicle v = game::vehicle();
    if (game::exists(p) && game::nativeOk(kClearTasks)) {
        TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        if (v.valid() && game::exists(v)) PED::SET_PED_INTO_VEHICLE(p, v, -1);  // clearing tasks can stand you up
    }
    g_autopilotOn = false;
    if (tell) util::notify("Autopilot off");
}

void autopilotToWaypoint() {
    Vehicle v = currentVehicle();
    if (!v.valid()) return;
    if (!driving(v)) return util::notify("Take the driver seat first");
    if (!HUD::IS_WAYPOINT_ACTIVE()) return util::notify("Set a waypoint on the map first");
    const Vector3 to = MAP::_GET_WAYPOINT_COORDS();
    const int style = g_autopilotStyle ? kDriveStyleRushed : kDriveStyleNormal;
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(game::me(), v, to, g_autopilotKmh / 3.6f, 1, Hash(uint32_t(game::modelOf(v))), style, 10.f, 1.f);
    g_autopilotOn = true;
    util::notify("Autopilot: driving to the waypoint");
}

void autopilotWander() {
    Vehicle v = currentVehicle();
    if (!v.valid()) return;
    if (!driving(v)) return util::notify("Take the driver seat first");
    TASK::TASK_VEHICLE_DRIVE_WANDER(game::me(), v, g_autopilotKmh / 3.6f, Hash(g_autopilotStyle ? kDriveStyleRushed : kDriveStyleNormal), FALSE);
    g_autopilotOn = true;
    util::notify("Autopilot: cruising");
}

// ---- chaos ----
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
    const Vector3 c = game::coords(me);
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
    (void)c;
}

void forArea(const char* done, const std::function<void(const Vehicle&)>& onVeh, const std::function<void(const Ped&)>& onPed) {
    int n = 0;
    if (onVeh) for (const Vehicle& v : areaVehicles()) { onVeh(v); ++n; }
    if (onPed) for (const Ped& p : areaPeds()) { onPed(p); ++n; }
    util::notify("%s: %d", done, n);
}

// ---- fun weapons, vehicle rain, airstrikes (0.11.0, second batch) ----
constexpr uint64_t kShootBullet = 0x389F90D37989AB34ull, kMaxSpeed = 0x92685101D5F8B3BFull, kInCombat = 0x9959D871B7A60E03ull;

bool g_silentAim = false, g_vehicleGun = false, g_vehicleRain = false;
int g_aimTargets = 0;     // 0 everyone, 1 only peds fighting you
float g_aimFov = 0.10f;   // screen distance from the crosshair (0-1)
int g_aimDamage = 60;
float g_gunSpeed = 70.f;
float g_speedLimitKmh = 0.f;  // 0: off
Vehicle g_limitedVeh{};
double g_nextShot = 0, g_nextGun = 0, g_nextRain = 0;

std::vector<Vehicle> g_funVehs;   // made by Vehicle Gun / Vehicle Rain, oldest first
constexpr size_t kFunCap = 10;

struct Strike { double at; Vector3 pos; };
std::vector<Strike> g_strikes;

uint32_t weaponOf(const Ped& p) {
    alignas(16) uint64_t out[2] = {};
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, out, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool), as weapons.cpp
    return uint32_t(out[0]);
}

Vector3 camDir() { return game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)); }

// Peds closest to the crosshair first; only on screen and within g_aimFov of its centre.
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
    return keys[std::uniform_int_distribution<size_t>(0, keys.size() - 1)(g_rng)];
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

uint64_t poolKey() {
    if (g_pool.empty()) return 0;
    return g_pool[std::uniform_int_distribution<size_t>(0, g_pool.size() - 1)(g_rng)];
}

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

bool fireFromMag();
void fillMag();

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

void speedLimitTick() {
    const Vehicle v = game::vehicle();
    if (v != g_limitedVeh) {
        if (g_limitedVeh.valid() && game::exists(g_limitedVeh)) ENTITY::SET_ENTITY_MAX_SPEED(g_limitedVeh, 500.f);
        g_limitedVeh = Vehicle{};
    }
    if (!v.valid() || g_speedLimitKmh <= 0.f) return;
    ENTITY::SET_ENTITY_MAX_SPEED(v, g_speedLimitKmh / 3.6f);
    g_limitedVeh = v;
}


// ---- third batch (0.11.0) ----
// Vehicle Gun magazine: three cars made ahead of time and parked 30 m under you, frozen, hidden and without
// collision (the way game.cpp hides your story character). A shot moves one to the muzzle and throws it, so it
// leaves at once; the game's own create takes 0.3-4.5 s, which is now spent refilling the magazine.
std::vector<Vehicle> g_mag;
bool g_magFilling = false;
constexpr size_t kMagSize = 3;

bool isMag(const Vehicle& v) { return std::find(g_mag.begin(), g_mag.end(), v) != g_mag.end(); }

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
        const float h = std::atan2(-d.x, d.y);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, pos, TRUE, TRUE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_ROTATION(v, game::vec(0, 0, game::rotIsDegrees() ? h * 57.29578f : h), 2, TRUE);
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

// Bullet Time: the game slows down while you aim (only while World > Game Speed is at 1.0x; that one wins).
bool g_bulletTime = false, g_btOn = false;
float g_btScale = 0.35f;

void bulletTimeTick() {
    const bool aiming = g_bulletTime && PLAYER::IS_PLAYER_FREE_AIMING(game::player()) && !ui::isOpen();
    if (aiming) { MISC::SET_TIME_SCALE(g_btScale); g_btOn = true; }
    else if (g_btOn) { MISC::SET_TIME_SCALE(1.0f); g_btOn = false; }
}

// Nitro and Car Jump: held / pressed keys while you drive (never while the menu or a text field is open).
const char* const kKeyNames[] = {"Caps Lock", "Left Shift", "Left Alt", "X", "Z", "E", "B", "Q", "C"};
const int kKeyVk[] = {VK_CAPITAL, VK_SHIFT, VK_MENU, 'X', 'Z', 'E', 'B', 'Q', 'C'};
bool g_nitro = false, g_carJump = false;
int g_nitroKey = 0, g_jumpKey = 3;
float g_nitroPower = 25.f;  // m/s gained per second
double g_lastNitro = 0;

std::vector<std::string> keyNames() { return std::vector<std::string>(std::begin(kKeyNames), std::end(kKeyNames)); }

void driveKeysTick(double now) {
    const Vehicle v = game::vehicle();
    const double dt = std::min(0.1, now - g_lastNitro);
    g_lastNitro = now;
    if (!v.valid() || !driving(v) || ui::isOpen() || ui::textInputActive()) return;
    if (g_nitro && ui::keyDown(kKeyVk[g_nitroKey])) {
        const float speed = ENTITY::GET_ENTITY_SPEED(v);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, std::min(110.f, speed + g_nitroPower * float(dt)), FALSE);
    }
    if (g_carJump && ui::keyPressed(kKeyVk[g_jumpKey]) && !ENTITY::IS_ENTITY_IN_AIR(v)) {
        const Vector3 vel = velocityOf(v);
        ENTITY::SET_ENTITY_VELOCITY(v, game::vec(vel.x, vel.y, vel.z + 8.f));
    }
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
    const uint64_t key = keys[std::uniform_int_distribution<size_t>(0, keys.size() - 1)(g_rng)];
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

void enterNearestVehicle() {
    const Ped me = game::me();
    if (!game::exists(me) || game::vehicle().valid()) return util::notify("You're already in a vehicle");
    const Vector3 c = game::coords(me);
    Vehicle best{};
    float bestD = 60.f;
    for (const Vehicle& v : game::nearbyVehicles(60.f, 64)) {
        if (!game::exists(v)) continue;
        const float dd = game::dist(game::coords(v), c);
        if (dd < bestD) { bestD = dd; best = v; }
    }
    if (!best.valid()) return util::notify("No vehicle within 60 m");
    int seat = -1;
    if (!VEHICLE::IS_VEHICLE_SEAT_FREE(best, -1)) {
        seat = -2;
        for (int s = 0; s < 8 && seat == -2; ++s)
            if (VEHICLE::IS_VEHICLE_SEAT_FREE(best, s)) seat = s;
        if (seat == -2) return util::notify("The nearest vehicle is full");
    }
    PED::SET_PED_INTO_VEHICLE(me, best, seat);
    util::notify(seat == -1 ? "In the driver seat" : "In a passenger seat");
}


// ================= fourth batch (0.11.0): modes and challenges =================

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
    return keys[std::uniform_int_distribution<size_t>(0, keys.size() - 1)(g_rng)];
}

template <class T>
T pick(const std::vector<T>& v) { return v[std::uniform_int_distribution<size_t>(0, v.size() - 1)(g_rng)]; }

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
    const int first = std::uniform_int_distribution<int>(0, 7)(g_rng);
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

// ---- Speed Bomb: reach the arming speed and the bomb is live; drop below the minimum for a second and it goes off ----
bool g_bomb = false;
int g_bombState = 0;  // 0 waiting to arm, 1 armed
float g_bombArmKmh = 80.f, g_bombMinKmh = 60.f;
double g_bombSince = 0, g_bombLow = 0, g_bombBest = 0, g_bombLast = 0;
float g_bombSpeed = 0;

void bombTick(double now) {
    const Vehicle v = game::vehicle();
    if (g_bombState == 0) {
        if (!v.valid()) return;
        g_bombSpeed = ENTITY::GET_ENTITY_SPEED(v) * 3.6f;
        if (g_bombSpeed >= g_bombArmKmh) {
            g_bombState = 1;
            g_bombSince = now;
            g_bombLow = 0;
            util::notify("The bomb is armed. Don't slow down");
        }
        return;
    }
    static Vehicle armedCar{};
    if (v.valid()) armedCar = v;
    g_bombSpeed = (v.valid() ? ENTITY::GET_ENTITY_SPEED(v) : 0.f) * 3.6f;
    if (g_bombSpeed < g_bombMinKmh) {
        if (g_bombLow == 0) g_bombLow = now;
        if (now - g_bombLow > 1.0) {
            const double survived = now - g_bombSince;
            g_bombLast = survived;
            g_bombBest = std::max(g_bombBest, survived);
            if (armedCar.valid() && game::exists(armedCar)) VEHICLE::EXPLODE_VEHICLE(armedCar, TRUE, FALSE, Entity{});
            util::notify("BOOM. You lasted %.0f s (best %.0f s)", survived, g_bombBest);
            g_bomb = false;
            g_bombState = 0;
            armedCar = Vehicle{};
        }
    } else {
        g_bombLow = 0;
    }
}

// ---- Time Rewind: the last 10 s of where you were; Rewind takes you back along the path ----
struct Snap { Vector3 pos; float heading; int health; };
bool g_rewindOn = false, g_rewinding = false;
int g_rewindKey = 6;  // B
std::deque<Snap> g_hist;
Entity g_histOwner{};
double g_nextSnap = 0;
int g_rewindHealth = 0;

void startRewind() {
    if (g_hist.size() < 5) return util::notify("Nothing to rewind yet");
    g_rewinding = true;
    g_rewindHealth = g_hist.front().health;
}

void rewindTick(double now) {
    const Entity mover = game::mover();
    if (!game::exists(mover)) return;
    if (mover != g_histOwner) { g_hist.clear(); g_histOwner = mover; g_rewinding = false; }
    if (g_rewinding) {
        for (int i = 0; i < 2 && !g_hist.empty(); ++i) {
            const Snap sn = g_hist.back();
            g_hist.pop_back();
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(mover, sn.pos, TRUE, TRUE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(mover, sn.heading);
            ENTITY::SET_ENTITY_VELOCITY(mover, game::vec(0, 0, 0));
            g_rewindHealth = sn.health;
        }
        if (g_hist.empty()) {
            g_rewinding = false;
            const Ped me = game::me();
            if (g_rewindHealth > 0 && ENTITY::GET_ENTITY_HEALTH(me) < g_rewindHealth)
                ENTITY::SET_ENTITY_HEALTH(me, g_rewindHealth, Entity{}, FALSE, FALSE);
            g_nextSnap = now + 0.3;
        }
        return;
    }
    if (g_rewindOn && ui::keyPressed(kKeyVk[g_rewindKey]) && !ui::isOpen() && !ui::textInputActive()) { startRewind(); return; }
    if (now < g_nextSnap) return;
    g_nextSnap = now + 0.1;
    g_hist.push_back({game::coords(mover), game::heading(mover), ENTITY::GET_ENTITY_HEALTH(game::me())});
    while (g_hist.size() > 100) g_hist.pop_front();
}

// ---- Bounty Hunter: a contract on someone nearby; get them before the clock runs out ----
Ped g_target{};
double g_contractEnd = 0;
int g_contractsDone = 0, g_contractsFailed = 0, g_reward = 0;
bool g_payCash = false, g_targetArmed = false, g_targetWarned = false;

void endContract(bool won, const char* why) {
    if (won) {
        ++g_contractsDone;
        util::notify("Contract complete: $%d", g_reward);
        if (g_payCash && moneytx::supported()) {
            const int64_t amount = g_reward;
            jobs::post("Contract reward", [amount] {
                moneytx::Receipt r;
                const moneytx::Result res = moneytx::credit(false, amount, r);
                util::log("extras: bounty reward $%lld: result %d, cash %lld -> %lld", (long long)amount, int(res), (long long)r.before, (long long)r.after);
            });
        }
    } else {
        ++g_contractsFailed;
        util::notify(why);
    }
    g_target = Ped{};
}

void takeContract() {
    if (g_target.valid()) return util::notify("You already have a contract");
    const Vector3 c = game::coords(game::me());
    std::vector<Ped> cands;
    for (const Ped& q : game::nearbyPeds(160.f, 80)) {
        if (!game::exists(q) || keptPed(q) || PED::IS_PED_DEAD_OR_DYING(q, TRUE)) continue;
        const float d = game::dist(game::coords(q), c);
        if (d >= 35.f && d <= 160.f) cands.push_back(q);
    }
    if (cands.empty()) return util::notify("No one to hunt around here. Try a busier street");
    g_target = pick(cands);
    g_contractEnd = util::now() + 120.0;
    g_reward = 500 + 50 * std::uniform_int_distribution<int>(0, 40)(g_rng);
    g_targetArmed = rnd(0.f, 1.f) < 0.4f;
    g_targetWarned = false;
    if (g_targetArmed) game::giveWeaponSet(g_target, 1);
    util::notify(g_targetArmed ? "New contract: the target is armed. 2 minutes" : "New contract: find the target. 2 minutes");
}

void contractTick(double now) {
    if (!g_target.valid()) return;
    if (!game::exists(g_target)) return endContract(false, "Contract lost: the target left the area");
    if (PED::IS_PED_DEAD_OR_DYING(g_target, TRUE)) return endContract(true, "");
    if (now > g_contractEnd) return endContract(false, "Contract failed: out of time");
    if (!g_targetWarned && game::dist(game::coords(g_target), game::coords(game::me())) < 25.f) {
        g_targetWarned = true;
        if (g_targetArmed) TASK::TASK_COMBAT_PED(g_target, game::me(), 0, 0, 0, 0);
        else TASK::TASK_FLEE_PED(g_target, game::me(), 0, 0);
    }
}

std::string ru(const char* s) { return workshop::russian(s); }

void drawBanner(const std::string& textLine, uint32_t rgba) {
    const float w = ui::PX(560), h = ui::PY(40);
    ui::rect(0.5f - w * 0.5f, 0.075f, w, h, 0x0A0713C8);
    ui::rect(0.5f - w * 0.5f, 0.075f, w, ui::PY(2), rgba);
    ui::text(textLine, 0.5f, 0.075f + h * 0.5f, 0.028f, rgba, 1);
}
}  // namespace

void draw() {
    if (ui::hidden()) return;
    const double now = util::now();
    if (g_bomb) {
        if (g_bombState == 0)
            drawBanner(util::fmt(ru("SPEED BOMB: reach %.0f km/h to arm it").c_str(), g_bombArmKmh), ui::accent());
        else {
            const bool low = g_bombLow > 0;
            drawBanner(util::fmt(ru("BOMB ARMED: stay above %.0f km/h  |  %.0f km/h  |  %.0f s").c_str(), g_bombMinKmh, g_bombSpeed,
                                 now - g_bombSince), low ? 0xFF3B3BFF : 0xFFB547FF);
        }
    } else if (g_target.valid() && game::exists(g_target)) {
        const float d = game::dist(game::coords(g_target), game::coords(game::me()));
        drawBanner(util::fmt(ru("CONTRACT: $%d  |  %.0f m  |  %.0f s left").c_str(), g_reward, d, std::max(0.0, g_contractEnd - now)), 0xFFD36BFF);
        Vector3 at = game::coords(g_target);
        at.z += 1.2f;
        float sx = 0, sy = 0;
        if (game::worldToScreen(at, &sx, &sy)) {
            ui::rect(sx - ui::PX(7), sy - ui::PY(7), ui::PX(14), ui::PY(14), 0xFF3B3BE0);
            ui::text(ru("TARGET"), sx, sy - ui::PY(18), 0.022f, 0xFF3B3BFF, 1);
        }
    }
    if (g_rewinding) drawBanner(ru("<<  REWINDING  <<"), 0x6FD3FFFF);
}

int buildChallenges() {
    int id = ui::create("Challenges");
    ui::Menu& m = ui::get(id);
    m.toggle("Speed Bomb", &g_bomb, "Like the film: get in a vehicle and reach the arming speed, and the bomb is live. Drop below "
             "the minimum speed for a second and the vehicle explodes. Your time is shown at the top of the screen.", [] {
        g_bombState = 0; g_bombLow = 0;
    });
    needs(m, {kExplodeVeh});
    m.real("Arming Speed", &g_bombArmKmh, 40.f, 200.f, 10.f, "%.0f km/h", "Speed that arms the bomb.");
    m.real("Minimum Speed", &g_bombMinKmh, 20.f, 180.f, 10.f, "%.0f km/h", "Below this for a second, the bomb goes off.");
    m.info("Best Bomb Time", "Your longest survival with an armed bomb this session.", [] { return util::fmt("%.0f s", g_bombBest); });
    m.action("Take a Contract", "Someone 35-160 m from you is marked as the target. Get them within 2 minutes. Some targets are armed "
             "and fight back; others run when you get close.", takeContract);
    m.action("Cancel Contract", "Drops the current contract.", [] {
        if (!g_target.valid()) return util::notify("No contract");
        g_target = Ped{};
        util::notify("Contract cancelled");
    });
    m.toggle("Pay Rewards in Cash", &g_payCash, "A completed contract pays its reward into your wallet through the game's own "
             "transaction (the same path as Add Cash; the game's wallet limit applies).");
    if (!moneytx::supported()) m.na();
    m.info("Contracts", "Completed / failed this session.", [] { return util::fmt("%d / %d", g_contractsDone, g_contractsFailed); });
    return id;
}

void chaosRows(int menu) {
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

void rewindRows(int menu) {
    ui::get(menu)
        .toggle("Time Rewind", &g_rewindOn, "Remembers the last 10 seconds of where you were (on foot or in a vehicle). Press the "
                "Rewind key to fly back along your path, health included.", [] { g_hist.clear(); g_rewinding = false; })
        .list("Rewind Key", &g_rewindKey, keyNames(), "The key that rewinds.")
        .action("Rewind Now", "Goes back along the last 10 seconds of your path.", [] {
            if (!g_rewindOn) return util::notify("Turn Time Rewind on first");
            startRewind();
        });
}

void teleportRows(int menu) {
    ui::get(menu)
        .action("Teleport Forward 10 m", "Moves you (or your vehicle) 10 m ahead. Undo Last Teleport brings you back.", [] {
            const Entity e = game::mover();
            if (!game::exists(e)) return;
            bookmarks::rememberSpot();
            game::teleport(e, game::offset(e, 0.f, 10.f, 0.5f));
        })
        .action("Enter Nearest Vehicle", "Puts you in the nearest vehicle: the driver seat if it's free, else a free passenger seat.",
                enterNearestVehicle);
}

int buildFunWeapons() {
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

void reset() {
    if (g_jumpInvuln && !player::state().god && game::exists(game::me())) ENTITY::SET_ENTITY_INVINCIBLE(game::me(), FALSE);
    g_jumpInvuln = false;
    g_superJump = g_autoHeal = g_alwaysClean = false;
    if (g_seatbelt && game::exists(game::me()) && game::nativeOk(kKnockOff)) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(game::me(), 0);
    g_seatbelt = false;
    g_healthBoost = 0;
    restoreHealth();
    if (g_lightsVeh.valid() && game::exists(g_lightsVeh)) {
        if (g_lights) setLights(g_lightsVeh, 0);
        if (g_hazards) setHazards(g_lightsVeh, false);
    }
    g_lights = 0;
    g_hazards = g_interior = false;
    g_lightsVeh = Vehicle{};
    if (g_moonCar) setMoon(g_moonVeh, false);
    g_moonCar = false;
    g_moonVeh = Vehicle{};
    g_autoFlip = false;
    if (g_autopilotOn) stopAutopilot(false);
    g_meteors = g_blackHole = g_quake = g_bouncy = false;
    g_silentAim = g_vehicleGun = g_vehicleRain = false;
    if (!g_magFilling) emptyMag();
    g_bulletTime = false;
    if (g_btOn) { MISC::SET_TIME_SCALE(1.0f); g_btOn = false; }
    g_nitro = g_carJump = g_gravityGun = g_pedRain = false;
    if (g_hurricane) hurricaneSet(false);
    if (g_roadRage) calmRagers();
    g_hurricane = g_floridaMan = g_roadRage = g_forceField = false;
    g_bomb = false; g_bombState = 0;
    g_rewindOn = g_rewinding = false; g_hist.clear();
    g_target = Ped{};
    g_held = Vehicle{};
    g_strikes.clear();
    g_speedLimitKmh = 0.f;
    if (g_limitedVeh.valid() && game::exists(g_limitedVeh)) ENTITY::SET_ENTITY_MAX_SPEED(g_limitedVeh, 500.f);
    g_limitedVeh = Vehicle{};
}

void captureCheats(workshop::CheatProfile& p) {
    p.set(workshop::AutoHeal, g_autoHeal);
    p.set(workshop::Seatbelt, g_seatbelt);
    p.set(workshop::SuperJump, g_superJump);
    p.set(workshop::AlwaysCleanMe, g_alwaysClean);
}
void applyCheats(const workshop::CheatProfile& p) {
    g_autoHeal = p.has(workshop::AutoHeal);
    g_superJump = p.has(workshop::SuperJump);
    g_alwaysClean = p.has(workshop::AlwaysCleanMe);
    const bool belt = p.has(workshop::Seatbelt);
    if (g_seatbelt && !belt && game::exists(game::me())) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(game::me(), 0);
    g_seatbelt = belt;
}

// Rows for Character > Abilities & Movement (added at the end of that menu).
void playerRows(int menu) {
    settingsm::keepFloat("x_jump_height", &g_jumpHeight, 2.f, 40.f);
    settingsm::keepFloat("x_chaos_radius", &g_chaosRadius, 10.f, 150.f);
    settingsm::keepFloat("x_autopilot_kmh", &g_autopilotKmh, 20.f, 250.f);
    settingsm::keepInt("x_autopilot_style", &g_autopilotStyle, 0, 1);
    settingsm::keepInt("x_nitro_key", &g_nitroKey, 0, 8);
    settingsm::keepInt("x_car_jump_key", &g_jumpKey, 0, 8);
    settingsm::keepFloat("x_nitro_power", &g_nitroPower, 5.f, 80.f);
    settingsm::keepInt("x_rewind_key", &g_rewindKey, 0, 8);
    settingsm::keepFloat("x_bomb_arm_kmh", &g_bombArmKmh, 40.f, 200.f);
    settingsm::keepFloat("x_bomb_min_kmh", &g_bombMinKmh, 20.f, 180.f);
    settingsm::keepFloat("x_force_field_m", &g_ffRadius, 4.f, 25.f);
    settingsm::keepFloat("x_aim_field", &g_aimFov, 0.03f, 0.40f);
    settingsm::keepInt("x_aim_damage", &g_aimDamage, 10, 500);
    settingsm::keepInt("x_aim_targets", &g_aimTargets, 0, 1);
    settingsm::keepFloat("x_vehicle_gun_speed", &g_gunSpeed, 20.f, 150.f);
    settingsm::keepFloat("x_bullet_time", &g_btScale, 0.1f, 0.8f);
    settingsm::keepFloat("x_gravity_gun_m", &g_gravDist, 5.f, 40.f);
    ui::Menu& m = ui::get(menu);
    m.toggle("Super Jump", &g_superJump, "Jump several metres high. You can't be hurt or knocked over until you land.");
    m.real("Jump Height", &g_jumpHeight, 2.f, 40.f, 1.f, "%.0f m", "How high Super Jump takes you.");
    m.toggle("Auto Heal", &g_autoHeal, "Slowly restores your health whenever you're hurt (5% a second).");
    m.list("Health Boost", &g_healthBoost, {"Normal", "x2", "x5", "x10"},
           "Raises your maximum health and fills it. Normal puts the model's own maximum back.", [] { applyHealthBoost(); })
        ;
    needs(m, {kMaxHealth});
    m.toggle("Seatbelt", &g_seatbelt, "You don't fall off bikes or fly through the windscreen in a crash.", [] {
        if (!g_seatbelt && game::exists(game::me())) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(game::me(), 0);
    });
    needs(m, {kKnockOff});
    m.action("Clean Up", "Washes blood off and dries your character.", [] {
        cleanUp(game::me());
        util::notify("Cleaned up");
    });
    needs(m, {kClearBlood, kClearWet});
    m.toggle("Always Clean", &g_alwaysClean, "Keeps your character clean and dry.");
    needs(m, {kClearBlood, kClearWet});
    m.action("Put Out Fire", "Puts out flames on your character.", [] {
        FIRE::STOP_ENTITY_FIRE(game::me(), FALSE, FALSE);
    });
    needs(m, {kStopFire});
}

int buildVehicleExtras() {
    int id = ui::create("Doors, Lights & Autopilot");
    ui::Menu& m = ui::get(id);
    m.action("Open All Doors", "Opens every door, the bonnet and the boot.", [] {
        Vehicle v = currentVehicle(); if (!v.valid()) return;
        for (int d = 0; d < 6; ++d) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, d, FALSE, FALSE);
    });
    needs(m, {kDoorOpen});
    m.action("Close All Doors", "Shuts every door, the bonnet and the boot.", [] {
        Vehicle v = currentVehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_DOORS_SHUT(v, FALSE);
    });
    needs(m, {kDoorsShut});
    m.action("Open Bonnet", "Opens the bonnet.", [] {
        Vehicle v = currentVehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, 4, FALSE, FALSE);
    });
    needs(m, {kDoorOpen});
    m.action("Open Boot", "Opens the boot.", [] {
        Vehicle v = currentVehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, 5, FALSE, FALSE);
    });
    needs(m, {kDoorOpen});
    m.action("Roll Down Windows", "Rolls every window down.", [] {
        Vehicle v = currentVehicle(); if (v.valid()) VEHICLE::ROLL_DOWN_WINDOWS(v);
    });
    needs(m, {kRollDown});
    m.action("Roll Up Windows", "Rolls every window up.", [] {
        Vehicle v = currentVehicle(); if (!v.valid()) return;
        for (int w = 0; w < 4; ++w) VEHICLE::ROLL_UP_WINDOW(v, w);
    });
    needs(m, {kRollUp});
    m.list("Headlights", &g_lights, {"Game", "Always Off", "Always On"}, "Overrides the headlights of the vehicle you're in.",
           [] { setLights(game::vehicle(), g_lights); });
    needs(m, {kLights});
    m.toggle("Hazard Lights", &g_hazards, "Both indicators flash.", [] { setHazards(game::vehicle(), g_hazards); });
    needs(m, {kIndicators});
    m.toggle("Interior Light", &g_interior, "Turns the cabin light on.", [] {
        Vehicle v = game::vehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_INTERIORLIGHT(v, g_interior ? TRUE : FALSE);
    });
    needs(m, {kInteriorLight});
    m.toggle("Auto Flip", &g_autoFlip, "Puts the vehicle back on its wheels when it has been on its roof for 1.5 seconds.");
    needs(m, {kUpsideDown});
    m.toggle("Moon Car", &g_moonCar, "The vehicle you're in ignores gravity: it floats off ramps and bumps.", [] {
        if (g_moonCar) { g_moonVeh = game::vehicle(); setMoon(g_moonVeh, true); }
        else { setMoon(g_moonVeh, false); g_moonVeh = Vehicle{}; }
    });
    needs(m, {kVehGravity});
    m.real("Autopilot Speed", &g_autopilotKmh, 20.f, 250.f, 10.f, "%.0f km/h", "How fast the autopilot drives.");
    m.list("Autopilot Style", &g_autopilotStyle, {"Careful", "Rushed"}, "Careful stops at lights and for traffic; Rushed overtakes and ignores lights.");
    m.action("Drive to Waypoint", "The game drives your vehicle to your map waypoint. Steer or brake to take over, or use Stop Autopilot.",
             autopilotToWaypoint);
    needs(m, {kDriveTo});
    m.action("Cruise Around", "The game drives your vehicle around the city.", autopilotWander);
    needs(m, {kWander});
    m.action("Stop Autopilot", "Hands the wheel back to you.", [] { stopAutopilot(true); });
    needs(m, {kClearTasks});
    m.toggle("Nitro", &g_nitro, "Hold the Nitro key while driving to speed up hard.");
    m.list("Nitro Key", &g_nitroKey, keyNames(), "The key Nitro uses.");
    m.real("Nitro Power", &g_nitroPower, 5.f, 80.f, 5.f, "%.0f", "Speed gained per second while Nitro is held (m/s).");
    m.toggle("Car Jump", &g_carJump, "Press the Car Jump key while driving to hop over traffic.");
    m.list("Car Jump Key", &g_jumpKey, keyNames(), "The key Car Jump uses.");
    m.real("Speed Limiter", &g_speedLimitKmh, 0.f, 300.f, 10.f, "%.0f km/h", "Caps the speed of the vehicle you're in. 0 switches it off.",
           [] { if (g_speedLimitKmh <= 0.f) speedLimitTick(); });
    needs(m, {kMaxSpeed});
    return id;
}

int buildChaos() {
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

void tick(double now) {
    Ped p = game::me();
    if (!game::exists(p)) return;
    if (g_superJump) superJumpTick(now, p);
    else if (g_jumpSafeUntil > 0) endJumpProtection(p);
    vehicleTick(now);
    if (g_meteors && game::nativeOk(kExplosion)) meteorTick(now);
    if ((g_blackHole || g_quake || g_bouncy) && game::nativeOk(kVelocity)) chaosTick(now);
    if (g_silentAim && game::nativeOk(kShootBullet)) silentAimTick(now, p);
    if (g_vehicleGun) vehicleGunTick(now, p);
    if (g_vehicleRain) vehicleRainTick(now);
    if (!g_vehicleGun && !g_mag.empty() && !g_magFilling) emptyMag();
    if (!g_vehicleGun && !g_vehicleRain && !g_pool.empty() && g_mag.empty()) releasePool();
    if (g_bulletTime || g_btOn) bulletTimeTick();
    if (g_nitro || g_carJump) driveKeysTick(now);
    if (g_gravityGun) gravityGunTick(); else g_held = Vehicle{};
    if (g_pedRain) pedRainTick(now);
    if (g_hurricane) hurricaneTick(now);
    if (g_floridaMan) floridaManTick(now);
    if (g_roadRage) roadRageTick(now);
    if (g_forceField) forceFieldTick(now);
    if (g_bomb) bombTick(now);
    if (g_rewindOn || g_rewinding) rewindTick(now);
    contractTick(now);
    if (!g_strikes.empty()) strikesTick(now);
    if (g_speedLimitKmh > 0.f || g_limitedVeh.valid()) { if (game::nativeOk(kMaxSpeed)) speedLimitTick(); }
    if (now < g_nextSlow) return;
    g_nextSlow = now + 1.0;
    if (g_autoHeal && !PED::IS_PED_DEAD_OR_DYING(p, TRUE)) {
        const int hp = ENTITY::GET_ENTITY_HEALTH(p), mx = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
        if (hp > 0 && hp < mx) ENTITY::SET_ENTITY_HEALTH(p, std::min(mx, hp + std::max(1, mx / 20)), Entity{}, FALSE, FALSE);
    }
    if (g_healthBoost) applyHealthBoost();
    if (g_alwaysClean) cleanUp(p);
    if (g_seatbelt && game::nativeOk(kKnockOff)) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(p, 1);
    if (g_moonCar && g_moonVeh.valid()) setMoon(g_moonVeh, true);  // the game may put gravity back
    if (g_lights && g_lightsVeh.valid()) setLights(g_lightsVeh, g_lights);
}

}  // namespace extras
