// Workshop Trainer - the rest of worldsmith by worldsmithh's toggles (GPL-3.0-or-later).
//
// Source: https://github.com/worldsmithh/WorldSmithTrainerVI, commit 71842047586d8cefcdbc9472be070a5c6d844227
// (core/src/toggles.rs strength / jetpack / ARMED / SEE_THROUGH, world.rs chaos_tick / traffic_tick, wallet.rs).
// Native ids, cells and the wallet-cap entry layout are worldsmith's. Credit: "worldsmith by worldsmithh".
#include "kerosene.h"
#include "workshop_cheats.hpp"

#include <cstring>

namespace wsport3 {
namespace {

uint64_t fbits(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
const uint64_t* raw(uint64_t id, std::initializer_list<uint64_t> cells) {
    if (!game::nativeOk(id)) return nullptr;
    nativeInit(id);
    for (uint64_t c : cells) nativePush64(c);
    return nativeCall();
}
bool yes(const uint64_t* r) { return r && (r[0] & 0xFF) != 0; }
uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

constexpr uint64_t kMeleeTarget = 0xED6802C6E75C1611ull, kDamagedBy = 0xEEBC537984918413ull, kHealth = 0x158C3F087DC97878ull,
                   kVelocity = 0x91692E90E3664484ull, kForceCom = 0xACCB24C8CE258313ull, kPedGravity = 0x495269F5600BB849ull,
                   kCanRagdoll = 0xA95AB1D54ED7C88Full, kHeading = 0xBA3B9AE430D463F9ull, kSelDisabled = 0x1DCC2C16FEAFF6BFull,
                   kEnableSel = 0xF3EC1BE581569450ull, kDisableFiring = 0x2A060376D68F6D60ull, kAlpha = 0xE2618458F20896D4ull,
                   kResetAlpha = 0xB88626548BB4610Bull, kPerscharIndex = 0xC2AFEF69CD5E1C47ull, kPerscharHash = 0xE14D40F7F7B2B95Dull,
                   kPerscharKillable = 0x74F8B4CEE63F4C87ull, kDriverOf = 0x9C8175D8D69C4A3Eull, kAggressive = 0x35EFB1C358CE09F7ull,
                   kAbility = 0xFBD03A3C4E6A0057ull, kCruise = 0x82CE26F7A3647B42ull, kIsHuman = 0x566D8862467FF9E2ull;

// ---- state ----
bool g_strength = false, g_jetpack = false, g_jetOn = false, g_armed = false, g_seeThrough = false, g_seeApplied = false,
     g_anyoneDies = false, g_aggro = false, g_wallet = false;
int g_jetSpeed = 1;
const float kJetSpeeds[4] = {4.f, 12.f, 35.f, 90.f};
Ped g_struck{};
int g_struckHp = 0;
std::vector<uint64_t> g_killable;
std::vector<Ped> g_touched;
double g_nextSlow = 0, g_nextChaos = 0;

void strengthTick(const Ped& me) {
    const uint64_t* r = raw(kMeleeTarget, {me.a, me.b});
    if (!r || !r[0]) return;
    const Ped t{r[0], r[1]};
    const uint64_t* hr = raw(kHealth, {t.a, t.b});
    const int hp = hr ? int(uint32_t(hr[0])) : 0;
    const bool hit = g_struck == t && hp < g_struckHp;
    g_struck = t;
    g_struckHp = hp;
    if (!hit || !yes(raw(kDamagedBy, {t.a, t.b, me.a, me.b, 1, 1}))) return;
    const Vector3 a = game::coords(me), b = game::coords(t);
    const float dx = b.x - a.x, dy = b.y - a.y, n = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
    const Vector3 v = game::vec(dx / n * 18.f, dy / n * 18.f, 7.f);
    raw(kCanRagdoll, {t.a, t.b, 1});
    ENTITY::SET_ENTITY_VELOCITY(t, v);
    uint64_t c[2] = {};
    memcpy(c, &v, 16);
    raw(kForceCom, {t.a, t.b, 1, c[0], c[1], 0, 0, 1, 0});
}

void jetOff(const Ped& p) {
    raw(kPedGravity, {p.a, p.b, 1});
    raw(kCanRagdoll, {p.a, p.b, player::state().noRagdoll ? 0ull : 1ull});
    g_jetOn = false;
}

void jetpackTick(const Ped& me, bool sticky) {
    if (game::vehicle().valid() || noclip::active()) { if (g_jetOn) jetOff(me); return; }
    if (sticky || !g_jetOn) {
        raw(kPedGravity, {me.a, me.b, 0});
        raw(kCanRagdoll, {me.a, me.b, 0});
        g_jetOn = true;
    }
    // worldsmith's camera read (GET_GAMEPLAY_CAM_ROT 0xA7D6A859FDAD2D4A, degrees) and its axes, unchanged.
    const uint64_t* r = raw(0xA7D6A859FDAD2D4Aull, {2});
    if (!r) return;
    float rot[4];
    memcpy(rot, r, 16);
    const float pitch = rot[0] * 0.0174533f, yaw = rot[2] * 0.0174533f;
    auto key = [](int vk) { return ui::keyDown(vk) && !ui::isOpen() && !ui::textInputActive() ? 1.f : 0.f; };
    const float fwd = key('W') - key('S'), right = key('D') - key('A'), up = key(VK_SPACE) - key(VK_CONTROL);
    const float speed = kJetSpeeds[g_jetSpeed] * (ui::keyDown(VK_SHIFT) ? 3.f : 1.f);
    const float f3[3] = {std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)};
    const float r3[3] = {std::cos(yaw), -std::sin(yaw), 0.f};
    const Vector3 v = game::vec(speed * (f3[0] * fwd + r3[0] * right), speed * (f3[1] * fwd + r3[1] * right), speed * (f3[2] * fwd + up));
    if (fwd != 0.f) raw(kHeading, {me.a, me.b, fbits(rot[2])});
    ENTITY::SET_ENTITY_VELOCITY(me, v);
}

void anyoneDiesTick(const Ped& me) {
    for (const Ped& p : game::nearbyPeds(60.f, 64)) {
        if (!game::exists(p) || p == me || PED::IS_PED_A_PLAYER(p)) continue;
        const uint64_t* i = raw(kPerscharIndex, {p.a, p.b});
        if (!i || !i[0]) continue;
        const uint64_t i0 = i[0], i1 = i[1];
        const uint64_t* h = raw(kPerscharHash, {i0, i1});
        const uint64_t story = h ? (h[0] & 0xFFFFFFFF) : 0;
        if (!story || std::find(g_killable.begin(), g_killable.end(), story) != g_killable.end()) continue;
        raw(kPerscharKillable, {story, 1});
        g_killable.push_back(story);
    }
}
void protectAgain() {
    for (uint64_t s : g_killable) raw(kPerscharKillable, {s, 0});
    g_killable.clear();
}

void aggroTick(const Ped& me) {
    for (const Vehicle& v : game::nearbyVehicles(150.f, 64)) {
        const uint64_t* r = raw(kDriverOf, {v.a, v.b});
        if (!r || !r[0]) continue;
        const Ped d{r[0], r[1]};
        if (d == me || bodyguards::isBodyguard(d)) continue;
        raw(kAggressive, {d.a, d.b, fbits(1.f)});
        raw(kAbility, {d.a, d.b, fbits(1.f)});
        raw(kCruise, {d.a, d.b, fbits(40.f)});
        if (std::find(g_touched.begin(), g_touched.end(), d) == g_touched.end()) g_touched.push_back(d);
    }
    if (g_touched.size() > 300) g_touched.erase(g_touched.begin(), g_touched.begin() + (g_touched.size() - 300));
}
void calmTraffic() {
    for (const Ped& d : g_touched) {
        if (!game::exists(d)) continue;
        raw(kAggressive, {d.a, d.b, fbits(0.f)});
        raw(kAbility, {d.a, d.b, fbits(0.5f)});
        raw(kCruise, {d.a, d.b, fbits(20.f)});
    }
    g_touched.clear();
}

// ---- No Wallet Limit (wallet.rs): the cash item's per-slot cap, 20,000 in the game's item definition ----
constexpr uint64_t kItemDb = 0x0ABB75A0, kItemDef = 0x00B1ED80;
const uint8_t kItemDefSig[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xD6, 0x48, 0x89, 0xCF, 0xE8};
constexpr uint32_t kCash = 0x7C407083, kCashSlot = 0xF8248DC6;
constexpr int64_t kStock = 20000, kRaised = 0x7FFFFFFF;
uint64_t g_raisedAt = 0;

uint64_t capEntry() {
    const uint64_t b = reinterpret_cast<uint64_t>(getGameBase());
    __try {
        if (memcmp(reinterpret_cast<const void*>(b + kItemDef), kItemDefSig, sizeof kItemDefSig)) return 0;
        const uint64_t db = *reinterpret_cast<const uint64_t*>(b + kItemDb);
        if (db < 0x10000) return 0;
        const uint64_t def = reinterpret_cast<uint64_t (*)(uint64_t, uint32_t)>(b + kItemDef)(db, kCash);
        if (def < 0x10000) return 0;
        const uint64_t table = *reinterpret_cast<const uint64_t*>(def + 0x40);
        const uint16_t n = *reinterpret_cast<const uint16_t*>(def + 0x48);
        if (table < 0x10000 || n > 256) return 0;
        for (uint16_t i = 0; i < n; ++i)
            if (*reinterpret_cast<const uint32_t*>(table + i * 16ull + 8) == kCashSlot) return table + i * 16ull;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}
bool putCap(uint64_t at, int64_t to) {
    __try {
        int64_t* v = reinterpret_cast<int64_t*>(at);
        if ((*v != kStock && *v != kRaised) || *reinterpret_cast<const uint32_t*>(at + 8) != kCashSlot) return false;
        *v = to;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void walletTick() {
    if (!g_wallet) {
        if (g_raisedAt) { putCap(g_raisedAt, kStock); util::log("wsport3: wallet cap restored"); g_raisedAt = 0; }
        return;
    }
    const uint64_t at = capEntry();
    if (!at) {
        if (!g_raisedAt) { util::log("wsport3: wallet cap entry not found, left alone"); g_wallet = false; util::notify("Wallet limit can't be lifted on this build"); }
        return;
    }
    if (putCap(at, kRaised) && at != g_raisedAt) util::log("wsport3: wallet cap lifted at %llx", (unsigned long long)at);
    g_raisedAt = at;
}

void needs(ui::Menu& m, uint64_t id) { if (!game::nativeOk(id)) m.na(); }
}  // namespace

void moveRows(int menu) {
    settingsm::keepInt("x_jetpack_speed", &g_jetSpeed, 0, 3);
    ui::Menu& m = ui::get(menu);
    m.toggle("Super Strength", &g_strength, "Your punches and kicks throw people across the street. (worldsmith by worldsmithh)");
    needs(m, kMeleeTarget);
    m.toggle("Jetpack", &g_jetpack, "Fly on foot: W / S forward and back along the camera, A / D sideways, Space up, Ctrl down, "
             "Shift faster. (worldsmith by worldsmithh)", [] { if (!g_jetpack && game::exists(game::me())) jetOff(game::me()); });
    needs(m, kPedGravity);
    m.list("Jetpack Speed", &g_jetSpeed, {"Slow", "Normal", "Fast", "Very Fast"}, "How fast the jetpack flies.");
    m.toggle("See-Through Me", &g_seeThrough, "Your character is see-through (handy for filming past yourself). (worldsmith by worldsmithh)", [] {
        if (!g_seeThrough && game::exists(game::me())) { raw(kResetAlpha, {game::me().a, game::me().b}); g_seeApplied = false; }
    });
    needs(m, kAlpha);
}

void weaponRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.toggle("Weapons Anywhere", &g_armed, "Lets you draw and fire weapons where the game normally won't (interiors, safe places). "
             "(worldsmith by worldsmithh)");
    needs(m, kEnableSel);
}

void chaosRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.toggle("Anyone Can Die", &g_anyoneDies, "Story characters near you lose their protection and can be killed. Switching it off "
             "protects them again. (worldsmith by worldsmithh)", [] { if (!g_anyoneDies) protectAgain(); });
    needs(m, kPerscharKillable);
    m.toggle("Aggressive Traffic", &g_aggro, "Drivers within 150 m drive fast and reckless. (worldsmith by worldsmithh)", [] {
        if (!g_aggro) calmTraffic();
    });
    needs(m, kAggressive);
}

void moneyRows(int menu) {
    ui::get(menu).toggle("No Wallet Limit", &g_wallet, "Lifts the game's $20,000 cap on cash in your wallet while it's on; "
                         "switching it off puts the cap back. (worldsmith by worldsmithh)");
}

void captureCheats(workshop::CheatProfile& p) {
    p.set(workshop::WeaponsAnywhere, g_armed);
    p.set(workshop::SuperStrength, g_strength);
}
void applyCheats(const workshop::CheatProfile& p) {
    g_armed = p.has(workshop::WeaponsAnywhere);
    g_strength = p.has(workshop::SuperStrength);
}

void tick(double now) {
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const bool slow = now >= g_nextSlow;
    if (slow) g_nextSlow = now + 0.5;
    if (g_strength) strengthTick(me);
    if (g_jetpack) jetpackTick(me, slow);
    if (g_armed) {
        if (yes(raw(kSelDisabled, {me.a, me.b, 0}))) raw(kEnableSel, {me.a, me.b, 0});
        raw(kDisableFiring, {uint64_t(uint32_t(game::player())), 0});
    }
    if (g_seeThrough && (slow || !g_seeApplied)) { raw(kAlpha, {me.a, me.b, 110, 0}); g_seeApplied = true; }
    if (now >= g_nextChaos) {
        g_nextChaos = now + 2.0;
        if (g_anyoneDies) anyoneDiesTick(me);
        if (g_aggro) aggroTick(me);
    }
    if (slow && (g_wallet || g_raisedAt)) walletTick();
}

void reset() {
    const Ped me = game::me();
    if (game::exists(me)) {
        if (g_jetOn) jetOff(me);
        if (g_seeThrough) raw(kResetAlpha, {me.a, me.b});
    }
    if (g_anyoneDies) protectAgain();
    if (g_aggro) calmTraffic();
    g_strength = g_jetpack = g_armed = g_seeThrough = g_anyoneDies = g_aggro = false;
    g_seeApplied = false;
    g_wallet = false;
    walletTick();
}

}  // namespace wsport3
