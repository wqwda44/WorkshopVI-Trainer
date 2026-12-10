// Workshop Trainer - sixth batch (0.11.0): Fire Trail, Battering Ram, Car Magnet, Zero-G Zone, Ejector Seat, Freeze Gun,
// Levitation Gun, Sticky Bomb, Time-Lapse, Instant Getaway. Natives only; nothing here writes game memory.
#include "kerosene.h"

#include <random>

namespace fun2 {
namespace {

std::mt19937 g_rng{std::random_device{}()};
constexpr uint64_t kVehGravity = 0x588ADBCC60B33179ull, kExplodeVeh = 0x13A896288A231261ull;

Vector3 velocityOf(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }
bool keptVehicle(const Vehicle& v) {
    if (!v.valid() || v == game::vehicle() || v == Vehicle(PLAYER::GET_PLAYERS_LAST_VEHICLE())) return true;
    for (int s = -1; s < 3; ++s) {
        const Ped o = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, s);
        if (o.valid() && (o == game::me() || PED::IS_PED_A_PLAYER(o) || bodyguards::isBodyguard(o))) return true;
    }
    return false;
}

// ---- Fire Trail ----
bool g_fireTrail = false;
double g_nextFire = 0;
void fireTrailTick(double now) {
    const Vehicle v = game::vehicle();
    if (!v.valid() || now < g_nextFire || ENTITY::GET_ENTITY_SPEED(v) < 4.f) return;
    g_nextFire = now + 0.12;
    FIRE::START_SCRIPT_FIRE(game::offset(v, 0.f, -3.5f, -0.4f), 2.f, Any(0), 1.0f, 0);
}

// ---- Battering Ram: vehicles you hit hard blow up ----
bool g_ram = false;
double g_nextRam = 0;
void ramTick(double now) {
    const Vehicle v = game::vehicle();
    if (!v.valid() || now < g_nextRam || ENTITY::GET_ENTITY_SPEED(v) < 12.f) return;
    g_nextRam = now + 0.05;
    const Vector3 c = game::coords(v);
    for (const Vehicle& o : game::nearbyVehicles(8.f, 16)) {
        if (!game::exists(o) || keptVehicle(o)) continue;
        if (game::dist(game::coords(o), c) < 4.5f) {
            VEHICLE::EXPLODE_VEHICLE(o, TRUE, FALSE, Entity{});
            ENTITY::SET_ENTITY_VELOCITY(o, game::vec(0, 0, 12.f));
        }
    }
}

// ---- Car Magnet: your car pulls the traffic around it ----
bool g_magnet = false;
double g_nextMagnet = 0;
void magnetTick(double now) {
    const Vehicle v = game::vehicle();
    if (!v.valid() || now < g_nextMagnet) return;
    g_nextMagnet = now + 0.1;
    const Vector3 c = game::offset(v, 0.f, -8.f, 0.f);
    for (const Vehicle& o : game::nearbyVehicles(45.f, 24)) {
        if (!game::exists(o) || keptVehicle(o)) continue;
        const Vector3 at = game::coords(o);
        const float dx = c.x - at.x, dy = c.y - at.y, l = std::sqrt(dx * dx + dy * dy);
        if (l < 6.f || l > 45.f) continue;
        const Vector3 vel = velocityOf(o);
        const float pull = 9.f / l;
        ENTITY::SET_ENTITY_VELOCITY(o, game::vec(vel.x + dx * pull * 0.5f, vel.y + dy * pull * 0.5f, vel.z));
    }
}

// ---- Zero-G Zone: vehicles around you lose gravity ----
bool g_zeroG = false;
double g_nextZeroG = 0;
std::vector<Vehicle> g_floaty;
void zeroGTick(double now) {
    if (now < g_nextZeroG || !game::nativeOk(kVehGravity)) return;
    g_nextZeroG = now + 0.5;
    for (const Vehicle& o : game::nearbyVehicles(60.f, 40)) {
        if (!game::exists(o) || o == game::vehicle()) continue;
        VEHICLE::SET_VEHICLE_GRAVITY(o, FALSE);
        if (std::find(g_floaty.begin(), g_floaty.end(), o) == g_floaty.end()) {
            g_floaty.push_back(o);
            ENTITY::SET_ENTITY_VELOCITY(o, game::vec(0, 0, 1.5f));
        }
    }
}
void zeroGOff() {
    for (const Vehicle& o : g_floaty) if (game::exists(o)) VEHICLE::SET_VEHICLE_GRAVITY(o, TRUE);
    g_floaty.clear();
}

// ---- Ejector Seat ----
double g_ejectSafeUntil = 0;
bool g_ejectInvuln = false;
void eject() {
    const Vehicle v = game::vehicle();
    if (!v.valid()) return util::notify("Get in a vehicle first");
    const Ped me = game::me();
    const Vector3 vel = velocityOf(v);
    game::teleport(me, game::offset(v, 0.f, 0.f, 3.5f));
    if (!player::state().god) { ENTITY::SET_ENTITY_INVINCIBLE(me, TRUE); g_ejectInvuln = true; }
    g_ejectSafeUntil = util::now() + 8.0;
    ENTITY::SET_ENTITY_VELOCITY(me, game::vec(vel.x * 0.5f, vel.y * 0.5f, 30.f));
    util::notify("Ejected!");
}
void ejectTick(double now) {
    if (g_ejectSafeUntil == 0) return;
    const Ped me = game::me();
    if (now > g_ejectSafeUntil || (now > g_ejectSafeUntil - 7.0 && !ENTITY::IS_ENTITY_IN_AIR(me))) {
        if (g_ejectInvuln && !player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
        g_ejectInvuln = false;
        g_ejectSafeUntil = 0;
    }
}

// ---- Freeze Gun / Levitation Gun ----
bool g_freezeGun = false, g_levGun = false;
double g_nextGun = 0;
struct Floating { Entity e; double until; };
std::vector<Floating> g_floating;
std::vector<Entity> g_frozen;
void gunsTick(double now) {
    for (auto it = g_floating.begin(); it != g_floating.end();) {
        if (!game::exists(it->e) || now > it->until) { it = g_floating.erase(it); continue; }
        ENTITY::SET_ENTITY_VELOCITY(it->e, game::vec(0, 0, 2.2f));
        ++it;
    }
    if (now < g_nextGun || !PED::IS_PED_SHOOTING(game::me())) return;
    const Entity e = game::aimedEntity();
    if (!e.valid() || !game::exists(e) || e == game::me()) return;
    g_nextGun = now + 0.3;
    // Holding fire on one target used to freeze and unfreeze it every 0.3 s; it now changes once per 1.5 s.
    static Entity lastToggled{};
    static double lastToggleAt = 0;
    if (g_freezeGun && !(e == lastToggled && now - lastToggleAt < 1.5)) {
        lastToggled = e;
        lastToggleAt = now;
        const bool frozen = std::find(g_frozen.begin(), g_frozen.end(), e) != g_frozen.end();
        ENTITY::FREEZE_ENTITY_POSITION(e, frozen ? FALSE : TRUE);
        if (frozen) g_frozen.erase(std::remove(g_frozen.begin(), g_frozen.end(), e), g_frozen.end());
        else g_frozen.push_back(e);
    }
    if (g_levGun) {
        if (game::isPed(e)) PED::SET_PED_CAN_RAGDOLL(e, TRUE);
        auto it = std::find_if(g_floating.begin(), g_floating.end(), [&](const Floating& f) { return f.e == e; });
        if (it != g_floating.end()) it->until = now + 6.0;  // shot again: floats longer, not twice
        else g_floating.push_back({e, now + 6.0});
    }
}
void unfreezeAll() {
    for (const Entity& e : g_frozen) if (game::exists(e)) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    g_frozen.clear();
}

// ---- Sticky Bomb ----
std::vector<Entity> g_bombs;
void plantBomb() {
    const Entity e = game::aimedEntity();
    if (!e.valid() || !game::exists(e)) return util::notify("Aim at a vehicle or a person first");
    if (std::find(g_bombs.begin(), g_bombs.end(), e) == g_bombs.end()) g_bombs.push_back(e);
    util::notify("Bomb planted (%d ready)", int(g_bombs.size()));
}
void detonate() {
    int n = 0;
    const Vector3 me = game::coords(game::me());
    for (const Entity& e : g_bombs) {
        if (!game::exists(e)) continue;
        const Vector3 at = game::coords(e);
        if (game::dist(at, me) < 6.f) continue;  // never on top of you
        FIRE::ADD_EXPLOSION(at, 0, 3.0f, TRUE, FALSE, 1.0f);
        if (!game::isPed(e) && game::nativeOk(kExplodeVeh)) VEHICLE::EXPLODE_VEHICLE(e, TRUE, FALSE, Entity{});
        ++n;
    }
    g_bombs.clear();
    util::notify(n ? "Boom: %d" : "No bombs to set off", n);
}

// ---- Time-Lapse ----
bool g_timeLapse = false;
int g_lapseSpeed = 1;  // index into game minutes per real second
const float kLapse[4] = {2.f, 6.f, 20.f, 60.f};
double g_lastLapse = 0, g_lapseCarry = 0;
void timeLapseTick(double now) {
    const double dt = g_lastLapse == 0 ? 0 : std::min(0.2, now - g_lastLapse);
    g_lastLapse = now;
    g_lapseCarry += dt * kLapse[g_lapseSpeed];
    if (g_lapseCarry < 1.0) return;
    const int add = int(g_lapseCarry);
    g_lapseCarry -= add;
    int m = CLOCK::GET_CLOCK_MINUTES() + add, h = CLOCK::GET_CLOCK_HOURS();
    h = (h + m / 60) % 24;
    m %= 60;
    CLOCK::SET_CLOCK_TIME(h, m, 0, FALSE);
}

// ---- Instant Getaway ----
void getawayJob() {
    std::vector<uint64_t> keys;
    for (const models::Model& m : models::list(models::VEHICLES))
        if (m.state == 1 && (m.category == "Super" || m.category == "Sports")) keys.push_back(m.key);
    if (keys.empty()) return util::notify("No fast car models available");
    const uint64_t key = keys[std::uniform_int_distribution<size_t>(0, keys.size() - 1)(g_rng)];
    if (!game::loadModel(key, 5000)) return util::notify("Couldn't load the car");
    const Ped me = game::me();
    Vehicle v;
    const bool ok = game::createVehicle(key, game::offset(me, 0.f, 4.f, 0.5f), game::heading(me), &v);
    game::releaseModel(key);
    if (!ok || !v.valid()) return util::notify("Couldn't make the car");
    vtrackers::watch(v, false);
    PED::SET_PED_INTO_VEHICLE(me, v, -1);
    PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me);
    VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 25.f, FALSE);
    util::notify("Getaway! Wanted level cleared");
}
}  // namespace

void vehicleRows(int menu) {
    ui::get(menu)
        .toggle("Fire Trail", &g_fireTrail, "Your vehicle leaves a trail of fire behind it.")
        .toggle("Battering Ram", &g_ram, "Vehicles you hit at speed blow up and fly.")
        .toggle("Car Magnet", &g_magnet, "Your vehicle pulls the traffic around it into a train behind you.")
        .action("Ejector Seat", "Fires you out of the vehicle high into the air. You can't be hurt until you land.", eject)
        .action("Instant Getaway", "A random super or sports car appears, you're put behind the wheel at speed and your wanted level is cleared.", [] {
            jobs::post("Getaway car", getawayJob);
        });
}

void worldRows(int menu) {
    ui::get(menu).toggle("Zero-G Zone", &g_zeroG, "Every vehicle around you loses its gravity and drifts up. Switching it off brings them down.", [] {
        if (!g_zeroG) zeroGOff();
    });
}

void weaponRows(int menu) {
    ui::get(menu)
        .toggle("Freeze Gun", &g_freezeGun, "Shoot a person or vehicle to freeze it in place; shoot it again to let it go.", [] {
            if (!g_freezeGun) unfreezeAll();
        })
        .toggle("Levitation Gun", &g_levGun, "Shoot a person or vehicle and it floats up into the sky for a few seconds.")
        .action("Plant Sticky Bomb", "Aim at a vehicle or a person and pick this to plant a bomb on it. Plant as many as you like.", plantBomb)
        .action("Detonate Sticky Bombs", "Sets off every bomb you planted (not ones within 6 m of you).", detonate);
}

void timeRows(int menu) {
    settingsm::keepInt("x_timelapse_speed", &g_lapseSpeed, 0, 3);
    ui::get(menu)
        .toggle("Time-Lapse", &g_timeLapse, "The clock races: watch days go by in minutes.", [] { g_lastLapse = 0; g_lapseCarry = 0; })
        .list("Time-Lapse Speed", &g_lapseSpeed, {"2 min/s", "6 min/s", "20 min/s", "1 h/s"}, "Game minutes per real second.");
}

void tick(double now) {
    if (!game::exists(game::me())) return;
    if (g_fireTrail) fireTrailTick(now);
    if (g_ram) ramTick(now);
    if (g_magnet) magnetTick(now);
    if (g_zeroG) zeroGTick(now);
    ejectTick(now);
    if (g_freezeGun || g_levGun || !g_floating.empty()) gunsTick(now);
    if (g_timeLapse) timeLapseTick(now);
}

void reset() {
    g_fireTrail = g_ram = g_magnet = false;
    if (g_zeroG) { g_zeroG = false; zeroGOff(); }
    g_freezeGun = g_levGun = false;
    unfreezeAll();
    g_floating.clear();
    g_bombs.clear();
    g_timeLapse = false;
}

}  // namespace fun2
