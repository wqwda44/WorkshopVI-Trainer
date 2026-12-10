#pragma once
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

namespace workshop {
enum Cheat : std::uint32_t {
    God = 1u << 0, Invisible = 1u << 1, PoliceIgnore = 1u << 2,
    EveryoneIgnore = 1u << 3, NeverWanted = 1u << 4, NoRagdoll = 1u << 5,
    Stamina = 1u << 6, InfiniteAmmo = 1u << 7, NoReload = 1u << 8,
    OneHit = 1u << 9, VehicleGod = 1u << 10, AutoRepair = 1u << 11,
    ExplosionSound = 1u << 12
};
// 1.0.0: the toggles added since 0.10 (a second word, so presets saved before 1.0 still load).
enum Extra : std::uint32_t {
    Bulletproof = 1u << 0, Fireproof = 1u << 1, ExplosionProof = 1u << 2, NoFallDamage = 1u << 3, StaggerProof = 1u << 4,
    FastRegen = 1u << 5, InfiniteFocus = 1u << 6, FireAmmo = 1u << 7, PoliceForgive = 1u << 8, InfiniteFuel = 1u << 9,
    GameNitrous = 1u << 10, AlwaysCleanCar = 1u << 11, AutoHeal = 1u << 12, Seatbelt = 1u << 13, SuperJump = 1u << 14,
    AlwaysCleanMe = 1u << 15, WeaponsAnywhere = 1u << 16, SuperStrength = 1u << 17
};
struct CheatProfile {
    std::string name;
    std::uint32_t flags = ExplosionSound;
    float runSpeed = 1;
    int power = 0, topSpeed = 0, impact = 0, explosionType = 0;
    float explosionSize = 1;
    std::uint32_t extra = 0;
    bool has(Cheat flag) const { return (flags & flag) != 0; }
    bool has(Extra flag) const { return (extra & flag) != 0; }
    void set(Extra flag, bool enabled) { if (enabled) extra |= flag; else extra &= ~std::uint32_t(flag); }
    void set(Cheat flag, bool enabled) { if (enabled) flags |= flag; else flags &= ~std::uint32_t(flag); }
    bool valid() const {
        return flags < (1u << 13) && extra < (1u << 18) && name.size() <= 128 && name.find_first_of("\r\n") == std::string::npos &&
            std::isfinite(runSpeed) && runSpeed >= 1 && runSpeed <= 1.5f && power >= 0 && power <= 7 &&
            topSpeed >= 0 && topSpeed <= 100 && impact >= 0 && impact <= 5 && explosionType >= 0 &&
            explosionType <= 80 && std::isfinite(explosionSize) && explosionSize >= 0.1f && explosionSize <= 10;
    }
};
inline std::string encodeProfile(int slot, const CheatProfile& p) {
    if (slot < 1 || slot > 5 || !p.valid()) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << slot << ' ' << std::quoted(p.name) << ' ' << p.flags << ' '
        << p.runSpeed << ' ' << p.power << ' ' << p.topSpeed << ' ' << p.impact << ' '
        << p.explosionType << ' ' << p.explosionSize << ' ' << p.extra;
    return out.str();
}
inline bool decodeProfile(const std::string& line, int& slot, CheatProfile& profile) {
    std::istringstream input(line);
    input.imbue(std::locale::classic());
    int candidateSlot = 0;
    CheatProfile p;
    if (!(input >> candidateSlot >> std::quoted(p.name) >> p.flags >> p.runSpeed >> p.power >> p.topSpeed
          >> p.impact >> p.explosionType >> p.explosionSize) || candidateSlot < 1 || candidateSlot > 5 || !p.valid()) return false;
    input >> std::ws;
    if (!input.eof()) {  // 1.0.0 lines carry the extra word; older ones end here
        if (!(input >> p.extra) || !p.valid()) return false;
        input >> std::ws;
        if (!input.eof()) return false;
    }
    slot = candidateSlot;
    profile = p;
    return true;
}
int buildCheatMenu();
}  // namespace workshop
