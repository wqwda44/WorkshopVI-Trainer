// Workshop Trainer - owned cars and garages, ported from worldsmith by worldsmithh (GPL-3.0-or-later).
//
// Source: https://github.com/worldsmithh/WorldSmithTrainerVI, commit 71842047586d8cefcdbc9472be070a5c6d844227,
// core/src/garage.rs (items, garages, free_spot, create_item, remove_item, copy_car, make_mine, bring_car, remove_car).
// Credit: "worldsmith by worldsmithh" (NOTICE.md, licenses\WorldSmith-NOTICE.md).
//
// How the game keeps your cars: every owned car is an item in your character's inventory (hash
// vehiclespec_<model>_base_spec_item) sitting in a garage item (garage_01..09: that many spots) under slot
// slotid_vehicle_<spot>; its parts are child items; 0x38 bytes at item +0x50 hold its owner, serial, record key and
// place. Adding and removing items goes through the game's own inventory transactions (the same calls the money
// code uses, signature-checked). Everything here is on the worker fiber (it waits for the game), under SEH.
#include "kerosene.h"
#include "workshop_language.hpp"
#include "workshop_money_transaction.hpp"

#include <array>
#include <cstring>
#include <map>

namespace garage {
namespace {

constexpr uint32_t kReasonAdd = 0xBC9403C8, kReasonRemove = 0x3B8F078A, kStockPreset = 0xA9A65866;
constexpr uint64_t kLocal = 0xAB56E38, kResolve = 0x50AB0D0, kBegin = 0x2EC2410, kInit = 0x2EBA520, kAddOp = 0x15A4F20,
                   kDropOp = 0xBFE920, kSubmit = 0xDAABA0, kRemoveOp = 0x1D82990;
const uint8_t kRemoveSig[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x68, 0x48, 0x8D, 0x44};
constexpr uint64_t kAddRecord = 0xB06B500DCD937238ull, kLinkRecord = 0x2EC787B5B6839B3Aull, kApplyRecord = 0xDE70272384A816A7ull;
constexpr uint64_t kDecorExist = 0xCB9B2320262E3240ull, kDecorGetInt = 0x889D0264BB249D8Dull, kDecorSetInt = 0xAD59F6F01770B280ull;
constexpr uint32_t kSerialDecor = 0x45EEBD7D;

uint32_t joaat(const std::string& s) {
    uint32_t h = 0;
    for (char ch : s) { h += uint8_t(ch); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

uint64_t base() { return reinterpret_cast<uint64_t>(getGameBase()); }
bool rdRaw(uint64_t at, void* out, size_t n) {
    SIZE_T got = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n;
}
template <class T>
bool rd(uint64_t at, T& v) { return rdRaw(at, &v, sizeof v); }

bool supported() {
    static int ok = 0;
    if (ok) return ok > 0;
    ok = -1;
    if (!moneytx::supported()) return false;  // checks the shared transaction routines and the build
    uint8_t b[sizeof kRemoveSig] = {};
    if (!rdRaw(base() + kRemoveOp, b, sizeof b) || memcmp(b, kRemoveSig, sizeof b)) {
        util::log("garage: unsupported bytes at %08llX", (unsigned long long)kRemoveOp);
        return false;
    }
    ok = 1;
    return true;
}

uint64_t inventory() {
    uint64_t local = 0;
    uint32_t handle = 0;
    if (!rd(base() + kLocal, local) || !local || !rd(local + 0x9C, handle) || !handle) return 0;
    uint64_t inv = 0;
    __try { inv = reinterpret_cast<uint64_t (*)(uint32_t)>(base() + kResolve)(handle); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return inv >= 0x10000 ? inv : 0;
}

struct Item { uint64_t ptr = 0, parent = 0; uint32_t hash = 0, slot = 0; };

std::vector<Item> items() {
    const uint64_t inv = inventory();
    uint64_t storage = 0, groups = 0;
    uint32_t count = 0;
    if (!inv || !rd(inv + 0x10, storage) || !storage || !rd(storage + 0x60, count) || count > 4096 || !rd(storage + 0x68, groups) || !groups)
        return {};
    std::vector<Item> out;
    std::array<uint8_t, 400> g{};
    for (uint32_t i = 0; i < count; ++i) {
        if (!rdRaw(groups + uint64_t(i) * 400, g.data(), g.size())) return {};
        for (unsigned k = 0; k < 16; ++k) {
            if (g[k] >= 0x80) continue;
            Item it;
            memcpy(&it.ptr, g.data() + 32 + k * 24, 8);
            uint64_t def = 0;
            if (!it.ptr || !rd(it.ptr + 0x30, it.parent) || !rd(it.ptr + 0x40, it.slot) || !rd(it.ptr + 0x38, def) || !def ||
                !rd(def + 8, it.hash))
                continue;
            out.push_back(it);
            if (out.size() > 20000) return {};
        }
    }
    return out;
}

int spotOf(uint32_t slot) {
    static std::map<uint32_t, int> m;
    if (m.empty()) for (int k = 0; k < 40; ++k) m[joaat("slotid_vehicle_" + std::to_string(k))] = k;
    auto it = m.find(slot);
    return it == m.end() ? -1 : it->second;
}
uint32_t slotFor(int spot) { return joaat("slotid_vehicle_" + std::to_string(spot)); }

struct Garage { uint64_t item = 0; int spots = 0; uint32_t property = 0; };

const Item* byPtr(const std::vector<Item>& all, uint64_t p) {
    for (const Item& i : all) if (i.ptr == p) return &i;
    return nullptr;
}

std::vector<Garage> garages(const std::vector<Item>& all) {
    static std::map<uint32_t, int> sizes;
    if (sizes.empty()) for (int n = 1; n <= 9; ++n) sizes[joaat("garage_0" + std::to_string(n))] = n;
    std::vector<Garage> out;
    for (const Item& i : all) {
        auto s = sizes.find(i.hash);
        if (s == sizes.end()) continue;
        const Item* p = byPtr(all, i.parent);
        const Item* pp = p ? byPtr(all, p->parent) : nullptr;
        if (pp) out.push_back({i.ptr, s->second, pp->hash});
    }
    return out;
}

std::vector<Item> cars(const std::vector<Item>& all) {
    std::vector<Item> out;
    for (const Item& i : all) if (i.hash && spotOf(i.slot) >= 0) out.push_back(i);
    return out;
}

bool freeSpot(const std::vector<Item>& all, Garage* g, int* spot) {
    auto gs = garages(all);
    std::sort(gs.begin(), gs.end(), [](const Garage& a, const Garage& b) { return a.spots < b.spots; });
    for (const Garage& gg : gs) {
        const int from = gg.spots == 1 ? 0 : 1, to = gg.spots == 1 ? 1 : gg.spots;
        for (int k = from; k < to; ++k) {
            bool used = false;
            for (const Item& i : all) if (i.parent == gg.item && spotOf(i.slot) == k) { used = true; break; }
            if (!used) { *g = gg; *spot = k; return true; }
        }
    }
    return false;
}

// Model names: the game names a car item vehiclespec_<model>_base_spec_item.
std::string modelName(uint32_t itemHash, uint64_t* key = nullptr) {
    static std::map<uint32_t, std::pair<std::string, uint64_t>> m;
    if (m.empty())
        for (const models::Model& md : models::list(models::VEHICLES))
            m[joaat("vehiclespec_" + util::lower(md.name) + "_base_spec_item")] = {md.name, md.key};
    auto it = m.find(itemHash);
    if (it == m.end()) return "";
    if (key) *key = it->second.second;
    return it->second.first;
}

// ---- the game's inventory transactions (worldsmith garage.rs create_stack / remove_item) ----
bool createItem(uint64_t parent, uint32_t slot, uint32_t hash, std::string* why) {
    const uint64_t inv = inventory();
    alignas(16) uint64_t guid[2] = {}, zero[2] = {};
    if (!inv || !rdRaw(parent + 0x20, guid, sizeof guid)) { *why = "inventory not ready"; return false; }
    alignas(16) std::array<uint8_t, 0x240> op{};
    uint64_t txn = 0;
    uint8_t ok = 0;
    uint32_t out = 0;
    const uint64_t b = base();
    __try {
        txn = reinterpret_cast<uint64_t (*)(uint64_t, uint32_t, uint8_t, uint64_t)>(b + kBegin)(inv, kReasonAdd, 0, 0);
        if (!txn) { *why = "the game refused to begin"; return false; }
        reinterpret_cast<void (*)(void*, uint32_t, int64_t, const uint64_t*, uint32_t, uint8_t, uint32_t, const uint64_t*, uint64_t, uint8_t)>(b + kInit)(
            op.data(), hash, 1, guid, slot, 0, kReasonAdd, zero, 0, 1);
        ok = reinterpret_cast<uint8_t (*)(uint64_t, void*, uint8_t)>(b + kAddOp)(txn, op.data(), 0);
        reinterpret_cast<void (*)(void*)>(b + kDropOp)(op.data());
        reinterpret_cast<void (*)(uint64_t, uint32_t*, uint64_t*)>(b + kSubmit)(inv, &out, &txn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *why = "the game's inventory code faulted";
        return false;
    }
    if (!ok) *why = "the game refused the item";
    return ok != 0;
}

bool removeItem(uint64_t item, std::string* why) {
    const uint64_t inv = inventory();
    alignas(16) uint64_t key[2] = {};
    int64_t count = 0;
    uint64_t def = 0;
    uint32_t hash = 0;
    if (!inv || !rdRaw(item + 0x20, key, sizeof key) || !rd(item + 0x18, count) || !rd(item + 0x38, def) || !rd(def + 8, hash)) {
        *why = "item unreadable";
        return false;
    }
    alignas(16) uint8_t op[0x40] = {};
    memcpy(op + 0x10, &kReasonRemove, 4);
    memcpy(op + 0x18, &key[0], 8);
    memcpy(op + 0x20, &key[1], 8);
    memcpy(op + 0x28, &count, 8);
    memcpy(op + 0x30, &hash, 4);
    const uint64_t b = base();
    uint8_t ok = 0;
    uint32_t out = 0;
    __try {
        uint64_t txn = reinterpret_cast<uint64_t (*)(uint64_t, uint32_t, uint8_t, uint64_t)>(b + kBegin)(inv, kReasonRemove, 0, 0);
        if (!txn) { *why = "the game refused to begin"; return false; }
        ok = reinterpret_cast<uint8_t (*)(uint64_t, void*, uint8_t)>(b + kRemoveOp)(txn, op, 0);
        reinterpret_cast<void (*)(uint64_t, uint32_t*, uint64_t*)>(b + kSubmit)(inv, &out, &txn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *why = "the game's inventory code faulted";
        return false;
    }
    if (!ok) *why = "the game refused to remove it";
    return ok != 0;
}

uint64_t waitNew(uint64_t parent, uint32_t slot, const std::vector<Item>& before) {
    for (int i = 0; i < 30; ++i) {
        WAIT(100);
        for (const Item& it : items())
            if (it.parent == parent && it.slot == slot && !byPtr(before, it.ptr)) return it.ptr;
    }
    return 0;
}

bool writeBlock(uint64_t root, const uint8_t* block, int mark) {
    __try {
        memcpy(reinterpret_cast<void*>(root + 0x50), block, 0x38);
        if (mark >= 0) *reinterpret_cast<uint8_t*>(root + 0x44) = uint8_t(mark);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- state for the menu ----
struct CarRow { uint64_t ptr; std::string label; };
std::vector<CarRow> g_rows;
int g_pick = 0;
uint64_t g_armedRemove = 0;
double g_armedAt = 0;
std::string g_status = "-";

uint64_t pickedCar() { return g_pick >= 0 && g_pick < int(g_rows.size()) ? g_rows[size_t(g_pick)].ptr : 0; }

void refreshRows() {
    g_rows.clear();
    if (!supported()) return;
    const auto all = items();
    std::map<uint64_t, uint32_t> propertyOf;
    for (const Garage& g : garages(all)) propertyOf[g.item] = g.property;
    for (const Item& c : cars(all)) {
        std::string name = modelName(c.hash);
        name = name.empty() ? util::fmt("%08X", c.hash) : models::prettyName(name);
        auto p = propertyOf.find(c.parent);
        const std::string where = p == propertyOf.end() ? workshop::russian("active / storage")
                                                        : util::fmt("%s %08X · %d", workshop::russian("garage").c_str(), p->second, spotOf(c.slot));
        g_rows.push_back({c.ptr, name + "  (" + where + ")"});
    }
    if (g_pick >= int(g_rows.size())) g_pick = 0;
}

// ---- jobs (worker fiber) ----
void copyJob(uint64_t src) {
    std::string why;
    const auto all = items();
    const Item* car = byPtr(all, src);
    if (!car) return util::notify("Car not found");
    Garage g;
    int spot = 0;
    if (!freeSpot(all, &g, &spot)) return util::notify("No free garage spot");
    const uint32_t slot = slotFor(spot);
    if (!createItem(g.item, slot, car->hash, &why)) return util::notify("Couldn't copy the car: %s", workshop::russian(why).c_str());
    const uint64_t root = waitNew(g.item, slot, all);
    if (!root) return util::notify("The copied car didn't appear in the garage");
    WAIT(500);
    const auto now = items();
    int made = 0;
    for (const Item& part : all) {
        if (part.parent != src) continue;
        bool have = false;
        for (const Item& i : now) if (i.parent == root && i.slot == part.slot) { have = true; break; }
        if (have) continue;
        if (createItem(root, part.slot, part.hash, &why)) ++made;
    }
    uint8_t block[0x38] = {};
    if (!rdRaw(src + 0x50, block, sizeof block)) return util::notify("Source car data unreadable");
    const uint32_t serial = uint32_t(GetTickCount64() * 2654435761ull) | 1;
    memcpy(block + 0x0C, &serial, 4);
    block[0x1C] = 0x30;
    memcpy(block + 0x20, &g.property, 4);
    writeBlock(root, block, -1);
    util::log("garage: copied %llx -> %llx with %d parts to spot %d of %08X", (unsigned long long)src, (unsigned long long)root, made, spot, g.property);
    util::notify("Copied to spot %d of garage %08X", spot, g.property);
}

// A car item and its parts, children first (worldsmith's remove_car).
bool removeTree(uint64_t root, std::string* why) {
    const auto all = items();
    std::vector<uint64_t> order;
    std::function<void(uint64_t)> walk = [&](uint64_t n) {
        for (const Item& c : all) if (c.parent == n) walk(c.ptr);
        order.push_back(n);
    };
    walk(root);
    int n = 0;
    for (uint64_t i : order) {
        if (!removeItem(i, why)) return false;
        ++n;
        WAIT(0);
    }
    util::log("garage: removed %d items of car %llx", n, (unsigned long long)root);
    return true;
}

void removeJob(uint64_t root) {
    std::string why;
    if (!removeTree(root, &why)) return util::notify("Stopped removing: %s", workshop::russian(why).c_str());
    util::notify("Removed from the garage");
}

uint32_t carSerial(const Vehicle& v) {
    if (game::nativeOk(kDecorExist) && vh::invoke<bool>(kDecorExist, v, kSerialDecor)) return uint32_t(vh::invoke<int>(kDecorGetInt, v, kSerialDecor));
    const uint32_t fresh = uint32_t(GetTickCount64() * 2654435761ull) | 1;
    if (game::nativeOk(kDecorSetInt)) vh::invoke<void>(kDecorSetInt, v, kSerialDecor, fresh);
    return fresh;
}

void makeMineJob() {
    const Vehicle v = game::vehicle();
    if (!v.valid()) return util::notify("Get in a vehicle first");
    uint64_t key64 = 0;
    std::string name;
    for (const models::Model& md : models::list(models::VEHICLES))
        if (md.key == game::modelOf(v)) { name = util::lower(md.name); key64 = md.key; break; }
    if (name.empty()) return util::notify("Unknown model: it isn't in vehicles.txt");
    const uint32_t hash = joaat("vehiclespec_" + name + "_base_spec_item");
    const auto all = items();
    uint32_t owner = 0;
    for (const Item& c : cars(all)) {
        uint8_t f = 0;
        if (rd(c.ptr + 0x6D, f) && (f & 0x08) && rd(c.ptr + 0x58, owner) && owner) break;
        owner = 0;
    }
    if (!owner) return util::notify("Take your active car out once first, so the trainer knows who you are");
    Garage g;
    int spot = 0;
    if (!freeSpot(all, &g, &spot)) return util::notify("No free garage spot");
    vtrackers::watch(v, true);
    if (!game::nativeOk(kAddRecord)) return util::notify("Not available on this game build");
    const uint32_t key = uint32_t(vh::invoke<uint64_t>(kAddRecord, v, TRUE));
    if (!key) return util::notify("The game made no record for this car (50 in use?)");
    std::string why;
    const uint32_t slot = slotFor(spot);
    if (!createItem(g.item, slot, hash, &why)) return util::notify("Couldn't add the car: %s", workshop::russian(why).c_str());
    const uint64_t root = waitNew(g.item, slot, all);
    if (!root) return util::notify("The car didn't appear in the garage");
    uint8_t block[0x38] = {};
    memcpy(block + 0x18, &key, 4);
    memcpy(block + 0x08, &owner, 4);
    const uint32_t serial = carSerial(v);
    memcpy(block + 0x0C, &serial, 4);
    memcpy(block + 0x2C, &kStockPreset, 4);
    block[0x30] = 1;
    block[0x1C] = 0x30;
    memcpy(block + 0x20, &g.property, 4);
    writeBlock(root, block, 0);
    util::log("garage: %s is yours: spot %d of %08X, record %08X", name.c_str(), spot, g.property, key);
    util::notify("%s is yours: spot %d of garage %08X", models::prettyName(name).c_str(), spot, g.property);
    (void)key64;
}

void bringJob(uint64_t root) {
    const auto all = items();
    const Item* car = byPtr(all, root);
    if (!car) return util::notify("Car not found");
    uint32_t key = 0;
    if (!rd(root + 0x68, key) || !key) return util::notify("This car has no record yet: take it out of the garage once in game");
    uint64_t model = 0;
    const std::string name = modelName(car->hash, &model);
    if (!model) return util::notify("Unknown model");
    if (!game::loadModel(model, 5000)) return util::notify("Couldn't load the model");
    const Ped me = game::me();
    Vehicle v;
    const bool ok = game::createVehicle(model, game::offset(me, 0.f, 6.f, 0.5f), game::heading(me), &v);
    game::releaseModel(model);
    if (!ok || !v.valid()) return util::notify("The car couldn't be made");
    const bool linked = game::nativeOk(kLinkRecord) && vh::invoke<bool>(kLinkRecord, v, key);
    const bool look = game::nativeOk(kApplyRecord) && vh::invoke<bool>(kApplyRecord, v, key);
    util::log("garage: brought %s record %08X: linked %d, look %d", name.c_str(), key, linked, look);
    util::notify(look ? "%s is here, with its looks" : "%s is here", models::prettyName(name).c_str());
}


// ================= the active car (worldsmith garage.rs make_active / call_car) =================
constexpr uint32_t kPersonalStorage = 0x9D966C16, kOwnedDecor = 0x05C88851;
constexpr uint32_t kJason = 0x072B3FF4, kLucia = 0xD058819F;
constexpr uint64_t kSetBool = 0x64E3C88D01D91B9Full;

struct Snapshot { uint32_t hash = 0; std::vector<std::pair<uint32_t, uint32_t>> parts; uint8_t block[0x38] = {}; uint8_t mark = 0; };

bool snapshotOf(const std::vector<Item>& all, const Item& car, Snapshot* s) {
    s->hash = car.hash;
    for (const Item& i : all) if (i.parent == car.ptr) s->parts.push_back({i.slot, i.hash});
    return rdRaw(car.ptr + 0x50, s->block, sizeof s->block) && rd(car.ptr + 0x44, s->mark);
}

// Put a car back as an item tree: root in parent/slot, its parts, its 0x38-byte block with place (0x1C, 0x20) and mark.
uint64_t rebuildCar(const Snapshot& s, uint64_t parent, uint32_t slot, uint8_t place, uint32_t property, uint8_t mark, std::string* why) {
    const auto before = items();
    if (!createItem(parent, slot, s.hash, why)) return 0;
    const uint64_t root = waitNew(parent, slot, before);
    if (!root) { *why = "the car item did not appear"; return 0; }
    WAIT(500);
    const auto now = items();
    for (const auto& pr : s.parts) {
        bool have = false;
        for (const Item& i : now) if (i.parent == root && i.slot == pr.first) { have = true; break; }
        if (!have && !createItem(root, pr.first, pr.second, why)) return 0;
    }
    uint8_t b[0x38];
    memcpy(b, s.block, sizeof b);
    b[0x1C] = place;
    memcpy(b + 0x20, &property, 4);
    writeBlock(root, b, mark);
    return root;
}

uint32_t character() {
    const uint64_t pi = game::nativeOk(0x26A8372BB81C7A4Full) ? vh::invoke<uint64_t>(0x26A8372BB81C7A4Full) : 0;
    const uint32_t c = game::nativeOk(0x6BB683FC651CCE47ull) ? uint32_t(vh::invoke<uint64_t>(0x6BB683FC651CCE47ull, pi)) : 0;
    return c == kJason || c == kLucia ? c : 0;
}

// The car tied to you in the game's own systems: decorations, ownership flags and the inventory link.
void legitimize(const Vehicle& v, uint64_t item) {
    uint8_t guid[16];
    uint32_t serial = 0, d60 = 0, d64 = 0, d78 = 0, flags = 0;
    if (!rdRaw(item + 0x20, guid, 16) || !rd(item + 0x5C, serial) || !rd(item + 0x60, d60) || !rd(item + 0x64, d64) ||
        !rd(item + 0x78, d78) || !rd(item + 0x6C, flags))
        return;
    vh::invoke<void>(kDecorSetInt, v, kSerialDecor, serial);
    const std::pair<uint32_t, uint32_t> ints[3] = {{0x7DCDF36D, d60}, {0x46AC052A, d64}, {0x8966D371, d78}};
    for (const auto& pr : ints) if (pr.second) vh::invoke<void>(kDecorSetInt, v, pr.first, pr.second);
    const std::pair<uint32_t, uint32_t> bools[4] = {{32u, kOwnedDecor}, {0x20000u, 0x0C56C4CE}, {0x40000u, 0x50B8B193}, {0x80000u, 0xF15065F5}};
    for (const auto& pr : bools) if (flags & pr.first) vh::invoke<void>(kSetBool, v, pr.second, 1);
    vh::invoke<void>(kSetBool, v, 0x2819DF1Cu, 1);
    vh::invoke<void>(kSetBool, v, 0xEFBEAB71u, 0);
    vh::invoke<void>(0x61DEA2C9752A9062ull, v, 0);
    vh::invoke<void>(0x12C6863A44A5C057ull, v, 1);
    const Ped me = game::me();
    const uint64_t inv = vh::invoke<uint64_t>(0x5C09919CEC2DCB5Dull, me);
    uint64_t lo, hi;
    memcpy(&lo, guid, 8);
    memcpy(&hi, guid + 8, 8);
    alignas(16) uint32_t words[4] = {uint32_t(lo >> 32), uint32_t(lo), uint32_t(hi >> 32), uint32_t(hi)};
    vh::invoke<void>(0x9B10D2F10DC7C11Eull, inv, v, reinterpret_cast<uint64_t>(words));
}

void attachMarker(uint32_t owner, const Vehicle& v) {
    const uint32_t m = owner == kJason ? 0x0D37D8C8u : owner == kLucia ? 0xD283E361u : 0;
    if (!m) return;
    vh::invoke<void>(0x65F45909812A5248ull, m, v);
    for (uint64_t f : {9, 7, 8}) vh::invoke<void>(0xC663AE0D5D968A80ull, m, f);
    vh::invoke<void>(0x480014E54CD33903ull, m, 1);
}

// The old active car still in the world goes away (you're moved into `keep` first if you sit in it).
int sendAway(uint32_t serial, const Vehicle& keep) {
    int n = 0;
    for (Vehicle v : game::nearbyVehicles(5000.f, 256)) {
        if (v == keep || !game::exists(v)) continue;
        if (!vh::invoke<bool>(kDecorExist, v, kSerialDecor) || uint32_t(vh::invoke<int>(kDecorGetInt, v, kSerialDecor)) != serial) continue;
        if (game::vehicle() == v && keep.valid()) { PED::SET_PED_INTO_VEHICLE(game::me(), keep, -1); WAIT(300); }
        if (game::deleteEntity(v)) ++n;
    }
    return n;
}

const Item* activeCar(const std::vector<Item>& all, uint64_t storage, uint32_t owner) {
    for (const Item& c : cars(all)) {
        uint32_t o = 0;
        if (c.parent == storage && rd(c.ptr + 0x58, o) && o == owner) return &c;
    }
    return nullptr;
}

uint32_t storageSlot(const std::vector<Item>& all, uint64_t storage, uint32_t owner) {
    const int pref = owner == kLucia ? 2 : 1;
    auto used = [&](int k) { for (const Item& i : all) if (i.parent == storage && i.slot == slotFor(k)) return true; return false; };
    if (!used(pref)) return slotFor(pref);
    for (int k = 0; k < 40; ++k) if (!used(k)) return slotFor(k);
    return 0;
}

void makeActiveJob() {
    const Vehicle v = game::vehicle();
    if (!v.valid()) return util::notify("Get in a vehicle first");
    std::string name;
    for (const models::Model& md : models::list(models::VEHICLES)) if (md.key == game::modelOf(v)) { name = util::lower(md.name); break; }
    if (name.empty()) return util::notify("Unknown model: it isn't in vehicles.txt");
    const uint32_t hash = joaat("vehiclespec_" + name + "_base_spec_item");
    const auto all = items();
    const uint32_t owner = character();
    if (!owner) return util::notify("Play as Jason or Lucia first");
    const Item* storage = nullptr;
    for (const Item& i : all) if (i.hash == kPersonalStorage) { storage = &i; break; }
    if (!storage) return util::notify("No personal storage found");
    const Item* old = activeCar(all, storage->ptr, owner);
    const uint32_t serial = carSerial(v);
    std::string why;
    uint64_t parent = storage->ptr;
    uint32_t slot = 0, oldSerial = 0;
    bool parked = false;
    if (old) {
        Snapshot so;
        if (!snapshotOf(all, *old, &so)) return util::notify("Your active car is unreadable");
        so.block[0x1D] &= uint8_t(~0x08);
        memcpy(&oldSerial, so.block + 0x0C, 4);
        if (oldSerial == serial) return util::notify("This is already your active car");
        Garage g;
        int spot = 0;
        if (!freeSpot(all, &g, &spot)) return util::notify("No free garage spot for the old active car");
        parent = old->parent;
        slot = old->slot;
        if (!removeTree(old->ptr, &why)) return util::notify("Couldn't move the old car: %s", workshop::russian(why).c_str());
        if (!rebuildCar(so, g.item, slotFor(spot), 0x30, g.property, 0, &why)) return util::notify("Couldn't park the old car: %s", workshop::russian(why).c_str());
        parked = true;
    } else {
        slot = storageSlot(all, storage->ptr, owner);
        if (!slot) return util::notify("Personal storage is full");
    }
    vtrackers::watch(v, true);
    const uint32_t key = uint32_t(vh::invoke<uint64_t>(kAddRecord, v, TRUE));
    if (!key) return util::notify("The game made no record for this car (50 in use?)");
    Snapshot sn;
    sn.hash = hash;
    sn.mark = 1;
    memcpy(sn.block + 0x08, &owner, 4);
    memcpy(sn.block + 0x0C, &serial, 4);
    memcpy(sn.block + 0x18, &key, 4);
    sn.block[0x1D] = 0x08;
    memcpy(sn.block + 0x2C, &kStockPreset, 4);
    sn.block[0x30] = 1;
    const uint64_t item = rebuildCar(sn, parent, slot, 0x30, 0, 1, &why);
    if (!item) return util::notify("Couldn't make it your active car: %s", workshop::russian(why).c_str());
    legitimize(v, item);
    attachMarker(owner, v);
    const int gone = oldSerial ? sendAway(oldSerial, v) : 0;
    util::log("garage: %s is the active car (record %08X), %d old sent away, old parked %d", name.c_str(), key, gone, parked ? 1 : 0);
    util::notify(parked ? "%s is your active car; the old one is in the garage" : "%s is your active car", models::prettyName(name).c_str());
}

void callActiveJob(uint64_t root) {
    const auto all = items();
    const Item* car = byPtr(all, root);
    if (!car) return util::notify("Car not found");
    const uint32_t owner = character();
    if (!owner) return util::notify("Play as Jason or Lucia first");
    const Item* storage = nullptr;
    for (const Item& i : all) if (i.hash == kPersonalStorage) { storage = &i; break; }
    if (!storage) return util::notify("No personal storage found");
    if (car->parent == storage->ptr) return util::notify("That's an active car already");
    uint32_t key = 0;
    if (!rd(root + 0x68, key) || !key) return util::notify("This car has no record yet: take it out of the garage once in game");
    Snapshot sn;
    if (!snapshotOf(all, *car, &sn)) return util::notify("Car unreadable");
    const Item carCopy = *car;
    const Item* oldp = activeCar(all, storage->ptr, owner);
    const bool haveOld = oldp != nullptr;
    const Item old = haveOld ? *oldp : Item{};
    const uint64_t storagePtr = storage->ptr;
    const Ped me = game::me();
    const Vector3 at = game::offset(me, 0.f, 5.f, 0.f);
    const float headingDeg = game::heading(me) * 57.29578f;
    std::string why;
    Vehicle v;
    if (!vspawn::vehicleFromRecord(key, at, headingDeg, &v, &why)) return util::notify("The game made no car from the record: %s", workshop::russian(why).c_str());
    memcpy(sn.block + 0x08, &owner, 4);
    sn.block[0x1D] |= 0x08;
    uint32_t garageProp = 0;
    memcpy(&garageProp, sn.block + 0x20, 4);
    if (!removeTree(root, &why)) return util::notify("Couldn't take it out of the garage: %s", workshop::russian(why).c_str());
    int gone = 0;
    uint64_t item = 0;
    if (haveOld) {
        Snapshot so;
        if (!snapshotOf(all, old, &so)) return util::notify("Your active car is unreadable");
        so.block[0x1D] &= uint8_t(~0x08);
        uint32_t oldSerial = 0;
        memcpy(&oldSerial, so.block + 0x0C, 4);
        if (!removeTree(old.ptr, &why)) return util::notify("Couldn't move the old car: %s", workshop::russian(why).c_str());
        if (!rebuildCar(so, carCopy.parent, carCopy.slot, 0x30, garageProp, 0, &why)) return util::notify("Couldn't park the old car: %s", workshop::russian(why).c_str());
        item = rebuildCar(sn, old.parent, old.slot, 0x30, 0, 1, &why);
        if (item) { legitimize(v, item); gone = sendAway(oldSerial, v); }
    } else {
        const uint32_t slot = storageSlot(items(), storagePtr, owner);
        if (!slot) return util::notify("Personal storage is full");
        item = rebuildCar(sn, storagePtr, slot, 0x30, 0, 1, &why);
        if (item) legitimize(v, item);
    }
    if (!item) return util::notify("Couldn't make it your active car: %s", workshop::russian(why).c_str());
    attachMarker(owner, v);
    const std::string name = modelName(carCopy.hash);
    util::log("garage: called %s as the active car (record %08X), %d old sent away", name.c_str(), key, gone);
    util::notify(gone ? "%s is here and is your active car; the old one went back to the garage" : "%s is here and is your active car",
                 models::prettyName(name.empty() ? std::string("car") : name).c_str());
}

bool ready() {
    if (supported()) return true;
    util::notify("Garages aren't available on this game build");
    return false;
}
}  // namespace

int buildMenu() {
    int id = ui::create("My Garage");
    ui::get(id).rebuild = [](ui::Menu& m) {
        refreshRows();
        if (!supported()) {
            m.info("Not Available", "The game's inventory code isn't 1.0.2.1's: garages stay untouched.").na();
            return;
        }
        m.info("Save First", "These change your garage in the game's save. Make a copy of your save before you try them.");
        std::vector<std::string> names;
        for (const CarRow& r : g_rows) names.push_back(r.label);
        if (names.empty()) names.push_back(workshop::russian("No cars found"));
        m.list("Car", &g_pick, names, "Your owned cars: model, then the garage and spot they're in.");
        m.action("Bring This Car", "Makes this car next to you with its saved looks (a copy in the world; the garage keeps it). "
                 "(worldsmith by worldsmithh)", [] {
            const uint64_t c = pickedCar();
            if (!c || !ready()) return;
            jobs::post("Bringing a car", [c] { bringJob(c); });
        });
        m.action("Copy to a Free Spot", "Copies this car, parts and look, into a free spot of one of your garages. "
                 "(worldsmith by worldsmithh)", [] {
            const uint64_t c = pickedCar();
            if (!c || !ready()) return;
            jobs::post("Copying a car", [c] { copyJob(c); ui::refresh(); });
        });
        m.action("Remove From Garage", "Deletes this car from your garage for good. Press twice within 3 seconds to confirm. "
                 "(worldsmith by worldsmithh)", [] {
            const uint64_t c = pickedCar();
            if (!c || !ready()) return;
            if (g_armedRemove != c || util::now() - g_armedAt > 3.0) {
                g_armedRemove = c;
                g_armedAt = util::now();
                return util::notify("Press again to delete this car for good");
            }
            g_armedRemove = 0;
            jobs::post("Removing a car", [c] { removeJob(c); ui::refresh(); });
        });
        m.action("Call as Active Car", "Brings this car out of the garage as your active car (the one the game calls yours); "
                 "your current active car goes back into this one's spot. (worldsmith by worldsmithh)", [] {
            const uint64_t c = pickedCar();
            if (!c || !ready()) return;
            jobs::post("Calling your car", [c] { callActiveJob(c); ui::refresh(); });
        });
        m.action("Make Active Car", "The vehicle you're in becomes your active car; the old active car is parked in a free "
                 "garage spot. (worldsmith by worldsmithh)", [] {
            if (!ready()) return;
            jobs::post("Making your active car", [] { makeActiveJob(); ui::refresh(); });
        });
        m.action("Make This Vehicle Mine", "The vehicle you're in becomes one of your owned cars, as it looks, in a free garage "
                 "spot. Its tracker comes off. (worldsmith by worldsmithh)", [] {
            if (!ready()) return;
            jobs::post("Making a car yours", [] { makeMineJob(); ui::refresh(); });
        });
        m.action("Refresh List", "Reads your garages again.", [] { ui::refresh(); });
    };
    return id;
}

}  // namespace garage
