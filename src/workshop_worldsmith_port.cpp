// Workshop Trainer - features ported from worldsmith by worldsmithh (GPL-3.0-or-later).
//
// Source: https://github.com/worldsmithh/WorldSmithTrainerVI, commit 71842047586d8cefcdbc9472be070a5c6d844227
// (core/src/toggles.rs, core/src/mission.rs, core/src/spawn.rs). Native ids, arguments and the vehicle respray /
// letterbox / dirt-colour memory layouts are worldsmith's, re-implemented here in C++ for build 1.0.2.1.
// Credit: "worldsmith by worldsmithh" (see NOTICE.md and licenses\WorldSmith-NOTICE.md).
//
// Memory work is guarded three ways: the game build (vmods::inspect only answers on 1.0.2.1), the first bytes of
// every routine called or patched (read from the 1.0.2.1 executable), and SEH around every read, write and call.
#include "kerosene.h"
#include "workshop_cheats.hpp"
#include "workshop_language.hpp"

#include <cstring>
#include <random>

namespace wsport {
namespace {

// ---- natives (worldsmith's ids and arguments) ----
constexpr uint64_t kSetEntityProofs = 0x9076F4470511F663ull;        // (ped, mask: 1 bullet, 2 fire, 4 explosion, 0)
constexpr uint64_t kDefenseTypeModifier = 0x1AC032FA6C0B6635ull;    // (player, type, float)
constexpr uint64_t kFallDamageScale = 0x904A2993EA9F3327ull;        // (ped, float)
constexpr uint64_t kSpecialAbilityMeter = 0x74C5D2DAF356C98Eull;    // (ped, 0, float)
constexpr uint64_t kHealthRecharge = 0x14308F2177663DBBull;         // (player, float)
constexpr uint64_t kRagdollBlock = 0x988D727BD996A138ull;           // (ped, flags)
constexpr uint64_t kRagdollUnblock = 0x302FF5B42792EFE0ull;         // (ped, flags)
constexpr uint64_t kRagdollFromImpact = 0x16F545DA2066C11Aull;      // (ped, bool)
constexpr uint64_t kSetFireAmmo = 0x080FFE81EDA3499Eull;            // (player, bool)
constexpr uint64_t kAbsolveByFaction = 0xF617195306751EC8ull;       // (ped, joaat faction, bool)
constexpr uint64_t kWantedActionInhibited = 0xC6E004E4798B2EC7ull;  // (ped, bool)
constexpr uint64_t kIsCutscenePlaying = 0x5729033625EDA6F2ull;      // ()
constexpr uint64_t kSetControlNextFrame = 0x045C4FA1175DA798ull;    // (0, control hash, float)
constexpr uint64_t kPhotoModeThisFrame = 0x21A3A4042A77F3DCull;     // () hides the game's HUD for this frame
constexpr uint64_t kIsPlayerBeingArrested = 0x9C3A7C8B37E7C516ull;  // (ped, bool)
constexpr uint64_t kIsScreenFadedOut = 0x20D007B80AB8D37Full;       // ()
constexpr uint64_t kSetPetrolFraction = 0x27AF2B2CB362AC7Bull;      // (vehicle, float)
constexpr uint64_t kGetPetrol = 0x9D3825FF88C2ACF0ull;              // (vehicle, float* capacity, float* level)
constexpr uint64_t kHasNitrous = 0xCAC43A3DF62352DDull;             // (vehicle)
constexpr uint64_t kFitNitrous = 0xF8D9720AB9633C40ull;             // (vehicle, kit)
constexpr uint64_t kSetNitrousLevel = 0xF8608BD96BB7A1E7ull;        // (vehicle, float)
constexpr uint64_t kResetAllDirt = 0x64F3F1110638A77Eull;           // (vehicle)
constexpr uint64_t kRemoveDecalsFromVeh = 0x28D1EA2EEAD34512ull;    // (vehicle)
constexpr uint64_t kDirt = 0x116EA2F58A73CB9Full, kMud = 0x9B34CD75B2EA1B68ull, kInteriorDirt = 0x5575CDEB38C8B5A0ull,
                   kWet = 0x9042E078A5544F60ull;                    // (vehicle, float)
constexpr uint64_t kLocalDirt = 0xB9B374CC2F030170ull;              // (vehicle, vec3, float radius, 0)

constexpr uint32_t kInputSkipCutscene = 0xCDC4E4E9u, kInputMenuOption = 0xFBD7B3E6u;
constexpr uint32_t kFallDamageType = 10;
constexpr float kFallScaleDefault = 15.0f, kRegenMult = 8.0f;
constexpr uint64_t kAllRagdollBlocks = 0x2F7F7;
constexpr uint32_t kNitrousKit = 0x587B20F4u;

uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

template <class... A>
void call(uint64_t id, A... args) { if (game::nativeOk(id)) vh::invoke<void>(id, args...); }
float f(float x) { return x; }

std::mt19937 g_rng{std::random_device{}()};

// ---- state ----
bool g_bullet = false, g_fire = false, g_explosion = false, g_noFall = false, g_stagger = false, g_regen = false,
     g_focus = false, g_fireAmmo = false, g_forgive = false, g_hideHud = false, g_noBars = false, g_skipCutscenes = false,
     g_failSkip = false, g_infiniteFuel = false, g_nitrous = false, g_alwaysClean = false;
uint64_t g_appliedProofs = 0;
double g_nextSlow = 0;
double g_sceneAt = 0;
double g_failAt = 0;
bool g_failFaded = false;

// =========================== memory: base and guarded access ===========================
uint64_t base() { return reinterpret_cast<uint64_t>(getGameBase()); }

bool sameBytes(uint64_t rva, const uint8_t* sig, size_t n) {
    const uint64_t b = base();
    if (!b) return false;
    __try {
        return memcmp(reinterpret_cast<const void*>(b + rva), sig, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The letterbox: the game sets a byte (RVA 0x08012A29) that keeps cutscene black bars on; its own "bars off" routine
// at 0x03238F10 is `mov byte [rip+...], 1; ret` writing exactly that byte. Holding it at 1 keeps the bars away.
constexpr uint64_t kLetterboxOff = 0x03238F10, kLetterboxKill = 0x08012A29;
const uint8_t kLetterboxSig[] = {0xC6, 0x05, 0x12, 0x9B, 0xDD, 0x04, 0x01, 0xC3};
int g_barsOk = 0;  // 0 unchecked, 1 ok, -1 not this code

void noBlackBars() {
    if (g_barsOk == 0) {
        g_barsOk = sameBytes(kLetterboxOff, kLetterboxSig, sizeof kLetterboxSig) ? 1 : -1;
        if (g_barsOk < 0) util::log("wsport: no black bars off: the letterbox code isn't 1.0.2.1's");
    }
    if (g_barsOk < 0) return;
    __try {
        *reinterpret_cast<volatile uint8_t*>(base() + kLetterboxKill) = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_barsOk = -1;
    }
}

// =========================== vehicle respray (worldsmith spawn.rs: respray / palette) ===========================
// The car's mod component (CVehicleModComponent, through 0x04E68150) lists its fitted item definitions at +0x308
// (count +0x304). A definition's values (+0x30, count +0x2C) point at entries in the game's paint tables; an entry
// (+0x10 slot hash, +0x14 colour hash) sits in a run of same-shaped entries, `vs` bytes apart (0x38 colours, 0x20
// finishes). Pointing the definition at the neighbouring definition (0x80 bytes per table step) that carries the
// wanted colour, then asking the component to rebuild the look (0x0082C970), repaints the car.
constexpr uint64_t kRebuildRva = 0x0082C970, kDirtShaderRva = 0x04F56F90;
const uint8_t kRebuildSig[] = {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0xB8, 0x38, 0x10, 0x00, 0x00};
const uint8_t kDirtShaderSig[] = {0x48, 0x83, 0xC1, 0x18, 0xBA, 0x15, 0x00, 0x00, 0x00, 0xE9};
using RebuildFn = uint64_t(__fastcall*)(uint64_t, uint64_t, uint32_t, uint64_t);
using DirtShaderFn = uint64_t(__fastcall*)(uint64_t);

bool ptrOk(uint64_t p) { return p > 0x10000 && p < 0x00007FFFFFFFFFFFull && (p & 7) == 0; }
template <class T>
T rd(uint64_t p) { return *reinterpret_cast<const T*>(p); }  // only inside __try

uint64_t valueOf(uint64_t d, uint64_t j) {
    const uint64_t s = rd<uint64_t>(d + 0x30);
    if (!ptrOk(s)) return 0;
    const uint64_t it = rd<uint64_t>(s + 8 * j);
    if (!ptrOk(it)) return 0;
    const uint64_t v = rd<uint64_t>(it + 0x10);
    return ptrOk(v) ? v : 0;
}
bool paintSlot(uint32_t s) { return s == 0xA16130B6u || s == 0x7ED76B9Fu || s == 0x4C440679u; }
void tableOf(uint64_t v, uint64_t vs, uint64_t* lo, uint64_t* hi) {
    const uint64_t a = rd<uint64_t>(v);
    const uint32_t b = rd<uint32_t>(v + 0x10);
    auto same = [&](uint64_t x) { return rd<uint64_t>(x) == a && rd<uint32_t>(x + 0x10) == b; };
    *lo = v;
    while (v - *lo < vs * 4096 && same(*lo - vs)) *lo -= vs;
    *hi = v;
    while (*hi - v < vs * 4096 && same(*hi + vs)) *hi += vs;
}
bool hasColour(uint64_t v, uint64_t vs, uint32_t c) {
    uint64_t lo, hi;
    tableOf(v, vs, &lo, &hi);
    for (uint64_t x = lo; x <= hi; x += vs)
        if (rd<uint32_t>(x + 0x14) == c) return true;
    return false;
}

struct Entry { uint64_t at, d, v, j; };

// Every paint entry of the car (worldsmith's `entries`). Inside __try.
int paintEntries(uint64_t comp, uint64_t vs, Entry* out, int cap) {
    const uint32_t n = std::min<uint32_t>(rd<uint32_t>(comp + 0x304), 512);
    const uint64_t list = rd<uint64_t>(comp + 0x308);
    if (!ptrOk(list)) return 0;
    int k = 0;
    for (uint32_t i = 0; i < n && k < cap; ++i) {
        const uint64_t d = rd<uint64_t>(list + 8ull * i);
        if (!ptrOk(d)) continue;
        const uint32_t m = std::min<uint32_t>(rd<uint32_t>(d + 0x2C), 8);
        for (uint32_t j = 0; j < m; ++j) {
            const uint64_t v = valueOf(d, j);
            if (!v || !paintSlot(rd<uint32_t>(v + 0x10))) continue;
            uint64_t lo, hi;
            tableOf(v, vs, &lo, &hi);
            if (hi - lo < vs * 16) continue;
            out[k++] = {list + 8ull * i, d, v, j};
            break;
        }
    }
    return k;
}

// Returns the colour (finish) hash put on, 0 on failure. target 0: the next one in the table; random: a random one.
// `from`: the colour last put on (the component can keep reporting the old one), so Next moves on from it.
uint32_t resprayRaw(uint64_t veh, uint64_t comp, uint64_t vs, uint32_t target, bool random, uint32_t rnd, uint32_t from, int* doneOut) {
    *doneOut = 0;
    __try {
        Entry e[64];
        const int k = paintEntries(comp, vs, e, 64);
        if (!k) return 0;
        uint64_t lo, hi;
        tableOf(e[0].v, vs, &lo, &hi);
        if (!target && random) {
            const uint64_t count = (hi - lo) / vs + 1;
            target = rd<uint32_t>(lo + (rnd % count) * vs + 0x14);
        } else if (!target) {
            uint32_t cur = rd<uint32_t>(e[0].v + 0x14);
            uint64_t x = e[0].v;
            if (from && from != cur)
                for (uint64_t y = lo; y <= hi; y += vs)
                    if (rd<uint32_t>(y + 0x14) == from) { x = y; cur = from; break; }
            const uint64_t start = x;
            for (;;) {
                x = x >= hi ? lo : x + vs;
                const uint32_t c = rd<uint32_t>(x + 0x14);
                if (x == start) { target = c; break; }
                bool all = c != cur;
                for (int i = 1; i < k && all; ++i) all = hasColour(e[i].v, vs, c);
                if (all) { target = c; break; }
            }
        }
        int done = 0;
        for (int i = 0; i < k; ++i) {
            uint64_t tlo, thi;
            tableOf(e[i].v, vs, &tlo, &thi);
            uint64_t t = 0;
            for (uint64_t x = tlo; x <= thi; x += vs)
                if (rd<uint32_t>(x + 0x14) == target) { t = x; break; }
            if (!t) continue;
            const uint64_t nd = uint64_t(int64_t(e[i].d) + (int64_t(t) - int64_t(e[i].v)) / int64_t(vs) * 0x80);
            if (valueOf(nd, e[i].j) == t) {
                *reinterpret_cast<uint64_t*>(e[i].at) = nd;
                ++done;
            }
        }
        *doneOut = done;
        if (!done) return 0;
        reinterpret_cast<RebuildFn>(base() + kRebuildRva)(comp + 0x10, veh, 0xB, comp + 0x60);
        return target;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool dirtColourRaw(uint64_t veh, float r, float g, float b) {
    __try {
        const uint64_t d = rd<uint64_t>(veh + 0x28);
        if (!ptrOk(d)) return false;
        const uint64_t p = reinterpret_cast<DirtShaderFn>(base() + kDirtShaderRva)(d);
        if (!ptrOk(p)) return false;
        for (uint64_t off : {0x124ull, 0x134ull}) {
            float* c = reinterpret_cast<float*>(p + off);
            c[0] = r; c[1] = g; c[2] = b;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The car you're in, resolved to the game's objects. False with a message when it can't be.
bool carObjects(uint64_t* veh, uint64_t* comp) {
    const Vehicle v = game::vehicle();
    if (!v.valid()) { util::notify("Get in a vehicle first"); return false; }
    vmods::Info info;
    if (!vmods::inspect(v, &info) || !info.vehicle || !info.compC1E) {
        util::notify("Paint isn't available on this game build");
        return false;
    }
    *veh = info.vehicle;
    *comp = info.compC1E;
    return true;
}

void respray(uint64_t vs, bool random) {
    if (!sameBytes(kRebuildRva, kRebuildSig, sizeof kRebuildSig)) return util::notify("Paint isn't available on this game build");
    uint64_t veh = 0, comp = 0;
    if (!carObjects(&veh, &comp)) return;
    static uint64_t lastVeh[2] = {0, 0};
    static uint32_t lastColour[2] = {0, 0};
    const int k = vs == 0x38 ? 0 : 1;
    if (lastVeh[k] != veh) { lastVeh[k] = veh; lastColour[k] = 0; }
    int done = 0;
    uint32_t c = 0;
    // A random colour can be missing from some of the car's paint tables: try a few (as worldsmith does).
    for (int tries = 0; tries < (random ? 8 : 1) && !c; ++tries)
        c = resprayRaw(veh, comp, vs, 0, random, uint32_t(g_rng()), random ? 0 : lastColour[k], &done);
    if (c) lastColour[k] = c;
    util::log("wsport: respray %s vs %#llx: %d entries -> %08X", random ? "random" : "next", (unsigned long long)vs, done, c);
    if (!c) return util::notify("This vehicle has no paint the game lets us change");
    util::notify(vs == 0x38 ? "New paint: %08X" : "New finish: %08X", c);
}

// ---- mission helpers (worldsmith mission.rs / toggles.rs) ----
void skipCutsceneTick(double now) {
    if (!game::nativeOk(kIsCutscenePlaying) || !vh::invoke<bool>(kIsCutscenePlaying)) { g_sceneAt = 0; return; }
    if (g_sceneAt == 0) { g_sceneAt = now; util::log("wsport: cutscene playing, holding skip"); }
    if (std::fmod(now - g_sceneAt, 2.5) < 2.0) call(kSetControlNextFrame, 0, kInputSkipCutscene, f(1.0f));
}

// After you die or are arrested in a mission, the game fades out and offers "retry from checkpoint"; this presses
// the menu option for you (alternating the two values worldsmith uses), for up to 30 s.
void failSkipTick(double now) {
    const Ped me = game::me();
    const bool failing = PED::IS_PED_DEAD_OR_DYING(me, TRUE) ||
                         (game::nativeOk(kIsPlayerBeingArrested) && vh::invoke<bool>(kIsPlayerBeingArrested, me, TRUE));
    if (g_failAt != 0 && now - g_failAt > 30.0) { g_failAt = 0; g_failFaded = false; }
    if (g_failAt == 0) {
        if (failing) { g_failAt = now; util::log("wsport: player down, auto-skip armed"); }
        return;
    }
    if (!g_failFaded && game::nativeOk(kIsScreenFadedOut) && vh::invoke<bool>(kIsScreenFadedOut)) g_failFaded = true;
    if (!g_failFaded) return;
    const double t = std::fmod(now - g_failAt, 1.0);
    if (std::fmod(t, 0.5) < 0.2) call(kSetControlNextFrame, t < 0.5 ? 0 : 2, kInputMenuOption, f(1.0f));
}

std::string fuelText() {
    const Vehicle v = game::vehicle();
    if (!v.valid() || !game::nativeOk(kGetPetrol)) return "n/a";
    float cap = 0, lvl = 0;
    vh::invoke<void>(kGetPetrol, v, &cap, &lvl);
    return cap > 0 ? util::fmt("%.1f / %.1f", lvl, cap) : "n/a";
}

void cleanCar(const Vehicle& v) {
    call(kResetAllDirt, v);
    call(kRemoveDecalsFromVeh, v);
    for (uint64_t id : {kDirt, kMud, kInteriorDirt, kWet}) call(id, v, f(0.0f));
}

void applyProofs(const Ped& p) {
    const uint64_t mask = (g_bullet ? 1 : 0) | (g_fire ? 2 : 0) | (g_explosion ? 4 : 0);
    call(kSetEntityProofs, p, mask, uint64_t(0));
    g_appliedProofs = mask;
}

void needs(ui::Menu& m, uint64_t id) { if (!game::nativeOk(id)) m.na(); }
}  // namespace

void resprayCurrent(uint64_t vs, bool random) { respray(vs, random); }

// ================================ menu rows ================================
void healthRows(int menu) {
    ui::Menu& m = ui::get(menu);
    auto proofs = [] { if (game::exists(game::me())) applyProofs(game::me()); };
    m.toggle("Bulletproof", &g_bullet, "Bullets don't hurt you. (worldsmith by worldsmithh)", proofs); needs(m, kSetEntityProofs);
    m.toggle("Fireproof", &g_fire, "Fire doesn't hurt you. (worldsmith by worldsmithh)", proofs); needs(m, kSetEntityProofs);
    m.toggle("Explosion-Proof", &g_explosion, "Explosions don't hurt you. (worldsmith by worldsmithh)", proofs); needs(m, kSetEntityProofs);
    m.toggle("No Fall Damage", &g_noFall, "Falls from any height don't hurt you. (worldsmith by worldsmithh)", [] {
        if (!g_noFall && game::exists(game::me())) {
            call(kFallDamageScale, game::me(), f(kFallScaleDefault));
            call(kDefenseTypeModifier, game::player(), kFallDamageType, f(1.0f));
        }
    });
    needs(m, kFallDamageScale);
    m.toggle("Stagger-Proof", &g_stagger, "Hits, bumps and explosions don't knock you over or make you stagger. (worldsmith by worldsmithh)", [] {
        if (!g_stagger && game::exists(game::me())) {
            call(kRagdollUnblock, game::me(), kAllRagdollBlocks);
            call(kRagdollFromImpact, game::me(), TRUE);
        }
    });
    needs(m, kRagdollBlock);
    m.toggle("Fast Health Regen", &g_regen, "Your health comes back eight times faster. (worldsmith by worldsmithh)", [] {
        if (!g_regen) call(kHealthRecharge, game::player(), f(1.0f));
    });
    needs(m, kHealthRecharge);
    m.toggle("Infinite Focus", &g_focus, "Your focus (special ability) meter stays full. (worldsmith by worldsmithh)");
    needs(m, kSpecialAbilityMeter);
}

void policeRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.toggle("Police Forgive You", &g_forgive, "The game's own amnesty: the law faction absolves you and wanted actions are "
             "held back, so police stop coming for what you did. (worldsmith by worldsmithh)", [] {
        if (!g_forgive && game::exists(game::me())) {
            call(kAbsolveByFaction, game::me(), joaat("law"), FALSE);
            call(kWantedActionInhibited, game::me(), FALSE);
        }
    });
    needs(m, kAbsolveByFaction);
}

void weaponRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.toggle("Fire Ammo", &g_fireAmmo, "The game's own incendiary rounds for every gun. (worldsmith by worldsmithh)", [] {
        call(kSetFireAmmo, game::player(), g_fireAmmo ? TRUE : FALSE);
    });
    needs(m, kSetFireAmmo);
}

void screenRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.toggle("Hide Game HUD", &g_hideHud, "Hides the game's own HUD (minimap, prompts, money) the way its photo mode does. "
             "Pair with Clean Recording Mode for clean footage. (worldsmith by worldsmithh)");
    needs(m, kPhotoModeThisFrame);
    m.toggle("No Black Bars", &g_noBars, "Removes the black letterbox bars from cutscenes. (worldsmith by worldsmithh)");
}

void missionRows(int menu) {
    ui::Menu& m = ui::get(menu);
    m.toggle("Skip Cutscenes", &g_skipCutscenes, "Every cutscene is skipped as it starts. (worldsmith by worldsmithh)");
    needs(m, kIsCutscenePlaying);
    m.toggle("Auto-Retry on Fail", &g_failSkip, "When you die or are arrested in a mission, the retry-from-checkpoint option "
             "is picked for you. (worldsmith by worldsmithh)");
    needs(m, kSetControlNextFrame);
}

int buildLooks() {
    int id = ui::create("Fuel, Paint & Looks");
    ui::Menu& m = ui::get(id);
    m.info("Fuel", "Fuel left in the vehicle you're in, and the tank size.", fuelText);
    m.action("Refuel", "Fills the tank. (worldsmith by worldsmithh)", [] {
        const Vehicle v = game::vehicle();
        if (!v.valid()) return util::notify("Get in a vehicle first");
        call(kSetPetrolFraction, v, f(1.0f));
        util::notify("Tank full");
    });
    needs(m, kSetPetrolFraction);
    m.toggle("Infinite Fuel", &g_infiniteFuel, "The tank of whatever you drive stays full. (worldsmith by worldsmithh)");
    needs(m, kSetPetrolFraction);
    m.toggle("Unlimited Nitrous", &g_nitrous, "Fits the game's own nitrous to your vehicle and keeps it full. (worldsmith by worldsmithh)");
    needs(m, kSetNitrousLevel);
    m.action("Next Paint", "Repaints the vehicle you're in with the next colour of the game's palette. (worldsmith by worldsmithh)",
             [] { respray(0x38, false); });
    m.action("Random Paint", "A random colour from the game's palette.", [] { respray(0x38, true); });
    m.action("Next Finish", "The next paint finish (matte, metallic, pearl...). (worldsmith by worldsmithh)", [] { respray(0x20, false); });
    m.action("Random Finish", "A random paint finish.", [] { respray(0x20, true); });
    m.action("Random Dirt Colour", "Gives the dirt on the vehicle a random colour (try Make Filthy first). (worldsmith by worldsmithh)", [] {
        if (!sameBytes(kDirtShaderRva, kDirtShaderSig, sizeof kDirtShaderSig)) return util::notify("Paint isn't available on this game build");
        uint64_t veh = 0, comp = 0;
        if (!carObjects(&veh, &comp)) return;
        std::uniform_real_distribution<float> u(0.f, 1.f);
        util::notify(dirtColourRaw(veh, u(g_rng), u(g_rng), u(g_rng)) ? "Dirt colour changed" : "Couldn't change the dirt colour");
    });
    m.toggle("Always Clean", &g_alwaysClean, "Keeps the vehicle you drive free of dirt, mud, decals and water. (worldsmith by worldsmithh)");
    needs(m, kResetAllDirt);
    m.action("Make Filthy", "As dirty and muddy as a vehicle gets. (worldsmith by worldsmithh)", [] {
        const Vehicle v = game::vehicle();
        if (!v.valid()) return util::notify("Get in a vehicle first");
        g_alwaysClean = false;
        for (uint64_t nid : {kDirt, kMud, kInteriorDirt, kWet}) call(nid, v, f(1.0f));
        call(kLocalDirt, v, game::coords(v), f(10.0f), uint64_t(0));
        util::notify("As filthy as it gets");
    });
    return id;
}

// ================================ cheat presets ================================
void captureCheats(workshop::CheatProfile& p) {
    p.set(workshop::Bulletproof, g_bullet); p.set(workshop::Fireproof, g_fire); p.set(workshop::ExplosionProof, g_explosion);
    p.set(workshop::NoFallDamage, g_noFall); p.set(workshop::StaggerProof, g_stagger); p.set(workshop::FastRegen, g_regen);
    p.set(workshop::InfiniteFocus, g_focus); p.set(workshop::FireAmmo, g_fireAmmo); p.set(workshop::PoliceForgive, g_forgive);
    p.set(workshop::InfiniteFuel, g_infiniteFuel); p.set(workshop::GameNitrous, g_nitrous); p.set(workshop::AlwaysCleanCar, g_alwaysClean);
}
void applyCheats(const workshop::CheatProfile& p) {
    const Ped me = game::me();
    const bool have = game::exists(me);
    g_bullet = p.has(workshop::Bulletproof); g_fire = p.has(workshop::Fireproof); g_explosion = p.has(workshop::ExplosionProof);
    if (have) applyProofs(me);
    const bool fall = p.has(workshop::NoFallDamage), stagger = p.has(workshop::StaggerProof), regen = p.has(workshop::FastRegen);
    const bool fireAmmo = p.has(workshop::FireAmmo), forgive = p.has(workshop::PoliceForgive);
    if (have && g_noFall && !fall) { call(kFallDamageScale, me, f(kFallScaleDefault)); call(kDefenseTypeModifier, game::player(), kFallDamageType, f(1.0f)); }
    if (have && g_stagger && !stagger) { call(kRagdollUnblock, me, kAllRagdollBlocks); call(kRagdollFromImpact, me, TRUE); }
    if (g_regen && !regen) call(kHealthRecharge, game::player(), f(1.0f));
    if (g_fireAmmo && !fireAmmo) call(kSetFireAmmo, game::player(), FALSE);
    if (have && g_forgive && !forgive) { call(kAbsolveByFaction, me, joaat("law"), FALSE); call(kWantedActionInhibited, me, FALSE); }
    g_noFall = fall; g_stagger = stagger; g_regen = regen; g_fireAmmo = fireAmmo; g_forgive = forgive;
    g_focus = p.has(workshop::InfiniteFocus);
    g_infiniteFuel = p.has(workshop::InfiniteFuel); g_nitrous = p.has(workshop::GameNitrous); g_alwaysClean = p.has(workshop::AlwaysCleanCar);
    g_nextSlow = 0;
}

// ================================ tick / reset ================================
void tick(double now) {
    const Ped p = game::me();
    if (!game::exists(p)) return;
    // every frame
    if (g_hideHud && game::nativeOk(kPhotoModeThisFrame)) vh::invoke<void>(kPhotoModeThisFrame);
    if (g_noBars) noBlackBars();
    if (g_skipCutscenes) skipCutsceneTick(now);
    if (g_failSkip) failSkipTick(now);
    if (g_focus) call(kSpecialAbilityMeter, p, uint64_t(0), f(1.0f));
    if (g_nitrous) {
        const Vehicle v = game::vehicle();
        if (v.valid() && game::nativeOk(kSetNitrousLevel)) {
            if (game::nativeOk(kHasNitrous) && !vh::invoke<bool>(kHasNitrous, v)) call(kFitNitrous, v, uint64_t(kNitrousKit));
            call(kSetNitrousLevel, v, f(1.0f));
        }
    }
    if (now < g_nextSlow) return;
    g_nextSlow = now + 0.5;
    // twice a second (the game's scripts set these back)
    const uint64_t mask = (g_bullet ? 1 : 0) | (g_fire ? 2 : 0) | (g_explosion ? 4 : 0);
    if (mask || g_appliedProofs) applyProofs(p);
    if (g_noFall) {
        call(kDefenseTypeModifier, game::player(), kFallDamageType, f(0.0f));
        call(kFallDamageScale, p, f(-1.0f));
    }
    if (g_stagger) {
        call(kRagdollBlock, p, kAllRagdollBlocks);
        call(kRagdollFromImpact, p, FALSE);
    }
    if (g_regen) call(kHealthRecharge, game::player(), f(kRegenMult));
    if (g_fireAmmo) call(kSetFireAmmo, game::player(), TRUE);
    if (g_forgive) {
        call(kAbsolveByFaction, p, joaat("law"), TRUE);
        call(kWantedActionInhibited, p, TRUE);
    }
    const Vehicle v = game::vehicle();
    if (v.valid()) {
        if (g_infiniteFuel) call(kSetPetrolFraction, v, f(1.0f));
        if (g_alwaysClean) cleanCar(v);
    }
}

void reset() {
    const Ped p = game::me();
    const bool have = game::exists(p);
    if (have) {
        if (g_appliedProofs) { g_bullet = g_fire = g_explosion = false; applyProofs(p); }
        if (g_noFall) { call(kFallDamageScale, p, f(kFallScaleDefault)); call(kDefenseTypeModifier, game::player(), kFallDamageType, f(1.0f)); }
        if (g_stagger) { call(kRagdollUnblock, p, kAllRagdollBlocks); call(kRagdollFromImpact, p, TRUE); }
        if (g_regen) call(kHealthRecharge, game::player(), f(1.0f));
        if (g_fireAmmo) call(kSetFireAmmo, game::player(), FALSE);
        if (g_forgive) { call(kAbsolveByFaction, p, joaat("law"), FALSE); call(kWantedActionInhibited, p, FALSE); }
    }
    g_bullet = g_fire = g_explosion = g_noFall = g_stagger = g_regen = g_focus = g_fireAmmo = g_forgive = false;
    g_hideHud = g_noBars = g_skipCutscenes = g_failSkip = g_infiniteFuel = g_nitrous = g_alwaysClean = false;
}

}  // namespace wsport
