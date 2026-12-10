// Workshop Trainer - more features ported from worldsmith by worldsmithh (GPL-3.0-or-later).
//
// Source: https://github.com/worldsmithh/WorldSmithTrainerVI, commit 71842047586d8cefcdbc9472be070a5c6d844227
// (core/src/wanted.rs, character.rs, people.rs, mission.rs, toggles.rs). Native ids and argument cells are worldsmith's,
// re-implemented here in C++. Credit: "worldsmith by worldsmithh" (NOTICE.md, licenses\WorldSmith-NOTICE.md).
#include "kerosene.h"
#include "workshop_language.hpp"

#include <cstring>

#include <random>

namespace wsport2 {
namespace {

std::mt19937 g_rng{std::random_device{}()};

uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}
uint64_t fbits(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
float tof(uint64_t c) { float f; uint32_t u = uint32_t(c); memcpy(&f, &u, 4); return f; }

// A raw native call with worldsmith's cells. Returns the result cells, or nullptr when the build lacks the native.
const uint64_t* raw(uint64_t id, std::initializer_list<uint64_t> cells) {
    if (!game::nativeOk(id)) return nullptr;
    nativeInit(id);
    for (uint64_t c : cells) nativePush64(c);
    return nativeCall();
}
bool yes(const uint64_t* r) { return r && (r[0] & 0xFF) != 0; }

// ================= wanted and heat (wanted.rs) =================
constexpr uint64_t kLaw = 0x11CA4541;
constexpr uint64_t kSetWantedForPed = 0x88C97E5E37D82C5Full, kGetWantedLevel = 0xF6740262543ACD06ull;
constexpr uint64_t kStanding = 0x1DF6322485C715F2ull, kSetStanding = 0xBB220F6518A9D70Eull, kClearStanding = 0xD2E370F78B14A944ull;
const uint32_t kCrimeTiers[7] = {0, 0xDCE6E966, 0xB846A9F9, 0x79899614, 0x622EEB4E, 0x5D81EFFB, 0x9326A70C};
constexpr uint64_t kMaxLevelGlobal = 0x0A0206CC;

int g_crimeTier = 0;
bool g_crimeLock = false;

int crimeTier(const Ped& p) {
    const uint64_t* r = raw(kStanding, {p.a, p.b, kLaw, p.a, p.b, 1});
    const uint32_t h = r ? uint32_t(r[0]) : 0;
    for (int i = 0; i < 7; ++i) if (kCrimeTiers[i] == h) return i;
    return 0;
}
void setCrimeTier(const Ped& p, int n) {
    raw(kClearStanding, {p.a, p.b, kLaw, 0, 0});
    if (n > 0) raw(kSetStanding, {p.a, p.b, kLaw, p.a, p.b, uint64_t(kCrimeTiers[n % 7]), 1, 1, fbits(-1.0f), 0});
}

int maxWanted() {
    int m = 6;
    __try {
        const int v = *reinterpret_cast<const int*>(reinterpret_cast<uint64_t>(getGameBase()) + kMaxLevelGlobal);
        if (v >= 1 && v <= 6) m = v;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return m;
}

void clearAllHeat() {
    const Ped p = game::me();
    if (!game::exists(p)) return;
    if (const uint64_t* r = raw(0xC6083B9EAAA46238ull, {p.a, p.b, 0, 0})) {
        const int id = int(r[0]);
        if (id != -1 && yes(raw(0x2BEDDB95C60D4E45ull, {uint64_t(uint32_t(id)), 0}))) raw(0x9551F511A302F0F2ull, {uint64_t(uint32_t(id))});
    }
    raw(0x6D738559B1B46693ull, {p.a, p.b});
    raw(0xA69A47FF7FACE4E7ull, {p.a, p.b, kLaw, 0, 1});
    raw(0x26C0FED09E467C98ull, {p.a, p.b});
    raw(kClearStanding, {p.a, p.b, kLaw, 0, 0});
    if (const uint64_t* r = raw(0x9AB9EA8A6F0865ECull, {0, 0})) {
        const uint64_t f = r[0] & 0xFFFFFFFF;
        if (f && f != kLaw) raw(kClearStanding, {p.a, p.b, f, 0, 0});
    }
    const Vehicle v = game::vehicle();
    for (int c = 0; c < 5; ++c) {
        raw(0x86C2F731EA528E4Dull, {p.a, p.b, uint64_t(c), 0, 0});
        if (v.valid()) raw(0x86C2F731EA528E4Dull, {v.a, v.b, uint64_t(c), 0, 0});
    }
    if (v.valid()) raw(kClearStanding, {v.a, v.b, kLaw, 0, 0});
    raw(0xDE5E897C76041647ull, {p.a, p.b, 1});
    raw(0xDE5E897C76041647ull, {p.a, p.b, 0});
    raw(0x0E31A388B1913533ull, {p.a, p.b, kLaw});
    raw(0x765EEACC6CBCDD50ull, {p.a, p.b, kLaw, p.a, p.b});
    raw(0x18C604751D80CE34ull, {p.a, p.b, 0, 0});
    raw(0x7174F351F9D2EB0Eull, {p.a, p.b});
    raw(0xF5035A70634ED585ull, {});
    raw(0x898F4E904B06F050ull, {});
    g_crimeTier = 0;
    g_crimeLock = false;
    util::notify("Wanted level and heat cleared");
}

// ================= Jason & Lucia (character.rs) =================
constexpr uint64_t kRelValue = 0x90E741FD01D39097ull, kRelState = 0x079CC8ACD422F8FDull, kClearUpper = 0x1801667A89FC9FD1ull,
                   kClearLower = 0x415CCE4D7FD22084ull, kSetUpper = 0xB73A05ABFF4ED420ull, kSetLower = 0x2A5FB5EBF1CD7145ull,
                   kRelLevel = 0xE511D254B392363Dull, kSetRelState = 0x3F29BC097139E9E0ull, kRelStat = 0x3BD829C2732F126Aull,
                   kBreakdown = 0xD91F18C8268DCF73ull, kFlowFlag = 0xD0D3FDB70A5FEE95ull;
const uint32_t kStateKeys[4] = {0x2948DE57, 0x8D39A637, 0x7B63028A, 0xF1ACEF1C};
const char* const kStates[4] = {"Running on Empty", "Not So Hot", "Crazy in Love", "Hot Together"};
int g_bond = 0, g_bondApplied = 0;
bool g_haveOrig = false;
float g_bondOrig = 0;

uint64_t relStat(uint32_t key) { const uint64_t* r = raw(kRelStat, {key}); return r ? (r[0] & 0xFFFFFFFF) : 0; }
bool flowFlag(uint32_t name) { return yes(raw(kFlowFlag, {name})); }
int bondState() { const uint64_t* r = raw(kRelState, {}); return r ? int(uint32_t(r[0]) % 4) : 0; }
std::string bondLabel() {
    if (!game::nativeOk(kRelState)) return "n/a";
    if (yes(raw(kBreakdown, {}))) return "Breakdown";
    const int s = bondState();
    if (s == 1 && flowFlag(joaat("flowchapter1complete"))) return "Partners in Crime";
    return kStates[s];
}
void forceBond(int s) {
    raw(kClearUpper, {});
    raw(kClearLower, {});
    raw(kRelLevel, {relStat(kStateKeys[s]), 0});
    raw(kSetRelState, {uint64_t(s)});
}
void releaseBond() {
    if (!flowFlag(0xF5E93497) && !flowFlag(0xFE86C6B5)) raw(kSetUpper, {relStat(0x6C5A40F2)});
    if (!flowFlag(joaat("flowchapter2complete"))) raw(kSetLower, {relStat(0x403BB5C0)});
    const uint64_t* r = raw(kRelValue, {});
    const float v = r ? tof(r[0]) : 0.f;
    int s = 0;
    for (int k = 1; k < 4; ++k) if (v >= float(int32_t(uint32_t(relStat(kStateKeys[k]))))) ++s;
    raw(kSetRelState, {uint64_t(s)});
}
void pickBond() {
    if (g_bond != 0 && g_bondApplied == 0) {
        const uint64_t* r = raw(kRelValue, {});
        g_haveOrig = r != nullptr;
        if (r) g_bondOrig = tof(r[0]);
    }
    if (g_bond == 0) {
        if (g_bondApplied != 0) {
            if (g_haveOrig) {
                raw(kClearUpper, {});
                raw(kClearLower, {});
                raw(kRelLevel, {uint64_t(uint32_t(int32_t(std::lround(g_bondOrig)))), 0});
                g_haveOrig = false;
            }
            releaseBond();
        }
    } else {
        forceBond(g_bond - 1);
    }
    g_bondApplied = g_bond;
    util::notify("Relationship: %s", bondLabel().c_str());
}

constexpr uint64_t kTemperValue = 0xDBC5FD94E329B1B7ull, kSetTemperValue = 0x4FA3A918D3A62600ull, kTemperLevel = 0x6FD083FFCF8D1155ull,
                   kTemperCond = 0x8E7E5529D775CC9Full, kSetTemperCond = 0xB99BA0E3611EFFBBull;
const uint32_t kLeads[2] = {0x257E5BAC, 0x2FE5AF54};  // joaat("jason"), joaat("lucia")
const char* const kTempers[4] = {"Psycho", "Violent", "Hardened", "Professional"};
const int kTemperLevels[4] = {2, 4, 5, 7};
float g_temperTarget[4] = {-86.f, -56.f, -26.f, 4.f};
int g_temper[2] = {0, 0}, g_temperApplied[2] = {0, 0};
bool g_temperOrig[2] = {false, false};
float g_temperOrigV[2] = {0, 0};
int g_temperOrigC[2] = {0, 0};

int temperLevel(uint32_t ch) { const uint64_t* r = raw(kTemperLevel, {ch}); return r ? int(uint32_t(r[0])) : 6; }
int temperCond(uint32_t ch) { const uint64_t* r = raw(kTemperCond, {ch}); return r ? int(uint32_t(r[0])) : 0; }
float temperValue(uint32_t ch) { const uint64_t* r = raw(kTemperValue, {ch}); return r ? tof(r[0]) : 0.f; }
std::string temperLabel(int c) {
    if (!game::nativeOk(kTemperLevel)) return "n/a";
    const uint32_t ch = kLeads[c];
    const int cond = temperCond(ch);
    if (cond == 3) return "Irredeemable";
    if (cond == 1 || cond == 2) return "Psycho (cracked)";
    const int lv = temperLevel(ch);
    for (int k = 0; k < 4; ++k) if (kTemperLevels[k] == lv) return kTempers[k];
    return "none";
}
void forceTemper(int c, int k) {
    const uint32_t ch = kLeads[c];
    if (temperCond(ch) != 0) raw(kSetTemperCond, {ch, 0});
    float v = g_temperTarget[k];
    for (int i = 0; i < 60; ++i) {
        raw(kSetTemperValue, {ch, fbits(v)});
        const int lv = temperLevel(ch);
        int r = -1;
        for (int q = 0; q < 4; ++q) if (kTemperLevels[q] == lv) r = q;
        if (r == k) { g_temperTarget[k] = v; break; }
        if (r < 0) break;
        v += r > k ? -10.f : 10.f;
    }
}
void pickTemper(int c) {
    const uint32_t ch = kLeads[c];
    const int k = g_temper[c];
    if (k == 0) {
        if (g_temperOrig[c]) {
            raw(kSetTemperValue, {ch, fbits(g_temperOrigV[c])});
            raw(kSetTemperCond, {ch, uint64_t(g_temperOrigC[c])});
            g_temperOrig[c] = false;
        }
    } else {
        if (!g_temperOrig[c]) { g_temperOrig[c] = true; g_temperOrigV[c] = temperValue(ch); g_temperOrigC[c] = temperCond(ch); }
        forceTemper(c, k - 1);
    }
    g_temperApplied[c] = k;
    util::notify("%s: %s", c ? "Lucia" : "Jason", temperLabel(c).c_str());
}

// ================= armour vest (character.rs) =================
constexpr uint64_t kIsPedMale = 0x8B7745B99260A055ull, kOutfitTask = 0xFB5F29C7C0D2C90Full, kRequestOutfit = 0xAAB1DA038E5C18C0ull,
                   kApplyItem = 0x33E80177B03DA5B6ull, kReleaseOutfit = 0x73D9CF64D8561193ull, kArmourProfile = 0x3A50383585BB93AAull,
                   kZoneMax = 0x9B2B5774602469A3ull, kZoneHealth = 0xC3357AF4A6E5DEC9ull, kTotalArmour = 0x6FC6758E4241EB7Cull;
float zoneMax(const Ped& p, uint64_t z) { const uint64_t* r = raw(kZoneMax, {p.a, p.b, z}); return r ? tof(r[0]) : -1.f; }
void refillArmour(const Ped& p) {
    raw(kArmourProfile, {p.a, p.b, joaat("standard_player_armour")});
    for (uint64_t z : {1, 0, 2, 3, 4, 5}) raw(kZoneHealth, {p.a, p.b, fbits(zoneMax(p, z)), z});
}
void armourJob() {
    const Ped p = game::me();
    if (!game::exists(p)) return;
    if (zoneMax(p, 1) <= 0.f) {
        const uint32_t vest = yes(raw(kIsPedMale, {p.a, p.b})) ? 0x63EEBFA8u : 0xAA9DECEFu;
        Entity o;
        std::string why;
        if (!vspawn::task(kOutfitTask, kRequestOutfit, {p.a, p.b, vest, joaat("base"), 0}, &o, &why)) {
            util::log("wsport2: armour vest: %s", why.c_str());
            return util::notify("Couldn't put the vest on: %s", workshop::russian(why).c_str());
        }
        raw(kApplyItem, {p.a, p.b, o.a, o.b, 1});
        raw(kReleaseOutfit, {o.a, o.b});
        for (int i = 0; i < 20 && zoneMax(p, 1) <= 0.f; ++i) WAIT(250);
    }
    refillArmour(p);
    const uint64_t* r = raw(kTotalArmour, {p.a, p.b});
    const float total = r ? tof(r[0]) : 0.f;
    if (total > 0.f) util::notify("Armour: %.0f", total);
    else util::notify("No armour: the vest did not go on");
}

// ================= people around you and enemies (people.rs) =================
constexpr uint64_t kFreeze = 0x294E68AB82610485ull, kInvincible = 0x3BD903475A3C78C9ull, kClearTasks = 0xE9500D321E10C3EDull,
                   kFlee = 0x9202831602BAE8A5ull, kKeepTask = 0xF043FD1068E2C789ull, kBlockEvents = 0x9268240B607556B2ull,
                   kRelGroup = 0x7D62226D37F58B53ull, kWander = 0xD8B095E444631F88ull, kCombatInfo = 0x65906998C42CE8FFull,
                   kCombat = 0xF8453B7B0E991B7Bull, kIsHuman = 0x566D8862467FF9E2ull, kIsCop = 0xCC532654BF7AE433ull,
                   kMission = 0xF7D1A79123E63D77ull, kRegisterTarget = 0x05CB045DD0DA2651ull;
const char* const kNearActions[6] = {"Freeze", "Invincible", "Flee", "Calm", "Angry", "Release"};
int g_nearAct = 0;
int g_enemyCount = 1;  // index into {1, 10, 20}
const int kEnemyCounts[3] = {1, 10, 20};
std::vector<Ped> g_enemies;

bool kept(const Ped& p) {
    return p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p);
}

void actOnNearby() {
    const Ped me = game::me();
    int n = 0;
    for (const Ped& p : game::nearbyPeds(30.f, 64)) {
        if (!game::exists(p) || kept(p) || PED::IS_PED_DEAD_OR_DYING(p, TRUE)) continue;
        if (game::nativeOk(kIsHuman) && !yes(raw(kIsHuman, {p.a, p.b}))) continue;
        switch (g_nearAct) {
        case 0: raw(kFreeze, {p.a, p.b, 1}); break;
        case 1: raw(kInvincible, {p.a, p.b, 1}); break;
        case 2:
            raw(kClearTasks, {p.a, p.b, 1, 0}); raw(kBlockEvents, {p.a, p.b, 0});
            raw(kFlee, {p.a, p.b, me.a, me.b, 5, 0}); raw(kKeepTask, {p.a, p.b, 1});
            break;
        case 3:
            raw(kRelGroup, {p.a, p.b, joaat("rel_player_like")}); raw(kClearTasks, {p.a, p.b, 1, 0});
            raw(kBlockEvents, {p.a, p.b, 1}); raw(kWander, {p.a, p.b, fbits(40000.f), 0}); raw(kKeepTask, {p.a, p.b, 1});
            break;
        case 4:
            raw(kBlockEvents, {p.a, p.b, 0}); raw(kRelGroup, {p.a, p.b, joaat("rel_player_enemy")});
            raw(kCombatInfo, {p.a, p.b, joaat("aggressive")});
            raw(kCombat, {p.a, p.b, me.a, me.b, 0, 0, 0xFFFFFFFF, 0}); raw(kKeepTask, {p.a, p.b, 1});
            break;
        default:
            raw(kFreeze, {p.a, p.b, 0}); raw(kInvincible, {p.a, p.b, 0});
            raw(kBlockEvents, {p.a, p.b, 0}); raw(kKeepTask, {p.a, p.b, 0});
        }
        ++n;
    }
    util::notify("%s: %d people within 30 m", kNearActions[g_nearAct], n);
}

void hostile(const Ped& p) {
    raw(kMission, {p.a, p.b, 1, 1});
    raw(kRelGroup, {p.a, p.b, joaat("rel_player_enemy")});
    raw(kBlockEvents, {p.a, p.b, 1});
    raw(0x837128368F5D2EECull, {p.a, p.b, 0, 0});
    raw(0xC94D0257389DD3F2ull, {p.a, p.b, 2});
    raw(kCombatInfo, {p.a, p.b, joaat("aggressive")});
}

// A model to copy: a random nearby ordinary person (police models won't attack you in this game).
uint64_t enemyModel() {
    std::vector<uint64_t> keys;
    for (const Ped& p : game::nearbyPeds(80.f, 64)) {
        if (!game::exists(p) || kept(p) || PED::IS_PED_DEAD_OR_DYING(p, TRUE)) continue;
        if (yes(raw(kIsCop, {p.a, p.b}))) continue;
        if (game::nativeOk(kIsHuman) && !yes(raw(kIsHuman, {p.a, p.b}))) continue;
        keys.push_back(game::modelOf(p));
    }
    if (keys.empty()) return 0;
    return keys[std::uniform_int_distribution<size_t>(0, keys.size() - 1)(g_rng)];
}

void spawnEnemiesJob(uint64_t key, int n) {
    const Ped me = game::me();
    if (!game::exists(me) || !game::loadModel(key, 6000)) return util::notify("Couldn't load the enemy model");
    const Vector3 c = game::coords(me);
    const float turn = std::uniform_real_distribution<float>(0.f, 6.2831853f)(g_rng);
    int made = 0;
    for (int i = 0; i < n; ++i) {
        const float a = turn + i * 6.2831853f / n, r = 50.f + std::uniform_real_distribution<float>(-4.f, 4.f)(g_rng);
        Vector3 at = game::vec(c.x + r * std::cos(a), c.y + r * std::sin(a), c.z);
        float gz = 0;
        at.z = game::groundZ(at, &gz) ? gz + 1.f : c.z;
        Ped p;
        if (!game::createPed(key, at, std::atan2(-(c.x - at.x), c.y - at.y), &p) || !p.valid()) continue;
        hostile(p);
        game::giveWeaponSet(p, i % 2 ? 2 : 1);
        raw(kRegisterTarget, {p.a, p.b, me.a, me.b, 1});
        raw(kCombat, {p.a, p.b, me.a, me.b, 0, 0, 0xFFFFFFFF, 0});
        raw(kKeepTask, {p.a, p.b, 1});
        g_enemies.push_back(p);
        ++made;
    }
    game::releaseModel(key);
    util::notify("%d enemies coming from about 50 m", made);
}

// ================= mission stage skip (mission.rs) =================
constexpr uint64_t kEventType = 0xB73A81DDDB2C9477ull, kSubmitEvent = 0xE220C2324E227F3Cull, kPlayerIndex = 0x26A8372BB81C7A4Full;
void skipStage() {
    const uint64_t rec = vspawn::typeRecord(kEventType);
    if (!rec) return util::notify("Skip unavailable here: this script thread has no mission event type");
    alignas(16) uint64_t payload[0x1B0 / 8] = {};
    payload[0] = 4;  // SKIP_STAGE
    alignas(16) uint64_t tyo[3] = {0, 0, rec};
    const uint64_t* pi = raw(kPlayerIndex, {});
    uint64_t bits = 1ull << ((pi ? pi[0] : 0) & 63);
    if (!raw(kSubmitEvent, {reinterpret_cast<uint64_t>(payload), reinterpret_cast<uint64_t>(tyo), reinterpret_cast<uint64_t>(&bits)}))
        return util::notify("Skip unavailable on this game build");
    util::log("wsport2: mission skip event sent (record %llx)", (unsigned long long)rec);
    util::notify("Skip sent (works on mission stages only)");
}

// ================= no rain (toggles.rs) =================
constexpr uint64_t kSetWeather = 0x01F6A4A5A6E8B0E5ull, kWeatherFrozen = 0x247EEB5028B53208ull, kRainLevel = 0x3ECFDDB46CE4A0B3ull;
bool g_noRain = false;
void clearSky() {
    raw(kSetWeather, {joaat("am_clear"), 1, 1, 0, fbits(0.f), 0, 1});
    raw(kWeatherFrozen, {1});
}

double g_nextSlow = 0;
void needs(ui::Menu& m, uint64_t id) { if (!game::nativeOk(id)) m.na(); }
}  // namespace

// ================================ menu rows ================================
void policeRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.action("Clear Wanted and Heat", "Clears the wanted level and everything behind it: incidents, law standing, witnesses and "
             "suspect records, for you and your vehicle. (worldsmith by worldsmithh)", clearAllHeat);
    m.action("Wanted Level +1", "One more star, up to the game's current cap. (worldsmith by worldsmithh)", [] {
        const Ped p = game::me();
        const uint64_t* r = raw(kGetWantedLevel, {p.a, p.b});
        const int cur = r ? int(r[0]) : 0, mx = maxWanted();
        raw(kSetWantedForPed, {p.a, p.b, uint64_t(std::min(cur + 1, mx))});
        util::notify("Wanted level %d of %d", std::min(cur + 1, mx), mx);
    });
    needs(m, kSetWantedForPed);
    m.list("Suspect Stars", &g_crimeTier, {"None", "1", "2", "3", "4", "5", "6"}, "Your criminal status with the law "
           "(the suspect stars the game keeps apart from the wanted level). (worldsmith by worldsmithh)", [] {
        setCrimeTier(game::me(), g_crimeTier);
        util::notify("Suspect stars %d (reads %d)", g_crimeTier, crimeTier(game::me()));
    });
    needs(m, kSetStanding);
    m.toggle("Lock Suspect Stars", &g_crimeLock, "Keeps Suspect Stars where you set them. (worldsmith by worldsmithh)");
}

void healthRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.action("Armour Vest", "Puts the game's armour vest on you (or refills it). (worldsmith by worldsmithh)", [] {
        jobs::post("Armour vest", armourJob);
    });
    needs(m, kZoneMax);
}

int buildBond() {
    int id = ui::create("Jason & Lucia");
    ui::Menu& m = ui::get(id);
    m.info("Relationship Now", "How the game rates Jason and Lucia's relationship right now.", [] { return workshop::russian(bondLabel()); });
    m.list("Relationship", &g_bond, {"Game Decides", kStates[0], kStates[1], kStates[2], kStates[3]},
           "Holds their relationship at a level; Game Decides hands it back (the value you had is restored). (worldsmith by worldsmithh)", pickBond);
    needs(m, kSetRelState);
    m.info("Jason's Temper", "Jason's temper as the game reads it.", [] { return workshop::russian(temperLabel(0)); });
    m.list("Jason Temper", &g_temper[0], {"Game Decides", kTempers[0], kTempers[1], kTempers[2], kTempers[3]},
           "Holds Jason's temper. (worldsmith by worldsmithh)", [] { pickTemper(0); });
    needs(m, kSetTemperValue);
    m.info("Lucia's Temper", "Lucia's temper as the game reads it.", [] { return workshop::russian(temperLabel(1)); });
    m.list("Lucia Temper", &g_temper[1], {"Game Decides", kTempers[0], kTempers[1], kTempers[2], kTempers[3]},
           "Holds Lucia's temper. (worldsmith by worldsmithh)", [] { pickTemper(1); });
    needs(m, kSetTemperValue);
    return id;
}

void peopleRows(int menu) {
    settingsm::keepInt("x_near_action", &g_nearAct, 0, 5);
    settingsm::keepInt("x_enemy_count", &g_enemyCount, 0, 2);
    ui::Menu& m = ui::get(menu);
    m.list("Action for People Around You", &g_nearAct, std::vector<std::string>(kNearActions, kNearActions + 6), "What the command below does to everyone within 30 m.");
    m.action("Apply to People Around You", "Everyone within 30 m (not you, players or your bodyguards). (worldsmith by worldsmithh)", actOnNearby);
    m.list("Enemy Count", &g_enemyCount, {"1", "10", "20"}, "How many enemies Spawn Enemies sends.");
    m.action("Spawn Enemies", "Armed enemies, dressed like the people around you, close in from about 50 m. (worldsmith by worldsmithh)", [] {
        const uint64_t key = enemyModel();
        if (!key) return util::notify("Nobody around to copy: try a busier street");
        const int n = kEnemyCounts[g_enemyCount];
        jobs::post("Spawning enemies", [key, n] { spawnEnemiesJob(key, n); });
    });
    m.action("Remove Spawned Enemies", "Deletes the enemies Spawn Enemies made.", [] {
        int n = 0;
        for (Ped p : g_enemies) if (game::exists(p) && game::deleteEntity(p)) ++n;
        g_enemies.clear();
        util::notify("Removed: %d", n);
    });
}

void missionRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.action("Skip Mission Stage", "Asks the mission script to skip its current stage, the way the game's own debug skip does. "
             "Works on mission stages only. (worldsmith by worldsmithh)", skipStage);
    needs(m, kSubmitEvent);
}

void weatherRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.toggle("No Rain", &g_noRain, "Clear skies, held: rain is stopped whenever it starts. (worldsmith by worldsmithh)", [] {
        if (g_noRain) clearSky(); else raw(kWeatherFrozen, {0});
    });
    needs(m, kSetWeather);
}

void teleportRows(int menu) {
    ui::get(menu)
        .action("Teleport 20 m Up", "Puts you (or your vehicle) 20 m above where you are. (worldsmith by worldsmithh)", [] {
            const Entity e = game::mover();
            if (!game::exists(e)) return;
            bookmarks::rememberSpot();
            const Vector3 c = game::coords(e);
            game::teleport(e, game::vec(c.x, c.y, c.z + 20.f));
        })
        .action("Bring Nearest Vehicle", "The nearest vehicle within 80 m appears in front of you. (worldsmith by worldsmithh)", [] {
            const Ped me = game::me();
            const Vector3 c = game::coords(me);
            Vehicle best{};
            float bd = 80.f;
            for (const Vehicle& v : game::nearbyVehicles(80.f, 64)) {
                if (!game::exists(v) || v == game::vehicle()) continue;
                const float d = game::dist(game::coords(v), c);
                if (d < bd) { bd = d; best = v; }
            }
            if (!best.valid()) return util::notify("No vehicle within 80 m");
            game::teleport(best, game::offset(me, 0.f, 5.f, 0.5f));
            VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(best, FALSE, 0, FALSE);
            util::notify("Vehicle brought");
        });
}

void tick(double now) {
    if (now < g_nextSlow) return;
    g_nextSlow = now + 0.5;
    const Ped p = game::me();
    if (!game::exists(p)) return;
    if (g_crimeLock && crimeTier(p) != g_crimeTier) setCrimeTier(p, g_crimeTier);
    if (g_bond > 0 && bondState() != g_bond - 1) forceBond(g_bond - 1);
    for (int c = 0; c < 2; ++c) {
        const int k = g_temper[c];
        if (k > 0 && (temperLevel(kLeads[c]) != kTemperLevels[k - 1] || temperCond(kLeads[c]) != 0)) forceTemper(c, k - 1);
    }
    if (g_noRain && game::nativeOk(kRainLevel)) {
        const uint64_t* r = raw(kRainLevel, {});
        if (r && tof(r[0]) > 0.01f) clearSky();
    }
    g_enemies.erase(std::remove_if(g_enemies.begin(), g_enemies.end(), [](const Ped& e) { return !game::exists(e); }), g_enemies.end());
}

void reset() {
    g_crimeLock = false;
    if (g_bond) { g_bond = 0; pickBond(); }
    for (int c = 0; c < 2; ++c) if (g_temper[c]) { g_temper[c] = 0; pickTemper(c); }
    if (g_noRain) { g_noRain = false; raw(kWeatherFrozen, {0}); }
}

}  // namespace wsport2
