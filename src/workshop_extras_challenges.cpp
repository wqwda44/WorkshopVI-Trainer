// Workshop Trainer - extras for challenges: Speed Bomb and bounty contracts, with their banners at the top of the screen.
#include "workshop_extras_internal.hpp"
#include "workshop_money_transaction.hpp"

#include <algorithm>

namespace extras {
namespace {
using namespace detail;

// ---- Speed Bomb: reach the arming speed and the bomb is live; drop below the minimum for a second and it goes off ----
bool g_bomb = false;
int g_bombState = 0;  // 0 waiting to arm, 1 armed
float g_bombArmKmh = 80.f, g_bombMinKmh = 60.f;
double g_bombSince = 0, g_bombLow = 0, g_bombBest = 0;
float g_bombSpeed = 0;
Vehicle g_bombCar{};

// The speed that arms the bomb. Always at least 10 km/h over the minimum: with Arming Speed at or below Minimum
// Speed the bomb went off a second after it armed.
float armKmh() { return std::max(g_bombArmKmh, g_bombMinKmh + 10.f); }

void bombTick(double now) {
    const Vehicle v = game::vehicle();
    if (g_bombState == 0) {
        if (!v.valid()) return;
        g_bombSpeed = ENTITY::GET_ENTITY_SPEED(v) * 3.6f;
        if (g_bombSpeed >= armKmh()) {
            g_bombState = 1;
            g_bombSince = now;
            g_bombLow = 0;
            g_bombCar = v;
            util::notify("The bomb is armed. Don't slow down");
        }
        return;
    }
    if (v.valid()) g_bombCar = v;
    g_bombSpeed = (v.valid() ? ENTITY::GET_ENTITY_SPEED(v) : 0.f) * 3.6f;
    if (g_bombSpeed >= g_bombMinKmh) { g_bombLow = 0; return; }
    if (g_bombLow == 0) g_bombLow = now;
    if (now - g_bombLow <= 1.0) return;
    const double survived = now - g_bombSince;
    g_bombBest = std::max(g_bombBest, survived);
    if (g_bombCar.valid() && game::exists(g_bombCar)) VEHICLE::EXPLODE_VEHICLE(g_bombCar, TRUE, FALSE, Entity{});
    util::notify("BOOM. You lasted %.0f s (best %.0f s)", survived, g_bombBest);
    g_bomb = false;
    g_bombState = 0;
    g_bombCar = Vehicle{};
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
    g_reward = 500 + 50 * std::uniform_int_distribution<int>(0, 40)(rng());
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
}  // namespace

namespace detail::chal {
void tick(double now) {
    if (g_bomb) bombTick(now);
    contractTick(now);
}

void reset() {
    g_bomb = false;
    g_bombState = 0;
    g_bombCar = Vehicle{};
    g_target = Ped{};
}

void draw() {
    const double now = util::now();
    if (g_bomb) {
        if (g_bombState == 0)
            drawBanner(util::fmt(ru("SPEED BOMB: reach %.0f km/h to arm it").c_str(), armKmh()), ui::accent());
        else {
            const bool low = g_bombLow > 0;
            drawBanner(util::fmt(ru("BOMB ARMED: stay above %.0f km/h  |  %.0f km/h  |  %.0f s").c_str(), g_bombMinKmh, g_bombSpeed,
                                 now - g_bombSince), low ? 0xFF3B3BFF : 0xFFB547FF);
        }
    } else if (g_target.valid() && game::exists(g_target)) {
        const float d = game::dist(game::coords(g_target), game::coords(game::me()));
        drawBanner(util::fmt(ru("CONTRACT: $%d  |  %.0f m  |  %.0f s left").c_str(), g_reward, util::meters10(d), std::max(0.0, g_contractEnd - now)), 0xFFD36BFF);
        Vector3 at = game::coords(g_target);
        at.z += 1.2f;
        float sx = 0, sy = 0;
        if (game::worldToScreen(at, &sx, &sy)) {
            ui::rect(sx - ui::PX(7), sy - ui::PY(7), ui::PX(14), ui::PY(14), 0xFF3B3BE0);
            ui::text(ru("TARGET"), sx, sy - ui::PY(18), 0.022f, 0xFF3B3BFF, 1);
        }
    }
}
}  // namespace detail::chal

int buildChallenges() {
    settingsm::keepFloat("x_bomb_arm_kmh", &g_bombArmKmh, 40.f, 200.f);
    settingsm::keepFloat("x_bomb_min_kmh", &g_bombMinKmh, 20.f, 180.f);
    int id = ui::create("Challenges");
    ui::Menu& m = ui::get(id);
    m.toggle("Speed Bomb", &g_bomb, "Like the film: get in a vehicle and reach the arming speed, and the bomb is live. Drop below "
             "the minimum speed for a second and the vehicle explodes. Your time is shown at the top of the screen.", [] {
        g_bombState = 0; g_bombLow = 0; g_bombCar = Vehicle{};
    });
    needs(m, {kExplodeVeh});
    m.real("Arming Speed", &g_bombArmKmh, 40.f, 200.f, 10.f, "%.0f km/h", "Speed that arms the bomb. Always at least 10 km/h over "
           "the minimum speed.");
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

}  // namespace extras
