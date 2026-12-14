// Workshop Trainer - more jobs (1.3.0, World > Jobs): Firefighter, Courier and Car Delivery. Like the Taxi and
// Police jobs: a call with a blip, a banner with distance and time, pay into your wallet through the game's own money
// transaction (worldsmith by worldsmithh) when Pay in Cash is on.
//   * Firefighter: a fire breaks out at a named place (several script fires). Get there and put it out: aim at the
//     flames on foot and they go out along your line of sight (the game has no extinguisher weapon), or let a fire
//     truck's cannon do it. Paid by the fires out and the time left.
//   * Courier: pick up a package at one place, deliver it to another before the clock runs out.
//   * Car Delivery: a parked car nearby is marked; drive it to the client. Paid by distance, less the damage it took.
// Built on natives the trainer already uses: START_SCRIPT_FIRE (Chaos, fire ammo), GET_NUMBER_OF_FIRES_IN_RANGE,
// STOP_FIRE_IN_RANGE, entity health, blips, the location catalogue.
#include "kerosene.h"
#include "workshop_achievements.hpp"
#include "workshop_language.hpp"
#include "workshop_money_transaction.hpp"

#include <cmath>
#include <random>

namespace jobs2 {
namespace {
namespace pd = engine::ped;

enum class Job { None, Fire, Courier, Car };
enum class Stage { Off, Waiting, ToPickup, ToDrop, Fighting };

bool g_fire = false, g_courier = false, g_car = false, g_pay = true;
Job g_job = Job::None;
Stage g_stage = Stage::Off;
int g_blip = 0, g_fireCount = 0, g_done = 0;
long long g_earned = 0;
Vector3 g_at{}, g_drop{};
std::string g_place, g_dropName;
double g_until = 0, g_next = 0, g_started = 0, g_nextSpray = 0, g_lastPayUntil = 0;
float g_meters = 0;
Vehicle g_carVeh{};
std::string g_lastPay;
std::mt19937 g_rng{std::random_device{}()};

std::string ru(const char* s) { return workshop::russian(s); }
float dist2d(Vector3 a, Vector3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }
bool active() { return g_fire || g_courier || g_car; }

void clearBlip() { if (g_blip) engine::blips::remove(g_blip); }
void blipAt(Vector3 p) {
    clearBlip();
    if (engine::blips::available()) g_blip = engine::blips::addAt(toVec3(p), util::joaat("blip_style_objective"));
}

void pay(int amount, const std::string& line) {
    g_earned += amount;
    ++g_done;
    g_lastPay = line;
    g_lastPayUntil = util::now() + 6.0;
    util::notify("%s", line.c_str());
    if (g_pay && moneytx::supported()) {
        const long long a = amount;
        jobs::post("Job pay", [a] {
            moneytx::Receipt r;
            const moneytx::Result res = moneytx::credit(false, a, r);
            util::log("jobs: pay $%lld: result %d, cash %lld -> %lld", a, int(res), (long long)r.before, (long long)r.after);
        });
    }
}

void finish(const char* why) {
    clearBlip();
    if (g_job == Job::Fire) FIRE::STOP_FIRE_IN_RANGE(g_at, 25.f);  // nothing left burning behind a failed call
    if (g_carVeh.valid() && game::exists(g_carVeh)) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_carVeh, FALSE, FALSE);
    g_carVeh = Vehicle{};
    g_job = Job::None;
    g_stage = active() ? Stage::Waiting : Stage::Off;
    g_next = util::now() + 8.0;
    if (why) util::notify(why);
}

Job pickJob() {
    std::vector<Job> on;
    if (g_fire) on.push_back(Job::Fire);
    if (g_courier) on.push_back(Job::Courier);
    if (g_car) on.push_back(Job::Car);
    if (on.empty()) return Job::None;
    return on[std::uniform_int_distribution<size_t>(0, on.size() - 1)(g_rng)];
}

bool startFire(double now) {
    const Vector3 me = game::coords(game::me());
    if (!locations::randomPlace(me, 300.f, 1300.f, &g_place, &g_at)) return false;
    float gz = 0;
    if (game::groundZ(g_at, &gz)) g_at.z = gz;
    g_fireCount = std::uniform_int_distribution<int>(4, 8)(g_rng);
    for (int i = 0; i < g_fireCount; ++i) {
        const float a = std::uniform_real_distribution<float>(0.f, 6.2831853f)(g_rng), r = std::uniform_real_distribution<float>(0.f, 7.f)(g_rng);
        Vector3 p = game::vec(g_at.x + r * std::cos(a), g_at.y + r * std::sin(a), g_at.z);
        float z = 0;
        if (game::groundZ(p, &z)) p.z = z;
        FIRE::START_SCRIPT_FIRE(p, 8.f, Any(0), 1.0f, 0);
    }
    g_meters = dist2d(me, g_at);
    g_until = now + 60.0 + g_meters / 12.0 + 90.0;  // drive there, then about a minute and a half to put it out
    blipAt(g_at);
    util::notify("Fire reported at %s: %d fires (blip on the map)", g_place.c_str(), g_fireCount);
    return true;
}

bool startCourier(double now) {
    const Vector3 me = game::coords(game::me());
    if (!locations::randomPlace(me, 120.f, 700.f, &g_place, &g_at)) return false;
    if (!locations::randomPlace(g_at, 500.f, 2000.f, &g_dropName, &g_drop)) return false;
    g_meters = dist2d(g_at, g_drop);
    g_until = now + 60.0 + dist2d(me, g_at) / 12.0;
    blipAt(g_at);
    util::notify("Courier: pick up a package at %s (blip on the map)", g_place.c_str());
    return true;
}

bool startCar(double now) {
    const Vector3 me = game::coords(game::me());
    std::vector<Vehicle> cands;
    for (const Vehicle& v : game::nearbyVehicles(250.f, 60)) {
        if (!game::exists(v) || v == game::vehicle()) continue;
        if (engine::vehicle::pedInSeat(toHandle(v), -1).valid()) continue;  // parked: nobody at the wheel
        const float d = game::dist(game::coords(v), me);
        if (d >= 50.f && d <= 250.f) cands.push_back(v);
    }
    if (cands.empty()) return false;
    g_carVeh = cands[std::uniform_int_distribution<size_t>(0, cands.size() - 1)(g_rng)];
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_carVeh, TRUE, TRUE);
    g_at = game::coords(g_carVeh);
    g_place = models::prettyName(peds::nameOf(game::modelOf(g_carVeh)));
    if (!locations::randomPlace(g_at, 600.f, 2200.f, &g_dropName, &g_drop)) { finish(nullptr); return false; }
    g_meters = dist2d(g_at, g_drop);
    g_until = now + 240.0;
    blipAt(g_at);
    if (g_blip) engine::blips::attach(g_blip, toHandle(g_carVeh));
    util::notify("Car Delivery: collect the %s (blip on the map) and bring it to %s", g_place.c_str(), g_dropName.c_str());
    return true;
}

void dispatch(double now) {
    if (now < g_next) return;
    g_next = now + 5.0;
    const Job j = pickJob();
    bool ok = false;
    switch (j) {
    case Job::Fire: ok = startFire(now); break;
    case Job::Courier: ok = startCourier(now); break;
    case Job::Car: ok = startCar(now); break;
    default: return;
    }
    if (!ok) return;
    g_job = j;
    g_started = now;
    g_stage = j == Job::Fire ? Stage::Fighting : Stage::ToPickup;
}

// Aiming on foot near the fire: whatever burns along your line of sight, up to 14 m, goes out.
void spray(double now) {
    if (now < g_nextSpray) return;
    g_nextSpray = now + 0.25;
    if (!engine::world::playerAiming() || game::vehicle().valid()) return;
    const Vector3 me = game::coords(game::me());
    if (dist2d(me, g_at) > 25.f) return;
    const Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    for (float s = 2.f; s <= 14.f; s += 2.f) {
        const Vector3 p = game::vec(me.x + d.x * s, me.y + d.y * s, me.z + 0.3f + d.z * s);
        FIRE::STOP_FIRE_IN_RANGE(p, 1.8f);
    }
}

void fireTick(double now) {
    spray(now);
    const int left = FIRE::GET_NUMBER_OF_FIRES_IN_RANGE(g_at, 20.f);
    const float d = dist2d(game::coords(game::me()), g_at);
    if (left == 0 && d < 60.f) {
        const int amount = 200 + 40 * g_fireCount + int(std::max(0.0, g_until - now));
        achievements::add(workshop::ach::Stat::FiresOut);
        pay(amount, util::fmt(ru("Fire out: $%d").c_str(), amount));
        return finish(nullptr);
    }
    if (left == 0) return finish("The fire burnt itself out before you got there");
    if (now > g_until) return finish("Too late: the fire took the place");
}

void courierTick(double now) {
    const Vector3 me = game::coords(game::me());
    const Vehicle v = game::vehicle();
    const bool slow = !v.valid() || ENTITY::GET_ENTITY_SPEED(v) < 3.f;
    if (g_stage == Stage::ToPickup) {
        if (dist2d(me, g_at) < 25.f && slow) {
            g_stage = Stage::ToDrop;
            g_until = now + 40.0 + g_meters / 13.0;
            blipAt(g_drop);
            util::notify("Package on board: deliver it to %s (%.1f km) in %.0f s", g_dropName.c_str(), g_meters / 1000.f, g_until - now);
        } else if (now > g_until) {
            return finish("The package was handed to someone else");
        }
        return;
    }
    if (dist2d(me, g_drop) < 25.f && slow) {
        const int amount = 60 + int(g_meters * 0.05f) + int(2.0 * std::max(0.0, g_until - now));
        achievements::add(workshop::ach::Stat::Deliveries);
        pay(amount, util::fmt(ru("Package delivered: $%d").c_str(), amount));
        return finish(nullptr);
    }
    if (now > g_until) finish("Too late: the client cancelled the delivery");
}

void carTick(double now) {
    if (!g_carVeh.valid() || !game::exists(g_carVeh) || ENTITY::IS_ENTITY_DEAD(g_carVeh)) return finish("The car is wrecked: delivery cancelled");
    const Vehicle v = game::vehicle();
    if (g_stage == Stage::ToPickup) {
        if (v == g_carVeh) {
            g_stage = Stage::ToDrop;
            g_until = now + 60.0 + g_meters / 14.0;
            blipAt(g_drop);
            util::notify("Got it: bring the %s to %s (%.1f km) without a scratch", g_place.c_str(), g_dropName.c_str(), g_meters / 1000.f);
        } else if (now > g_until) {
            finish("Someone else took the car");
        }
        return;
    }
    if (dist2d(game::coords(g_carVeh), g_drop) < 30.f && ENTITY::GET_ENTITY_SPEED(g_carVeh) < 2.f) {
        const int maxHp = std::max(1, ENTITY::GET_ENTITY_MAX_HEALTH(g_carVeh, FALSE));
        const float condition = std::max(0.f, std::min(1.f, float(ENTITY::GET_ENTITY_HEALTH(g_carVeh)) / float(maxHp)));
        const int base = 150 + int(g_meters * 0.06f);
        const int amount = std::max(20, int(base * condition));
        achievements::add(workshop::ach::Stat::Deliveries);
        pay(amount, util::fmt(ru("Car delivered (%d%% condition): $%d").c_str(), int(condition * 100.f), amount));
        return finish(nullptr);
    }
    if (now > g_until) finish("Too late: the client found another car");
}
}  // namespace

void tick(double now) {
    if (!active()) {
        if (g_stage != Stage::Off) { finish(nullptr); g_stage = Stage::Off; }
        return;
    }
    if (!game::exists(game::me())) return;
    if (pd::isDown(toHandle(game::me()))) {
        if (g_job != Job::None) finish("You're down: the job is off");
        return;
    }
    if (g_stage == Stage::Off) { g_stage = Stage::Waiting; g_next = now + 3.0; }
    switch (g_job) {
    case Job::None: dispatch(now); break;
    case Job::Fire: fireTick(now); break;
    case Job::Courier: courierTick(now); break;
    case Job::Car: carTick(now); break;
    }
}

void draw() {
    if (ui::hidden() || !active()) return;
    const double now = util::now();
    const Vector3 me = game::coords(game::me());
    std::string line;
    switch (g_job) {
    case Job::None: line = ru("JOBS: waiting for a call..."); break;
    case Job::Fire:
        line = util::fmt(ru("FIRE: %s  |  %d burning  |  %.0f m  |  %.0f s").c_str(), g_place.c_str(),
                         FIRE::GET_NUMBER_OF_FIRES_IN_RANGE(g_at, 20.f), util::meters10(dist2d(me, g_at)), std::max(0.0, g_until - now));
        if (dist2d(me, g_at) < 30.f) line += "  |  " + ru("aim at the flames to put them out");
        break;
    case Job::Courier:
        line = g_stage == Stage::ToPickup
            ? util::fmt(ru("COURIER: pick up at %s  |  %.0f m  |  %.0f s").c_str(), g_place.c_str(), util::meters10(dist2d(me, g_at)), std::max(0.0, g_until - now))
            : util::fmt(ru("COURIER: deliver to %s  |  %.0f m  |  %.0f s").c_str(), g_dropName.c_str(), util::meters10(dist2d(me, g_drop)), std::max(0.0, g_until - now));
        break;
    case Job::Car:
        line = g_stage == Stage::ToPickup
            ? util::fmt(ru("CAR DELIVERY: collect the %s  |  %.0f m").c_str(), g_place.c_str(), util::meters10(dist2d(me, game::coords(g_carVeh))))
            : util::fmt(ru("CAR DELIVERY: to %s  |  %.0f m  |  %.0f s").c_str(), g_dropName.c_str(), util::meters10(dist2d(me, g_drop)), std::max(0.0, g_until - now));
        break;
    }
    if (now < g_lastPayUntil) line += "  |  " + g_lastPay;
    const float w = ui::PX(700), h = ui::PY(38), y = 0.12f;
    ui::rect(0.5f - w * 0.5f, y, w, h, 0x0A0713C8);
    ui::rect(0.5f - w * 0.5f, y, w, ui::PY(2), 0xFF8A3DFF);
    ui::text(line, 0.5f, y + h * 0.5f, 0.023f, 0xFFC08AFF, 1);
}

void reset() {
    g_fire = g_courier = g_car = false;
    finish(nullptr);
    g_stage = Stage::Off;
}

void rows(int menu) {
    auto changed = [] { if (!active()) finish(nullptr); else if (g_job == Job::None) g_next = 0; };
    ui::get(menu)
        .toggle("Firefighter Job", &g_fire, "Fires break out around the city (blip on the map). Get there and put them out: on "
                "foot, aim at the flames and they go out along your line of sight, or use a fire truck's cannon. Paid by the "
                "fires out and the time left.", changed)
        .toggle("Courier Job", &g_courier, "Pick up a package at one place and deliver it to another before the clock runs out. "
                "Any vehicle, or on foot if you're fast.", changed)
        .toggle("Car Delivery Job", &g_car, "A parked car nearby is marked: take it and drive it to the client. Paid by distance, "
                "less the damage it took on the way.", changed)
        .toggle("Pay in Cash", &g_pay, "Pay for these jobs goes into your wallet through the game's own money transaction. Off: "
                "only counted here.")
        .info("Jobs Done", "Fires, packages and cars this session, and the pay.", [] { return util::fmt("%d  |  $%lld", g_done, g_earned); })
        .action("Skip This Call", "Drops the current fire, package or car and waits for the next call.", [] {
            if (g_job != Job::None) finish("Call skipped");
        });
}

}  // namespace jobs2
