// Workshop Trainer - Jason and Lucia's body (weight, muscle, body type), ported from worldsmith by worldsmithh
// (GPL-3.0-or-later). Source: https://github.com/worldsmithh/WorldSmithTrainerVI, commit
// 71842047586d8cefcdbc9472be070a5c6d844227, core/src/body.rs and swap.rs::busy. Credit: "worldsmith by worldsmithh".
//
// The game keeps the lead's fitness in "body state" objects (character hash +0xC, tag +0x14, state +0x50: type +0xC,
// weight +0x10, muscle +0x1C, and a list of pending updates). Writing the shape and queueing the game's own
// "redress" update (6), then a player teleport-switch on the spot, rebuilds the character in the new shape. The
// objects are found by scanning the process's private read-write memory (once per change, worker fiber).
#include "kerosene.h"
#include "workshop_language.hpp"

#include <cstring>

namespace body {
namespace {

struct Lead { uint32_t player, ch, tag; };
const Lead kLeads[2] = {{0x2FE5AF54, 0xD058819F, 0xB3634B85}, {0x257E5BAC, 0x072B3FF4, 0x25350E5C}};  // Lucia, Jason
constexpr uint64_t kCurrentPlayer = 0x726FFB7950D1EB82ull, kByLevels = 0x2F989D7004B07C3Full, kByType = 0x27BFC989DE9F7B5Bull,
                   kGetStat = 0x5BEA2E0B99571F5Aull, kModel = 0x6DEF2C9A2589560Cull, kOutside = 0xAE81DA4D0D6EC694ull,
                   kTeleportSwitch = 0x0D8AD85198086247ull, kSwitchState = 0xCED1E23992A1AA21ull, kSwitching = 0xAD6886E212DF34E0ull,
                   kStopSwitch = 0xF96536DD12A0B022ull, kCharSwitching = 0xDDDB538E4C474272ull, kCutscene = 0x5729033625EDA6F2ull,
                   kFadedOut = 0x20D007B80AB8D37Full, kGpsRoute = 0xA62271C0366ECBA9ull;
constexpr uint32_t kNoHeading = 0x40E90FDB, kRedress = 6;
constexpr int kTypes = 17;

struct Shape { uint32_t kind = 0, weight = 0, muscle = 0; };

const uint64_t* raw(uint64_t id, std::initializer_list<uint64_t> cells) {
    if (!game::nativeOk(id)) return nullptr;
    nativeInit(id);
    for (uint64_t c : cells) nativePush64(c);
    return nativeCall();
}
bool yes(const uint64_t* r) { return r && (r[0] & 0xFF) != 0; }
bool rdRaw(uint64_t at, void* out, size_t n) {
    SIZE_T got = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n;
}
template <class T>
bool rd(uint64_t at, T& v) { return rdRaw(at, &v, sizeof v); }
bool ptrOk(uint64_t p) { return p > 0x10000 && p < 0x00007FFFFFFFFFFFull; }

const Lead* lead() {
    const uint64_t* r = raw(kCurrentPlayer, {});
    if (!r) return nullptr;
    for (const Lead& l : kLeads) if (l.player == uint32_t(r[0])) return &l;
    return nullptr;
}

bool shapeAt(uint64_t s, Shape* sh) { return rd(s + 0xC, sh->kind) && rd(s + 0x10, sh->weight) && rd(s + 0x1C, sh->muscle); }

bool state(uint64_t obj, const Lead& l, uint64_t* s, uint64_t* list, uint64_t* arr) {
    uint32_t c = 0, t = 0, ch2 = 0, cap = 0, n = 0;
    if (!rd(obj + 0xC, c) || c != l.ch || !rd(obj + 0x14, t) || t != l.tag) return false;
    if (!rd(obj + 0x50, *s) || !ptrOk(*s) || !rd(*s + 0x70, *list) || !ptrOk(*list) || !rd(*list + 8, *arr) || !ptrOk(*arr)) return false;
    Shape sh;
    if (!rd(*arr + 8, cap) || !rd(*list + 0x10, n) || !shapeAt(*s, &sh) || !rd(*s + 8, ch2)) return false;
    return ch2 == l.ch && cap >= 1 && cap <= 64 && n <= cap && sh.kind < kTypes && sh.weight < 16 && sh.muscle < 16;
}

std::vector<uint64_t> objects(const Lead& l) {
    std::vector<uint64_t> out;
    std::vector<uint8_t> b;
    const double t0 = util::now();
    uint64_t at = 0x10000;
    int chunks = 0;
    while (at < 0x7FFF00000000ull) {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof m)) break;
        const uint64_t base = reinterpret_cast<uint64_t>(m.BaseAddress), size = m.RegionSize;
        if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE && m.Protect == PAGE_READWRITE && size <= (64ull << 20)) {
            b.resize(size_t(size));
            if (rdRaw(base, b.data(), b.size())) {
                for (size_t k = 0; k + 0x18 <= b.size(); k += 8) {
                    uint32_t c, t;
                    memcpy(&c, &b[k + 0xC], 4);
                    if (c != l.ch) continue;
                    memcpy(&t, &b[k + 0x14], 4);
                    uint64_t s, li, ar;
                    if (t == l.tag && state(base + k, l, &s, &li, &ar)) out.push_back(base + k);
                }
            }
            if (++chunks % 8 == 0) WAIT(0);  // keep the game running
        }
        at = base + std::max<uint64_t>(size, 0x1000);
    }
    util::log("body: %08X: %d objects (%.1f s)", l.ch, int(out.size()), util::now() - t0);
    return out;
}

// The game's fitness table: (muscle, weight) -> body type.
struct Cell { uint32_t m, w, k; };
std::vector<Cell> grid(const Lead& l) {
    static uint32_t cachedFor = 0;
    static std::vector<Cell> cached;
    if (cachedFor == l.ch && !cached.empty()) return cached;
    std::vector<Cell> v;
    for (uint32_t m = 0; m < 8; ++m)
        for (uint32_t w = 0; w < 8; ++w) {
            uint64_t ok = 0;
            const uint64_t* r = raw(kByLevels, {l.ch, m, w, reinterpret_cast<uint64_t>(&ok)});
            uint32_t k = 0;
            if (r && uint32_t(ok) && ptrOk(r[0]) && rd(r[0], k)) v.push_back({m, w, k});
        }
    if (!v.empty()) { cached = v; cachedFor = l.ch; }
    return v;
}

const char* busy(const Ped& me) {
    if (yes(raw(kSwitching, {})) || yes(raw(kCharSwitching, {}))) return "a switch is already going on";
    if (yes(raw(kCutscene, {})) || yes(raw(kFadedOut, {}))) return "not during a cutscene";
    for (uint64_t s : {1, 2, 3}) if (yes(raw(kGpsRoute, {s}))) return "not during a mission";
    if (game::vehicle().valid()) return "get out of the vehicle first";
    (void)me;
    return nullptr;
}

// A teleport switch to where you stand: the game rebuilds the character (worldsmith's switch_here).
const char* switchHere() {
    const Ped me = game::me();
    if (const char* why = busy(me)) return why;
    const Vector3 at = game::coords(me);
    uint64_t pos[2] = {};
    memcpy(pos, &at, 12);
    const uint64_t* mr = raw(kModel, {me.a, me.b});
    if (!mr) return "the switch did not start";
    const uint64_t model = mr[0];
    const bool indoor = !yes(raw(kOutside, {pos[0], pos[1]}));
    alignas(16) uint64_t p[8] = {pos[0], pos[1], pos[0], pos[1], model, 0, uint64_t(kNoHeading) | (uint64_t(indoor) << 32), 0};
    if (!raw(kTeleportSwitch, {reinterpret_cast<uint64_t>(p)}) || !yes(raw(kSwitching, {}))) return "the switch did not start";
    const double t0 = util::now();
    for (;;) {
        WAIT(100);
        const bool on = yes(raw(kSwitching, {}));
        const uint64_t* st = raw(kSwitchState, {});
        const int stage = st ? int(st[0]) : -1;
        if (!on || stage == 7 || util::now() - t0 >= 30) {
            if (on) raw(kStopSwitch, {});
            util::log("body: switch ended at stage %d after %.1f s", stage, util::now() - t0);
            return nullptr;
        }
    }
}

// The writes, under SEH (no C++ objects here). redressAt: an existing redress entry to re-arm; appendAt: a new one.
bool poke(uint64_t s, Shape sh, uint64_t redressAt, uint64_t appendAt, uint64_t list, uint32_t count) {
    __try {
        *reinterpret_cast<uint32_t*>(s + 0xC) = sh.kind;
        *reinterpret_cast<uint32_t*>(s + 0x10) = sh.weight;
        *reinterpret_cast<uint32_t*>(s + 0x1C) = sh.muscle;
        if (redressAt) *reinterpret_cast<uint32_t*>(redressAt) = 0;
        else {
            *reinterpret_cast<uint64_t*>(appendAt) = uint64_t(kRedress) << 32;
            *reinterpret_cast<uint32_t*>(list + 0x10) = count + 1;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int writeShape(const Lead& l, Shape sh, bool* held) {
    *held = false;
    int n = 0;
    for (uint64_t o : objects(l)) {
        uint64_t s, list, arr;
        if (!state(o, l, &s, &list, &arr)) continue;
        uint32_t h = 0, cap = 0, count = 0;
        if (rd(o + 0x58, h) && h) *held = true;
        if (!rd(arr + 8, cap) || !rd(list + 0x10, count)) continue;
        auto item = [&](uint32_t i) { return arr + 0x28 + 8ull * i; };
        int have = -1;
        for (uint32_t i = 0; i < count; ++i) { uint32_t kind = 0; if (rd(item(i) + 4, kind) && kind == kRedress) { have = int(i); break; } }
        if (have < 0 && count >= cap) continue;
        if (poke(s, sh, have >= 0 ? item(uint32_t(have)) : 0, have >= 0 ? 0 : item(count), list, count)) ++n;
    }
    return n;
}

// ---- menu state ----
int g_weight = 0, g_muscle = 0, g_kind = 0;
bool g_read = false;
uint32_t g_readFor = 0;
bool g_haveOrig[2] = {false, false};
Shape g_orig[2];

int leadIndex(const Lead* l) { return l == &kLeads[0] ? 0 : 1; }

void readJob() {
    const Lead* l = lead();
    if (!l) return util::notify("Play as Jason or Lucia first");
    auto objs = objects(*l);
    uint64_t s, li, ar;
    Shape sh;
    if (objs.empty() || !state(objs[0], *l, &s, &li, &ar) || !shapeAt(s, &sh)) return util::notify("Body state not found: try again in a moment");
    const int i = leadIndex(l);
    if (!g_haveOrig[i]) { g_haveOrig[i] = true; g_orig[i] = sh; }
    g_weight = int(sh.weight); g_muscle = int(sh.muscle); g_kind = int(sh.kind);
    g_read = true;
    g_readFor = l->ch;
    grid(*l);
    util::notify("Body read: weight %d, muscle %d, type %d", g_weight, g_muscle, g_kind);
}

void applyJob(Shape sh) {
    const Lead* l = lead();
    if (!l) return util::notify("Play as Jason or Lucia first");
    const int i = leadIndex(l);
    if (!g_haveOrig[i]) {
        auto objs = objects(*l);
        uint64_t s, li, ar;
        Shape cur;
        if (!objs.empty() && state(objs[0], *l, &s, &li, &ar) && shapeAt(s, &cur)) { g_haveOrig[i] = true; g_orig[i] = cur; }
    }
    bool held = false;
    const int n = writeShape(*l, sh, &held);
    util::log("body: %08X set type %u weight %u muscle %u in %d copies (held %d)", l->ch, sh.kind, sh.weight, sh.muscle, n, held ? 1 : 0);
    if (!n) return util::notify("Body state busy: try again");
    if (held) return util::notify("Body set: the game holds it now, it changes after the mission (or the next sleep)");
    if (const char* why = switchHere()) return util::notify("Body set: it changes at the next sleep (%s)", workshop::russian(why).c_str());
    WAIT(500);
    const uint64_t* m = raw(kGetStat, {l->player, 29});
    const uint64_t* w = raw(kGetStat, {l->player, 14});
    util::notify("Body applied: muscle %d%%, weight %d%%", m ? int(m[0]) : -1, w ? int(w[0]) : -1);
}

std::vector<std::string> range(int n) {
    std::vector<std::string> v;
    for (int i = 0; i < n; ++i) v.push_back(std::to_string(i));
    return v;
}
}  // namespace

int buildMenu() {
    int id = ui::create("Body");
    ui::Menu& m = ui::get(id);
    m.info("Save First", "This changes Jason or Lucia's body in your save. Make a copy of your save before you try it.");
    m.action("Read Current Body", "Reads the body of the lead you're playing (a second or two). (worldsmith by worldsmithh)", [] {
        jobs::post("Reading the body", readJob);
    });
    m.list("Weight", &g_weight, range(8), "Body fat, from lean up.", [] {
        if (!g_read || !lead()) return;
        for (const Cell& c : grid(*lead())) if (int(c.m) == g_muscle && int(c.w) == g_weight) g_kind = int(c.k);
    });
    m.list("Muscle", &g_muscle, range(8), "Muscle mass, from slight up.", [] {
        if (!g_read || !lead()) return;
        for (const Cell& c : grid(*lead())) if (int(c.m) == g_muscle && int(c.w) == g_weight) g_kind = int(c.k);
    });
    m.list("Body Type", &g_kind, range(kTypes), "The game's body type (16 is the bodybuilder); picking one sets its weight and muscle.", [] {
        if (!g_read || !lead()) return;
        for (const Cell& c : grid(*lead())) if (int(c.k) == g_kind) { g_muscle = int(c.m); g_weight = int(c.w); break; }
    });
    m.action("Apply Body", "Puts the body above on the lead you're playing; the character is rebuilt on the spot (not in a "
             "vehicle, a cutscene or a mission). (worldsmith by worldsmithh)", [] {
        if (!g_read || !lead() || lead()->ch != g_readFor) return util::notify("Read Current Body first");
        Shape sh;
        sh.kind = uint32_t(g_kind); sh.weight = uint32_t(g_weight); sh.muscle = uint32_t(g_muscle);
        jobs::post("Changing the body", [sh] { applyJob(sh); });
    }).exp();
    m.action("Restore Original Body", "Puts back the body the lead had before the first change this session.", [] {
        const Lead* l = lead();
        if (!l || !g_haveOrig[leadIndex(l)]) return util::notify("Nothing to restore");
        const Shape sh = g_orig[leadIndex(l)];
        g_weight = int(sh.weight); g_muscle = int(sh.muscle); g_kind = int(sh.kind);
        jobs::post("Restoring the body", [sh] { applyJob(sh); });
    });
    for (uint64_t nid : {kByLevels, kTeleportSwitch}) if (!game::nativeOk(nid)) { for (auto& it : m.items) if (it.label == "Apply Body") it.badge = ui::Badge::NA; }
    return id;
}

}  // namespace body
