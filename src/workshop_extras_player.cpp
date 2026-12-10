// Workshop Trainer - extras for the player: Super Jump, Health Boost, Auto Heal, Seatbelt, Clean Up / Always Clean,
// Put Out Fire, Time Rewind, and the teleport rows (forward 10 m, nearest vehicle).
#include "workshop_extras_internal.hpp"
#include "workshop_cheats.hpp"

#include <deque>

namespace extras {
namespace {
using namespace detail;

bool g_superJump = false, g_autoHeal = false, g_alwaysClean = false, g_seatbelt = false;
float g_jumpHeight = 8.0f;  // metres
int g_healthBoost = 0;      // index into kHealthMult
const float kHealthMult[] = {1.f, 2.f, 5.f, 10.f};
int g_baseMaxHealth = 0;
Ped g_boostedPed{};
double g_nextSlow = 0;

bool g_jumpArmed = true, g_jumpInvuln = false;
double g_jumpUntil = 0, g_jumpSafeUntil = 0, g_groundSince = 0;
float g_jumpStartZ = 0, g_jumpPeakZ = 0;
int g_jumpMethod = 0;  // 1 velocity held, 2 force fallback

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
}  // namespace

namespace detail::pl {
void tick(double now, const Ped& me) {
    if (g_superJump) superJumpTick(now, me);
    else if (g_jumpSafeUntil > 0) endJumpProtection(me);
    if (g_rewindOn || g_rewinding) rewindTick(now);
    if (now < g_nextSlow) return;
    g_nextSlow = now + 1.0;
    if (g_autoHeal && !PED::IS_PED_DEAD_OR_DYING(me, TRUE)) {
        const int hp = ENTITY::GET_ENTITY_HEALTH(me), mx = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
        if (hp > 0 && hp < mx) ENTITY::SET_ENTITY_HEALTH(me, std::min(mx, hp + std::max(1, mx / 20)), Entity{}, FALSE, FALSE);
    }
    if (g_healthBoost) applyHealthBoost();
    if (g_alwaysClean) cleanUp(me);
    if (g_seatbelt && game::nativeOk(kKnockOff)) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(me, 1);
}

void draw() {
    if (g_rewinding) drawBanner(ru("<<  REWINDING  <<"), 0x6FD3FFFF);
}

void reset() {
    const Ped me = game::me();
    // A super jump in progress: give back damage and ragdoll the way its landing would.
    if (g_jumpSafeUntil > 0 && game::exists(me)) endJumpProtection(me);
    g_jumpInvuln = false;
    g_jumpSafeUntil = 0;
    g_superJump = g_autoHeal = g_alwaysClean = false;
    if (g_seatbelt && game::exists(me) && game::nativeOk(kKnockOff)) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(me, 0);
    g_seatbelt = false;
    g_healthBoost = 0;
    restoreHealth();
    g_rewindOn = g_rewinding = false;
    g_hist.clear();
}
}  // namespace detail::pl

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

// Rows for Player > Health & Protection / Movement & Abilities (added at the end of the Player menu, then sorted).
void playerRows(int menu) {
    settingsm::keepFloat("x_jump_height", &g_jumpHeight, 2.f, 40.f);
    ui::Menu& m = ui::get(menu);
    m.toggle("Super Jump", &g_superJump, "Jump several metres high. You can't be hurt or knocked over until you land.");
    m.real("Jump Height", &g_jumpHeight, 2.f, 40.f, 1.f, "%.0f m", "How high Super Jump takes you.");
    m.toggle("Auto Heal", &g_autoHeal, "Slowly restores your health whenever you're hurt (5% a second).");
    m.list("Health Boost", &g_healthBoost, {"Normal", "x2", "x5", "x10"},
           "Raises your maximum health and fills it. Normal puts the model's own maximum back.", [] { applyHealthBoost(); });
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
    m.action("Put Out Fire", "Puts out flames on your character.", [] { FIRE::STOP_ENTITY_FIRE(game::me(), FALSE, FALSE); });
    needs(m, {kStopFire});
}

void rewindRows(int menu) {
    settingsm::keepInt("x_rewind_key", &g_rewindKey, 0, 8);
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

}  // namespace extras
