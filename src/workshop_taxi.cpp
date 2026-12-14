// Workshop Trainer - Taxi Job and Paramedic Job (1.2.0, World > Jobs). Paramedic: the same pick-up, but the fare is
// a patient, the drop-off is the nearest hospital of the location catalogue and the clock is strict (paid more the
// faster you are; too slow and they don't make it). Taxi Job: fares wave you down, you drive them to a named place from
// the location catalogue and get paid by distance, with a tip for a quick ride. Built on the engine's tested ped and
// vehicle helpers (the bodyguards use them: seating, leaving, standing still) and blips; the walk to your car is the
// game's own enter-vehicle task, with the seat helper as a fallback. The fare is paid like a bounty reward: the
// game's own money transaction (worldsmith by worldsmithh), when Get Paid in Cash is on.
#include "kerosene.h"
#include "workshop_achievements.hpp"
#include "workshop_language.hpp"
#include "workshop_money_transaction.hpp"

#include <cmath>
#include <random>

namespace taxi {
namespace {
namespace pd = engine::ped;

enum class Stage { Off, Hailing, Boarding, Riding, Leaving };

bool g_on = false, g_pay = true, g_medic = false;
bool active() { return g_on || g_medic; }
Stage g_stage = Stage::Off;
Ped g_fare{};
Vehicle g_cab{};
int g_fareBlip = 0, g_destBlip = 0;
Vector3 g_dest{}, g_start{};
std::string g_destName;
double g_stageSince = 0, g_rideStart = 0, g_par = 0, g_nextFare = 0, g_outSince = 0;
float g_rideMeters = 0;
int g_rides = 0;
long long g_earned = 0;
std::string g_lastPay;
double g_lastPayUntil = 0;
std::mt19937 g_rng{std::random_device{}()};

constexpr uint64_t kEnterVehicle = 0xB92F63573DF1AF55ull;

std::string ru(const char* s) { return workshop::russian(s); }
float dist2d(Vector3 a, Vector3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }
engine::Handle H(const Entity& e) { return toHandle(e); }

void clearBlips() {
    if (g_fareBlip) engine::blips::remove(g_fareBlip);
    if (g_destBlip) engine::blips::remove(g_destBlip);
}

void releaseFare(bool walkAway) {
    if (g_fare.valid() && game::exists(g_fare)) {
        if (walkAway && pd::inAnyVehicle(H(g_fare))) pd::leaveVehicle(H(g_fare));
        else if (walkAway) pd::clearTasks(H(g_fare), false);
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_fare, FALSE, FALSE);
    }
    g_fare = Ped{};
}

void endRide(const char* why) {
    clearBlips();
    releaseFare(true);
    g_stage = active() ? Stage::Hailing : Stage::Off;
    g_nextFare = util::now() + 6.0;
    if (why) util::notify(why);
}

// Someone on the pavement nearby: a human, on foot, alive, nobody of yours.
Ped findFare() {
    const Vector3 me = game::coords(game::me());
    std::vector<Ped> cands;
    for (const Ped& p : game::nearbyPeds(130.f, 80)) {
        if (!game::exists(p) || p == game::me() || p == game::basePed() || bodyguards::isBodyguard(p)) continue;
        const engine::Handle h = H(p);
        if (pd::isPlayer(h) || !pd::isHuman(h) || pd::isDown(h) || pd::inAnyVehicle(h) || pd::vehicleUsing(h).valid()) continue;
        const float d = game::dist(game::coords(p), me);
        if (d >= 20.f && d <= 130.f) cands.push_back(p);
    }
    if (cands.empty()) return Ped{};
    return cands[std::uniform_int_distribution<size_t>(0, cands.size() - 1)(g_rng)];
}

void hail(double now) {
    if (now < g_nextFare) return;
    const Vehicle v = game::vehicle();
    if (!v.valid()) { g_nextFare = now + 2.0; return; }
    g_fare = findFare();
    if (!g_fare.valid()) { g_nextFare = now + 4.0; return; }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_fare, TRUE, TRUE);
    pd::ignoreEvents(H(g_fare));
    pd::standStill(H(g_fare));
    if (engine::blips::available()) {
        g_fareBlip = engine::blips::addAt(toVec3(game::coords(g_fare)), util::joaat("blip_style_objective"));
        if (g_fareBlip) engine::blips::attach(g_fareBlip, H(g_fare));
    }
    g_stage = Stage::Hailing;
    g_stageSince = now;
    util::notify(g_medic ? "Patient waiting: pick them up (blip on the map)" : "Fare waiting: pick them up (blip on the map)");
}

int freeSeat(const Vehicle& v) {
    for (int s : {1, 2, 0, 3, 4, 5})  // the back first, like a taxi
        if (engine::vehicle::seatFree(H(v), s)) return s;
    return -1;
}

void board(double now) {
    const Vehicle v = game::vehicle();
    const int seat = freeSeat(v);
    if (seat < 0) return endRide("No free seat for the fare");
    g_cab = v;
    if (game::nativeOk(kEnterVehicle)) TASK::TASK_ENTER_VEHICLE(g_fare, v, 12000, seat, 1.f, 1);
    else pd::putInVehicle(H(g_fare), H(v), seat);
    g_stage = Stage::Boarding;
    g_stageSince = now;
}

void depart(double now) {
    const Vector3 at = game::coords(game::me());
    std::string name;
    Vector3 dest{};
    if (g_medic ? !locations::nearestHospital(at, 250.f, &name, &dest) && !locations::randomPlace(at, 400.f, 2200.f, &name, &dest)
                : !locations::randomPlace(at, 400.f, 2200.f, &name, &dest)) {
        const float a = std::uniform_real_distribution<float>(0.f, 6.2831853f)(g_rng), r = 800.f;
        dest = game::vec(at.x + r * std::cos(a), at.y + r * std::sin(a), at.z);
        name = ru("a quiet corner");
    }
    g_dest = dest;
    g_destName = name;
    g_start = at;
    g_rideMeters = dist2d(at, dest);
    g_rideStart = now;
    g_par = g_medic ? 30.0 + g_rideMeters / 15.0 : 25.0 + g_rideMeters / 14.0;  // about 50 km/h door to door
    if (g_fareBlip) engine::blips::remove(g_fareBlip);
    if (engine::blips::available()) g_destBlip = engine::blips::addAt(toVec3(dest), util::joaat("blip_style_objective"));
    g_stage = Stage::Riding;
    g_stageSince = now;
    if (g_medic) util::notify("Patient on board: get them to %s (%.1f km) in %.0f s", name.c_str(), g_rideMeters / 1000.f, g_par);
    else util::notify("Fare: \"Take me to %s\" (%.1f km)", name.c_str(), g_rideMeters / 1000.f);
}

void arrive(double now) {
    const double took = now - g_rideStart;
    const int fare = g_medic ? int(150.f + g_rideMeters * 0.05f) : int(25.f + g_rideMeters * 0.045f);
    const int tip = g_medic ? int(3.0 * std::max(0.0, g_par - took)) : took <= g_par ? int(fare * (took <= g_par * 0.75 ? 0.4 : 0.2)) : 0;
    const long long total = fare + tip;
    g_earned += total;
    ++g_rides;
    achievements::add(g_medic ? workshop::ach::Stat::Patients : workshop::ach::Stat::TaxiFares);
    if (g_medic) g_lastPay = util::fmt(ru("Patient saved: $%d + $%d for speed").c_str(), fare, tip);
    else g_lastPay = tip ? util::fmt(ru("Fare $%d + tip $%d").c_str(), fare, tip) : util::fmt(ru("Fare $%d").c_str(), fare);
    g_lastPayUntil = now + 6.0;
    util::notify("%s (%.0f s)", g_lastPay.c_str(), took);
    if (g_pay && moneytx::supported()) {
        jobs::post("Taxi fare", [total] {
            moneytx::Receipt r;
            const moneytx::Result res = moneytx::credit(false, total, r);
            util::log("taxi: fare $%lld: result %d, cash %lld -> %lld", total, int(res), (long long)r.before, (long long)r.after);
        });
    }
    clearBlips();
    pd::leaveVehicle(H(g_fare));
    g_stage = Stage::Leaving;
    g_stageSince = now;
}
}  // namespace

void tick(double now) {
    if (g_stage == Stage::Off) {
        if (active()) { g_stage = Stage::Hailing; g_nextFare = now; }
        return;
    }
    if (!active()) { endRide(nullptr); g_stage = Stage::Off; return; }
    const Ped me = game::me();
    if (!game::exists(me) || pd::isDown(H(me))) return endRide("Taxi ride over: you're down");
    if (g_stage == Stage::Hailing && !g_fare.valid()) return hail(now);
    if (!g_fare.valid() || !game::exists(g_fare) || pd::isDown(H(g_fare))) return endRide("The fare is gone");
    const Vehicle v = game::vehicle();
    switch (g_stage) {
    case Stage::Hailing: {
        if (now - g_stageSince > 120.0) return endRide("The fare gave up waiting");
        if (!v.valid()) return;
        const float d = game::dist(game::coords(v), game::coords(g_fare));
        if (d < 12.f && ENTITY::GET_ENTITY_SPEED(v) < 3.f) board(now);
        return;
    }
    case Stage::Boarding:
        if (pd::inAnyVehicle(H(g_fare)) && pd::vehicleUsing(H(g_fare)) == H(g_cab)) return depart(now);
        if (now - g_stageSince > 12.0) {  // stuck on the way: seat them
            const int seat = freeSeat(g_cab);
            if (seat < 0 || !pd::putInVehicle(H(g_fare), H(g_cab), seat)) return endRide("The fare couldn't get in");
        }
        if (v != g_cab) return endRide("You drove off without the fare");
        return;
    case Stage::Riding: {
        if (v != g_cab) {
            if (g_outSince == 0) g_outSince = now;
            if (now - g_outSince > 15.0) { g_outSince = 0; return endRide("You left the cab: the fare walked off"); }
            return;
        }
        g_outSince = 0;
        if (g_medic && now - g_rideStart > g_par) return endRide("Too slow: the patient didn't make it");
        if (dist2d(game::coords(v), g_dest) < 35.f && ENTITY::GET_ENTITY_SPEED(v) < 3.f) arrive(now);
        return;
    }
    case Stage::Leaving:
        if (!pd::inAnyVehicle(H(g_fare)) || now - g_stageSince > 6.0) {
            releaseFare(true);
            g_stage = Stage::Hailing;
            g_nextFare = now + 5.0;
        }
        return;
    default: return;
    }
}

void draw() {
    if (ui::hidden() || g_stage == Stage::Off) return;
    const double now = util::now();
    std::string line;
    if (g_medic) {
        if (g_stage == Stage::Hailing && !g_fare.valid()) line = ru(game::vehicle().valid() ? "AMBULANCE: waiting for a call..." : "AMBULANCE: get in a vehicle");
        else if (g_stage == Stage::Hailing && g_fare.valid())
            line = util::fmt(ru("AMBULANCE: pick up the patient  |  %.0f m").c_str(), util::meters10(game::dist(game::coords(game::me()), game::coords(g_fare))));
        else if (g_stage == Stage::Boarding) line = ru("AMBULANCE: the patient is getting in");
        else if (g_stage == Stage::Riding)
            line = util::fmt(ru("AMBULANCE: %s  |  %.0f m  |  %.0f s left").c_str(), g_destName.c_str(), util::meters10(dist2d(game::coords(game::me()), g_dest)),
                             std::max(0.0, g_par - (now - g_rideStart)));
    } else if (g_stage == Stage::Hailing && !g_fare.valid()) line = ru(game::vehicle().valid() ? "TAXI: looking for a fare..." : "TAXI: get in a vehicle");
    else if (g_stage == Stage::Hailing && g_fare.valid())
        line = util::fmt(ru("TAXI: pick up the fare  |  %.0f m").c_str(), util::meters10(game::dist(game::coords(game::me()), game::coords(g_fare))));
    else if (g_stage == Stage::Boarding) line = ru("TAXI: the fare is getting in");
    else if (g_stage == Stage::Riding)
        line = util::fmt(ru("TAXI: %s  |  %.0f m  |  %.0f s").c_str(), g_destName.c_str(), util::meters10(dist2d(game::coords(game::me()), g_dest)),
                         std::max(0.0, g_par - (now - g_rideStart)));
    if (now < g_lastPayUntil) line = (line.empty() ? "" : line + "  |  ") + g_lastPay;
    if (line.empty()) return;
    const float w = ui::PX(640), h = ui::PY(38), y = 0.075f;
    ui::rect(0.5f - w * 0.5f, y, w, h, 0x0A0713C8);
    ui::rect(0.5f - w * 0.5f, y, w, ui::PY(2), 0xFFC83CFF);
    ui::text(line, 0.5f, y + h * 0.5f, 0.024f, 0xFFD966FF, 1);
}

void reset() {
    if (g_stage != Stage::Off) endRide(nullptr);
    g_on = g_medic = false;
    g_stage = Stage::Off;
}

void rows(int menu) {
    ui::get(menu)
        .toggle("Taxi Job", &g_on, "Work as a cab driver: a fare waits nearby (blip on the map); stop next to them, they get in and "
                "name a place. Drive there and stop: you're paid by distance, with a tip for a quick ride.", [] {
                    if (g_on && g_medic) { g_medic = false; endRide(nullptr); }
                    if (!active()) { endRide(nullptr); g_stage = Stage::Off; }
                })
        .toggle("Paramedic Job", &g_medic, "Answer emergency calls: a patient waits nearby (blip); stop beside them, they get in, "
                "and you race to the nearest hospital against the clock. Paid by distance plus $3 for every second to spare; "
                "too slow and they don't make it.", [] {
                    if (g_medic && g_on) { g_on = false; endRide(nullptr); }
                    if (!active()) { endRide(nullptr); g_stage = Stage::Off; }
                })
        .toggle("Get Paid in Cash", &g_pay, "Fares go into your wallet through the game's own money transaction. Off: only "
                "counted here.")
        .info("Taxi & Paramedic Earnings", "Fares, tips and patients this session.", [] { return util::fmt("$%lld  (%d)", g_earned, g_rides); })
        .action("Skip This Fare", "Lets the current fare or patient go and finds another.", [] { endRide("Fare skipped"); });
}

}  // namespace taxi
