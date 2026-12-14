// Workshop Trainer - Police Job (1.2.0, World > Jobs): dispatch sends you after suspects. Three kinds of call:
//   * a robbery suspect running away on foot;
//   * a stolen vehicle: its driver floors it through the city, and bails out on foot once it's stopped near you;
//   * an armed suspect who fights back (better armed and tougher at higher levels).
// Arrest a suspect alive: get close on foot and aim at them; they put their hands up, keep aiming until they're cuffed.
// An armed one only gives up once hurt. A suspect taken down is paid half. Every three calls closed raises your rank:
// more armed calls and better pay. Pay goes into your wallet through the game's own money transaction (as the taxi
// and bounty rewards), and while you're on duty the police don't come after you (Police Leave You Alone).
// Built on natives the trainer already uses and checked in game: flee, combat, hands up, drive-wander, clear wanted.
#include "kerosene.h"
#include "workshop_achievements.hpp"
#include "workshop_language.hpp"
#include "workshop_money_transaction.hpp"

#include <cmath>
#include <random>

namespace police {
namespace {
namespace pd = engine::ped;

enum class Call { None, Foot, Car, Armed };
enum class Stage { Off, Waiting, Active, Cuffing };

bool g_on = false, g_pay = true, g_calm = true;
Stage g_stage = Stage::Off;
Call g_call = Call::None;
Ped g_suspect{};
Vehicle g_car{};
int g_blip = 0, g_rank = 1, g_streak = 0, g_arrests = 0, g_takedowns = 0, g_escaped = 0;
long long g_earned = 0;
double g_callEnd = 0, g_nextCall = 0, g_aimSince = 0, g_stoppedSince = 0, g_cuffedAt = 0, g_nextCalm = 0;
bool g_handsUp = false;
std::string g_lastPay;
double g_lastPayUntil = 0;
std::mt19937 g_rng{std::random_device{}()};

std::string ru(const char* s) { return workshop::russian(s); }
engine::Handle H(const Entity& e) { return toHandle(e); }
int rnd(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(g_rng); }

bool kept(const Ped& p) {
    return p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p);
}
bool civilian(const Ped& p) {
    const engine::Handle h = H(p);
    return game::exists(p) && !kept(p) && pd::isHuman(h) && !pd::isDown(h);
}

const char* callName(Call c) {
    switch (c) {
    case Call::Foot: return "Robbery suspect on foot";
    case Call::Car: return "Stolen vehicle";
    case Call::Armed: return "Armed suspect";
    default: return "";
    }
}

void dropSuspect(bool remove) {
    if (g_blip) engine::blips::remove(g_blip);
    if (g_suspect.valid() && game::exists(g_suspect)) {
        if (remove) game::deleteEntity(g_suspect);
        else ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_suspect, FALSE, FALSE);
    }
    g_suspect = Ped{};
    g_car = Vehicle{};
    g_call = Call::None;
    g_handsUp = false;
    g_aimSince = g_stoppedSince = 0;
}

void pay(int amount, const std::string& what) {
    g_earned += amount;
    g_lastPay = what;
    g_lastPayUntil = util::now() + 6.0;
    util::notify("%s", what.c_str());
    if (g_pay && moneytx::supported()) {
        const long long a = amount;
        jobs::post("Police pay", [a] {
            moneytx::Receipt r;
            const moneytx::Result res = moneytx::credit(false, a, r);
            util::log("police: pay $%lld: result %d, cash %lld -> %lld", a, int(res), (long long)r.before, (long long)r.after);
        });
    }
}

void closeCall(bool alive) {
    const int base = 250 + 75 * (g_rank - 1) + (g_call == Call::Armed ? 200 : g_call == Call::Car ? 120 : 0);
    const int amount = alive ? base : base / 2;
    if (alive) {
        ++g_arrests;
        achievements::add(workshop::ach::Stat::PoliceArrests);
    } else {
        ++g_takedowns;
    }
    pay(amount, util::fmt(ru(alive ? "Suspect arrested: $%d" : "Suspect taken down: $%d").c_str(), amount));
    if (++g_streak % 3 == 0 && g_rank < 10) {
        ++g_rank;
        util::notify("Promoted: rank %d", g_rank);
    }
    dropSuspect(alive);  // an arrested suspect is taken away
    g_stage = Stage::Waiting;
    g_nextCall = util::now() + 8.0;
}

void failCall(const char* why) {
    ++g_escaped;
    g_streak = 0;
    dropSuspect(false);
    util::notify(why);
    g_stage = Stage::Waiting;
    g_nextCall = util::now() + 8.0;
}

void mark(const Ped& p) {
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    if (engine::blips::available()) {
        g_blip = engine::blips::addAt(toVec3(game::coords(p)), util::joaat("blip_style_objective"));
        if (g_blip) engine::blips::attach(g_blip, H(p));
    }
}

bool dispatchCar() {
    const Vector3 me = game::coords(game::me());
    std::vector<std::pair<Vehicle, Ped>> cands;
    for (const Vehicle& v : game::nearbyVehicles(260.f, 60)) {
        if (!game::exists(v) || v == game::vehicle()) continue;
        const float d = game::dist(game::coords(v), me);
        if (d < 70.f || d > 260.f) continue;
        const engine::Handle drv = engine::vehicle::pedInSeat(H(v), -1);
        if (!drv.valid()) continue;
        const Ped p = toEntity(drv);
        if (civilian(p)) cands.push_back({v, p});
    }
    if (cands.empty()) return false;
    const auto& c = cands[size_t(rnd(0, int(cands.size()) - 1))];
    g_car = c.first;
    g_suspect = c.second;
    mark(g_suspect);
    TASK::TASK_VEHICLE_DRIVE_WANDER(g_suspect, g_car, 32.f, Hash(1074528293), FALSE);  // rushed: through lights
    return true;
}

bool dispatchOnFoot(bool armed) {
    const Vector3 me = game::coords(game::me());
    std::vector<Ped> cands;
    for (const Ped& p : game::nearbyPeds(200.f, 80)) {
        if (!civilian(p) || pd::inAnyVehicle(H(p)) || pd::vehicleUsing(H(p)).valid()) continue;
        const float d = game::dist(game::coords(p), me);
        if (d >= (armed ? 40.f : 60.f) && d <= 200.f) cands.push_back(p);
    }
    if (cands.empty()) return false;
    g_suspect = cands[size_t(rnd(0, int(cands.size()) - 1))];
    mark(g_suspect);
    if (armed) {
        const int hp = 200 + 40 * g_rank;
        ENTITY::SET_ENTITY_MAX_HEALTH(g_suspect, hp);
        ENTITY::SET_ENTITY_HEALTH(g_suspect, hp, Entity{}, FALSE, FALSE);
        game::giveWeaponSet(g_suspect, g_rank >= 4 ? 2 : 1);
        TASK::TASK_COMBAT_PED(g_suspect, game::me(), 0, 0, 0, 0);
    } else {
        TASK::TASK_FLEE_PED(g_suspect, game::me(), 0, 0);
    }
    return true;
}

void dispatch(double now) {
    if (now < g_nextCall) return;
    g_nextCall = now + 5.0;
    // armed calls get likelier with rank: 15% at rank 1, 60% at rank 10
    const int armedPct = 10 + 5 * g_rank;
    const int r = rnd(1, 100);
    Call want = r <= armedPct ? Call::Armed : r <= armedPct + 40 ? Call::Car : Call::Foot;
    bool ok = false;
    if (want == Call::Car) ok = dispatchCar();
    if (!ok && want == Call::Car) want = Call::Foot;
    if (!ok) ok = dispatchOnFoot(want == Call::Armed);
    if (!ok) return;
    g_call = want;
    g_callEnd = now + (want == Call::Car ? 180.0 : 120.0);
    g_stage = Stage::Active;
    util::notify("Dispatch: %s (blip on the map)", ru(callName(want)).c_str());
}

void calmTick(double now) {
    if (!g_calm || now < g_nextCalm) return;
    g_nextCalm = now + 1.0;
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) PLAYER::CLEAR_PLAYER_WANTED_LEVEL(game::me());
}

void activeTick(double now) {
    const Ped me = game::me();
    if (!g_suspect.valid() || !game::exists(g_suspect)) return failCall("The suspect got away");
    const engine::Handle s = H(g_suspect);
    if (pd::isDown(s) || pd::isKilled(s)) return closeCall(false);
    if (now > g_callEnd) return failCall("The suspect got away");
    const float d = game::dist(game::coords(me), game::coords(g_suspect));
    if (d > 600.f) return failCall("You lost the suspect");

    // a stolen car stopped near you: the driver bails out and runs
    if (g_call == Call::Car && pd::inAnyVehicle(s)) {
        const Vehicle v = toEntity(pd::vehicleUsing(s));
        const bool stopped = v.valid() && ENTITY::GET_ENTITY_SPEED(v) < 1.5f;
        if (stopped && d < 30.f) {
            if (g_stoppedSince == 0) g_stoppedSince = now;
            else if (now - g_stoppedSince > 2.5) {
                pd::leaveVehicle(s);
                g_call = Call::Foot;
                g_stoppedSince = 0;
                util::notify("The driver is running: chase them on foot");
            }
        } else {
            g_stoppedSince = 0;
        }
        return;
    }
    if (g_call == Call::Foot && !pd::inAnyVehicle(s) && !g_handsUp && rnd(0, 200) == 0) TASK::TASK_FLEE_PED(g_suspect, me, 0, 0);

    // arrest: on foot, close, aimed at (an armed one only once hurt)
    const bool onFoot = !pd::inAnyVehicle(H(me)) && !pd::inAnyVehicle(s);
    const bool aimed = game::recentAimedPed(0.4) == g_suspect;
    const bool willYield = g_call != Call::Armed || ENTITY::GET_ENTITY_HEALTH(g_suspect) < ENTITY::GET_ENTITY_MAX_HEALTH(g_suspect, FALSE) * 6 / 10;
    if (onFoot && aimed && d < 8.f && willYield) {
        if (!g_handsUp) {
            PED::SET_PED_KEEP_TASK(g_suspect, FALSE);
            TASK::TASK_HANDS_UP(g_suspect, 6000, me, -1, 0);
            g_handsUp = true;
            g_aimSince = now;
            g_stage = Stage::Cuffing;
        }
    }
}

void cuffTick(double now) {
    const Ped me = game::me();
    if (!g_suspect.valid() || !game::exists(g_suspect)) return failCall("The suspect got away");
    if (pd::isDown(H(g_suspect))) return closeCall(false);
    const float d = game::dist(game::coords(me), game::coords(g_suspect));
    const bool aimed = game::recentAimedPed(0.6) == g_suspect;
    if (!aimed || d > 10.f) {
        // you looked away: they run (or fight) again
        g_handsUp = false;
        g_stage = Stage::Active;
        if (g_call == Call::Armed) TASK::TASK_COMBAT_PED(g_suspect, me, 0, 0, 0, 0);
        else TASK::TASK_FLEE_PED(g_suspect, me, 0, 0);
        PED::SET_PED_KEEP_TASK(g_suspect, TRUE);
        return;
    }
    if (now - g_aimSince >= 2.5) closeCall(true);
}
}  // namespace

void tick(double now) {
    if (!g_on) {
        if (g_stage != Stage::Off) { dropSuspect(false); g_stage = Stage::Off; }
        return;
    }
    if (!game::exists(game::me())) return;
    if (pd::isDown(H(game::me()))) {
        if (g_suspect.valid()) failCall("You're down: the suspect got away");
        return;
    }
    calmTick(now);
    switch (g_stage) {
    case Stage::Off: g_stage = Stage::Waiting; g_nextCall = now + 3.0; break;
    case Stage::Waiting: dispatch(now); break;
    case Stage::Active: activeTick(now); break;
    case Stage::Cuffing: cuffTick(now); break;
    }
}

void draw() {
    if (ui::hidden() || !g_on) return;
    const double now = util::now();
    std::string line;
    if (g_stage == Stage::Waiting) line = util::fmt(ru("POLICE rank %d: waiting for a call...").c_str(), g_rank);
    else if (g_stage == Stage::Active && g_suspect.valid() && game::exists(g_suspect))
        line = util::fmt(ru("POLICE rank %d: %s  |  %.0f m  |  %.0f s").c_str(), g_rank, ru(callName(g_call)).c_str(),
                         util::meters10(game::dist(game::coords(game::me()), game::coords(g_suspect))), std::max(0.0, g_callEnd - now));
    else if (g_stage == Stage::Cuffing)
        line = util::fmt(ru("POLICE: keep aiming, cuffing...  %d%%").c_str(), int(std::min(1.0, (now - g_aimSince) / 2.5) * 100));
    if (now < g_lastPayUntil) line = (line.empty() ? "" : line + "  |  ") + g_lastPay;
    if (line.empty()) return;
    const float w = ui::PX(660), h = ui::PY(38), y = 0.075f;
    ui::rect(0.5f - w * 0.5f, y, w, h, 0x0A0713C8);
    ui::rect(0.5f - w * 0.5f, y, w, ui::PY(2), 0x3B82FFFF);
    ui::text(line, 0.5f, y + h * 0.5f, 0.024f, 0x8FB8FFFF, 1);
}

void reset() {
    dropSuspect(false);
    g_on = false;
    g_stage = Stage::Off;
}

bool onDuty() { return g_on; }

void rows(int menu) {
    ui::get(menu)
        .toggle("Police Job", &g_on, "Go on duty: dispatch sends you after suspects (blip on the map): robbers running on foot, "
                "stolen cars and armed suspects. Arrest them alive (get close on foot and keep aiming: hands up, then cuffed) "
                "for full pay, or take them down for half. Three closed calls raise your rank: harder calls, better pay.", [] {
                    if (g_on) util::notify("On duty: wait for a call");
                    else { dropSuspect(false); g_stage = Stage::Off; }
                })
        .toggle("Police Leave You Alone", &g_calm, "While you're on duty your wanted level is cleared, so the chase stays "
                "between you and the suspect.")
        .toggle("Police Pay in Cash", &g_pay, "Pay goes into your wallet through the game's own money transaction. Off: only "
                "counted here.")
        .info("Police Record", "Rank, arrests, take-downs, suspects who got away and pay this session.", [] {
            return util::fmt("%s %d  |  %d / %d / %d  |  $%lld", ru("rank").c_str(), g_rank, g_arrests, g_takedowns, g_escaped, g_earned);
        })
        .action("Skip This Call", "Lets the current suspect go (no pay) and waits for the next call.", [] {
            if (g_suspect.valid()) { dropSuspect(false); g_stage = Stage::Waiting; g_nextCall = util::now() + 3.0; util::notify("Call skipped"); }
        });
}

}  // namespace police
