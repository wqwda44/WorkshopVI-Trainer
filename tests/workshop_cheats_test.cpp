#include "workshop_cheats.hpp"
#include <limits>

int main() {
    using namespace workshop;
    CheatProfile p;
    p.name = "My \"combat\" preset \\ RU";
    p.flags |= God | Invisible | NoReload | VehicleGod;
    p.runSpeed = 1.25f; p.power = 4; p.topSpeed = 40;
    p.impact = 3; p.explosionType = 8; p.explosionSize = 2.5f;
    int slot = 0;
    CheatProfile decoded;
    if (!decodeProfile(encodeProfile(5, p), slot, decoded) || slot != 5 || decoded.name != p.name ||
        decoded.flags != p.flags || decoded.runSpeed != p.runSpeed || decoded.power != 4 || decoded.topSpeed != 40 ||
        decoded.impact != 3 || decoded.explosionType != 8 || decoded.explosionSize != 2.5f) return 1;
    const auto oldName = decoded.name;
    if (decodeProfile("2 broken", slot, decoded) || decoded.name != oldName || slot != 5) return 2;
    if (decodeProfile("0 \"bad\" 0 1 0 0 0 0 1", slot, decoded)) return 3;
    if (decodeProfile("1 \"bad\" 4294967295 1 0 0 0 0 1", slot, decoded)) return 4;
    if (decodeProfile("1 \"bad\" 0 1 99 0 0 0 1", slot, decoded)) return 5;
    if (decodeProfile("1 \"bad\" 0 1 0 0 8 0 1", slot, decoded)) return 6;
    if (decodeProfile(encodeProfile(1, p) + " trailing", slot, decoded)) return 7;
    p.runSpeed = std::numeric_limits<float>::quiet_NaN();
    {
        CheatProfile e; e.name = "extra"; e.set(Bulletproof, true); e.set(SuperStrength, true);
        CheatProfile d;
        if (!decodeProfile(encodeProfile(2, e), slot, d) || d.extra != e.extra || !d.has(SuperStrength)) return 10;
        if (!decodeProfile("3 \"old\" 1 1 0 0 0 0 1", slot, d) || d.extra != 0 || slot != 3) return 11;
        if (decodeProfile("3 \"bad\" 1 1 0 0 0 0 1 4294967295", slot, d)) return 12;
    }
    if (!encodeProfile(1, p).empty()) return 8;
    return 0;
}
