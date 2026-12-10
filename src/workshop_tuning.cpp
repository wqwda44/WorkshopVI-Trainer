// Workshop Trainer - random part tuning, ported from worldsmith by worldsmithh (GPL-3.0-or-later).
//
// Source: https://github.com/worldsmithh/WorldSmithTrainerVI, commit 71842047586d8cefcdbc9472be070a5c6d844227,
// core/src/spawn.rs (item_defs, model_data_ranges, scan_model_data, appearance, randomize, install_items).
// Credit: "worldsmith by worldsmithh" (NOTICE.md, licenses\WorldSmith-NOTICE.md).
//
// The game's item registry (0x0AB83EB8, pool 0x0AB83EC0) lists every item definition. Which items fit which model
// is in the model data the definitions point into: objects with vtable 0x063E3020 (a model's item list: model hash
// +0x18, count +0x28, item hashes +0x30) and 0x063E2240 / 0x063E21F0 (item -> slot, +8 / +0xC). That memory is
// scanned once, on the worker fiber, a megabyte at a time. Parts are fitted with the mod component's own install
// routine (0x03D1E560), then the car gets a random paint and finish (wsport respray).
#include "kerosene.h"

#include <cstring>
#include <map>
#include <random>
#include <set>

namespace tuning {
namespace {

constexpr uint64_t kRegistry = 0x0AB83EB8, kPool = 0x0AB83EC0, kInstall = 0x03D1E560;
constexpr uint64_t kVtObj = 0x063E3020, kVtE1 = 0x063E2240, kVtE2 = 0x063E21F0;
const uint8_t kInstallSig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x58};
const uint32_t kNoRandomSlots[13] = {0x8C570222, 0xD418625E, 0x57F3C1F7, 0x5F826643, 0xA622A940, 0x6E24E5B7, 0x6BB95519,
                                     0x080C1E2A, 0x00000000, 0x93F5716C, 0xD450D996, 0x975AC445, 0x6387AEDF};

std::mt19937_64 g_rng{std::random_device{}()};
uint64_t base() { return reinterpret_cast<uint64_t>(getGameBase()); }
bool rdRaw(uint64_t at, void* out, size_t n) {
    SIZE_T got = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n;
}
template <class T>
bool rd(uint64_t at, T& v) { return rdRaw(at, &v, sizeof v); }
bool ptrOk(uint64_t p) { return p > 0x10000 && p < 0x00007FFFFFFFFFFFull; }

std::map<uint32_t, uint64_t> g_defs;                              // item hash -> definition
std::map<uint64_t, std::vector<std::pair<uint32_t, uint32_t>>> g_looks;  // model hash -> (item, slot)
int g_state = 0;  // 0 not loaded, 1 loading, 2 ready, -1 failed

void loadDefs() {
    uint64_t reg = 0, offs = 0, pool = 0;
    uint32_t n = 0;
    if (!rd(base() + kRegistry, reg) || !rd(reg + 0x14, n) || !rd(reg + 0x18, offs) || !rd(base() + kPool, pool)) return;
    n = std::min<uint32_t>(n, 200000);
    std::vector<uint32_t> o(n);
    if (!n || !rdRaw(offs, o.data(), n * 4ull)) return;
    for (uint32_t i = 0; i < n; ++i) {
        if (!o[i]) continue;
        const uint64_t d = pool + o[i];
        uint32_t h = 0;
        if (rd(d + 0x20, h)) g_defs.emplace(h, d);
    }
    util::log("tuning: item registry %d items", int(g_defs.size()));
}

std::vector<std::pair<uint64_t, uint64_t>> modelRanges() {
    std::set<uint64_t> bases;
    for (const auto& kv : g_defs) {
        const uint64_t d = kv.second;
        uint32_t n = 0;
        uint64_t l = 0;
        if (!rd(d + 0x2C, n) || !rd(d + 0x30, l)) continue;
        for (uint32_t j = 0; j < std::min<uint32_t>(n, 4); ++j) {
            uint64_t e = 0, v = 0;
            if (!rd(l + 8ull * j, e) || !rd(e + 0x10, v) || !ptrOk(v)) continue;
            MEMORY_BASIC_INFORMATION m;
            if (VirtualQuery(reinterpret_cast<void*>(v), &m, sizeof m)) bases.insert(reinterpret_cast<uint64_t>(m.AllocationBase));
        }
    }
    std::vector<std::pair<uint64_t, uint64_t>> out;
    for (uint64_t ab : bases) {
        uint64_t at = ab;
        MEMORY_BASIC_INFORMATION m;
        while (VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof m) && reinterpret_cast<uint64_t>(m.AllocationBase) == ab)
            at = reinterpret_cast<uint64_t>(m.BaseAddress) + std::max<uint64_t>(m.RegionSize, 0x1000);
        if (at > ab) out.push_back({ab, at});
    }
    return out;
}

// Worker fiber: the registry and the model data scan (a few seconds, once per session).
void loadJob() {
    g_state = 1;
    const double t0 = util::now();
    loadDefs();
    if (g_defs.empty()) { g_state = -1; return util::notify("Tuning data unavailable on this game build"); }
    const uint64_t vo = base() + kVtObj, v1 = base() + kVtE1, v2 = base() + kVtE2;
    std::vector<uint64_t> objs;
    std::map<uint32_t, uint32_t> slotOf;
    std::vector<uint64_t> buf;
    for (const auto& r : modelRanges()) {
        uint64_t at = r.first;
        while (at < r.second) {
            MEMORY_BASIC_INFORMATION m;
            if (!VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof m)) break;
            const uint64_t rb = reinterpret_cast<uint64_t>(m.BaseAddress), size = m.RegionSize;
            if (m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
                for (uint64_t off = 0; off < size; off += 1 << 20) {
                    const size_t len = size_t(std::min<uint64_t>(size - off, 1 << 20)) / 8 * 8;
                    buf.resize(len / 8);
                    if (len && rdRaw(rb + off, buf.data(), len)) {
                        for (size_t k = 0; k < buf.size(); ++k) {
                            const uint64_t q = buf[k], o = rb + off + 8 * k;
                            if (q == vo) objs.push_back(o);
                            else if (q == v1 || q == v2) {
                                uint32_t it = 0, sl = 0;
                                if (rd(o + 8, it) && rd(o + 0xC, sl)) slotOf.emplace(it, sl);
                            }
                        }
                    }
                    WAIT(0);  // keep the game running while scanning
                }
            }
            at = rb + std::max<uint64_t>(size, 0x1000);
        }
    }
    for (uint64_t o : objs) {
        uint64_t mh = 0, p = 0;
        uint32_t n = 0;
        if (!rd(o + 0x18, mh) || !rd(o + 0x28, n) || !rd(o + 0x30, p) || !n || n > 4096 || !ptrOk(p)) continue;
        std::vector<uint32_t> list(n);
        if (!rdRaw(p, list.data(), n * 4ull)) continue;
        auto& dst = g_looks[mh];
        if (!dst.empty()) continue;
        for (uint32_t it : list) { auto s = slotOf.find(it); dst.push_back({it, s == slotOf.end() ? 0u : s->second}); }
    }
    util::log("tuning: appearance %d models, %d catalog entries, %.1f s", int(g_looks.size()), int(slotOf.size()), util::now() - t0);
    g_state = g_looks.empty() ? -1 : 2;
}

bool installOk() {
    uint8_t b[sizeof kInstallSig] = {};
    return rdRaw(base() + kInstall, b, sizeof b) && memcmp(b, kInstallSig, sizeof b) == 0;
}

int installAll(uint64_t comp, const std::vector<uint64_t>& defs) {
    int n = 0;
    __try {
        for (size_t k = 0; k < defs.size(); ++k) {
            reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint32_t, uint32_t)>(base() + kInstall)(comp, defs[k], k + 1 < defs.size() ? 1 : 0, 0);
            ++n;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}

void randomizeJob(bool full) {
    if (!installOk()) return util::notify("Tuning isn't available on this game build");
    if (g_state == 0) loadJob();
    if (g_state != 2) return util::notify("Tuning data unavailable on this game build");
    const Vehicle v = game::vehicle();
    if (!v.valid()) return util::notify("Get in a vehicle first");
    vmods::Info info;
    if (!vmods::inspect(v, &info) || !info.vehicle || !info.compC1E) return util::notify("Tuning isn't available on this game build");
    uint64_t mi = 0, mh = 0;
    if (!rd(info.vehicle + 0x20, mi) || !rd(mi + 0x60, mh)) return util::notify("Unknown vehicle model");
    auto it = g_looks.find(mh);
    if (it == g_looks.end()) return util::notify("No parts listed for this model");
    std::map<uint32_t, std::vector<uint32_t>> bySlot;
    for (const auto& pr : it->second)
        if (std::find(std::begin(kNoRandomSlots), std::end(kNoRandomSlots), pr.second) == std::end(kNoRandomSlots)) bySlot[pr.second].push_back(pr.first);
    std::vector<uint64_t> defs;
    for (const auto& s : bySlot) {
        const size_t r = size_t(g_rng() % (s.second.size() + (full ? 0 : 2)));
        if (r < s.second.size()) {
            auto d = g_defs.find(s.second[r]);
            if (d != g_defs.end()) defs.push_back(d->second);
        }
    }
    const int n = installAll(info.compC1E, defs);
    util::log("tuning: randomize %llx (%016llX) full %d: %d parts over %d slots", (unsigned long long)info.vehicle,
              (unsigned long long)mh, full ? 1 : 0, n, int(bySlot.size()));
    WAIT(300);
    wsport::resprayCurrent(0x38, true);
    wsport::resprayCurrent(0x20, true);
    util::notify("New look: %d parts in %d slots", n, int(bySlot.size()));
}
}  // namespace

void rows(int menu) {
    ui::get(menu)
        .action("Random Look", "A random set of the game's own parts for this model (some slots left stock), plus a new "
                "paint and finish. The first use reads the game's part tables (a few seconds). (worldsmith by worldsmithh)", [] {
            jobs::post("Random look", [] { randomizeJob(false); });
        })
        .action("Random Full Tune", "Every part slot filled with a random part of the game's own, plus a new paint and finish. "
                "(worldsmith by worldsmithh)", [] {
            jobs::post("Random tune", [] { randomizeJob(true); });
        });
    if (!installOk()) {
        ui::get(menu).items[ui::get(menu).items.size() - 1].badge = ui::Badge::NA;
        ui::get(menu).items[ui::get(menu).items.size() - 2].badge = ui::Badge::NA;
    }
}

}  // namespace tuning
