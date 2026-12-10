#include "kerosene.h"
#include "workshop_cheats.hpp"
#include <array>

namespace workshop {
namespace {
std::array<CheatProfile, 5> profiles;
std::array<bool, 5> occupied{};
int selected = 0;
std::wstring path() { return util::dataDir() + L"cheat_profiles.txt"; }

CheatProfile capture() {
    CheatProfile p;
    const auto& s = player::state();
    p.set(God, s.god); p.set(Invisible, s.invisible); p.set(PoliceIgnore, s.policeIgnore);
    p.set(EveryoneIgnore, s.everyoneIgnore); p.set(NeverWanted, s.neverWanted);
    p.set(NoRagdoll, s.noRagdoll); p.set(Stamina, s.stamina); p.runSpeed = s.runSpeed;
    weapons::captureCheats(p);
    vehicles::captureCheats(p);
    extras::captureCheats(p);
    wsport::captureCheats(p);
    wsport3::captureCheats(p);
    return p;
}
void apply(const CheatProfile& p) {
    if (!p.valid() || !game::me().valid()) { util::notify("Load story mode first"); return; }
    const auto before = player::state();
    player::State s;
    s.god = p.has(God); s.invisible = p.has(Invisible); s.policeIgnore = p.has(PoliceIgnore);
    s.everyoneIgnore = p.has(EveryoneIgnore); s.neverWanted = p.has(NeverWanted);
    s.noRagdoll = p.has(NoRagdoll); s.stamina = p.has(Stamina); s.runSpeed = p.runSpeed;
    player::state() = s;
    player::applyOffs(before);
    weapons::applyCheats(p);
    vehicles::applyCheats(p);
    extras::applyCheats(p);
    wsport::applyCheats(p);
    wsport3::applyCheats(p);
    util::notify("Cheat preset applied");
}
bool save() {
    std::string output = "# Workshop cheat profiles v1\n";
    for (std::size_t i = 0; i < profiles.size(); ++i)
        if (occupied[i]) output += encodeProfile(int(i + 1), profiles[i]) + '\n';
    if (util::writeFile(path(), output)) return true;
    util::notify("Could not save cheat presets");
    return false;
}
void saveCurrent() {
    if (!game::me().valid()) { util::notify("Load story mode first"); return; }
    const int slot = selected;
    auto snapshot = capture();
    ui::textInput("Name this cheat preset:", occupied[slot] ? profiles[slot].name : util::fmt("Preset %d", slot + 1),
        [slot, snapshot](std::string name) mutable {
            for (auto& ch : name) if (ch == '\r' || ch == '\n') ch = ' ';
            snapshot.name = util::utf8Prefix(util::trim(name), 32);
            if (snapshot.name.empty()) snapshot.name = util::fmt("Preset %d", slot + 1);
            if (!snapshot.valid()) { util::notify("Invalid cheat settings"); return; }
            const auto old = profiles[slot];
            const bool had = occupied[slot];
            profiles[slot] = snapshot; occupied[slot] = true;
            if (!save()) { profiles[slot] = old; occupied[slot] = had; }
            else util::notify("Cheat preset saved");
        });
}
}
int buildCheatMenu() {
    for (const auto& line : util::readLines(path())) {
        int slot = 0; CheatProfile p;
        if (decodeProfile(line, slot, p)) { profiles[slot - 1] = p; occupied[slot - 1] = true; }
    }
    const int menu = ui::create("Cheat Presets");
    ui::get(menu)
        .list("Slot", &selected, {"1", "2", "3", "4", "5"}, "Each slot stores player abilities, weapon effects and vehicle modifiers.")
        .info("Saved Preset", "", [] { return occupied[selected] ? profiles[selected].name : std::string("Empty"); })
        .action("Save Current Cheats...", "Names and replaces the selected slot. Money, inventory, camera and weather are not captured.", saveCurrent)
        .action("Apply Saved Cheats", "Replaces player, weapon and vehicle modifiers with this preset. Does not grant weapons or change money.", [] {
            if (!occupied[selected]) { util::notify("This preset slot is empty"); return; }
            apply(profiles[selected]);
        })
        .action("Combat Preset", "Invincibility, bullet / fire / explosion proof, no fall damage, stagger-proof, fast regen, stamina, infinite ammo, no reload and super strength. Replaces current cheat modifiers.", [] {
            CheatProfile p; p.flags |= God | Stamina | NoRagdoll | InfiniteAmmo | NoReload;
            p.extra = Bulletproof | Fireproof | ExplosionProof | NoFallDamage | StaggerProof | FastRegen | SuperStrength; apply(p);
        })
        .action("Ghost Preset", "Invisibility, ignored by police and NPCs, no wanted level, the law's amnesty and no fall damage. Replaces current cheat modifiers.", [] {
            CheatProfile p; p.flags |= Invisible | PoliceIgnore | EveryoneIgnore | NeverWanted; p.extra = PoliceForgive | NoFallDamage; apply(p);
        })
        .action("Vehicle Mayhem Preset", "Invincible vehicle, automatic repair, x5 engine, +40% top speed, the game's nitrous, infinite fuel, always clean and a seatbelt. Replaces current cheat modifiers.", [] {
            CheatProfile p; p.flags |= VehicleGod | AutoRepair; p.power = 4; p.topSpeed = 40;
            p.extra = GameNitrous | InfiniteFuel | AlwaysCleanCar | Seatbelt; apply(p);
        });
    return menu;
}
}  // namespace workshop
