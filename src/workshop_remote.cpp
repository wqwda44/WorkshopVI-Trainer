#include "kerosene.h"
#include "workshop_remote.hpp"

namespace remote {
namespace {
Vehicle selected;
std::string selectedName;
bool freeze = false, hold = false, appliedFreeze = false;
float holdDistance = 6;
double nextHold = 0;
float launchSpeed = 20;
float areaRadius = 40;
constexpr float range = 200;

Vehicle target(bool tell = true) {
    if (!selected.valid() || !game::exists(selected) || !game::me().valid() ||
        game::dist(game::coords(selected), game::coords(game::me())) > range) {
        if (tell) util::notify("Select a vehicle within 200 m first");
        return Vehicle{};
    }
    return selected;
}
void release() {
    if (appliedFreeze && game::exists(selected)) ENTITY::FREEZE_ENTITY_POSITION(selected, FALSE);
    appliedFreeze = freeze = hold = false;
}
void applyFreeze() {
    const auto v = target();
    if (!v.valid()) { release(); return; }
    const bool enabled = freeze || hold;
    ENTITY::FREEZE_ENTITY_POSITION(v, enabled ? TRUE : FALSE);
    appliedFreeze = enabled;
}
bool canHold(Vehicle v) {
    if (!v.valid() || game::vehicle().valid()) return false;
    if (!game::nativeOk(0x8832864DA60C0E9Aull)) return false;
    return !VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1).valid() && VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(v) == 0;
}
std::string name(Vehicle v) {
    const auto key = game::modelOf(v);
    const auto* model = models::find(models::VEHICLES, key);
    return model ? models::prettyName(model->name) : util::fmt("0x%016llX", static_cast<unsigned long long>(key));
}
void choose(Vehicle v) {
    release();
    selected = {};
    selectedName.clear();
    if (!game::exists(v) || !ENTITY::IS_ENTITY_A_VEHICLE(v) || !game::me().valid()) {
        util::notify("No vehicle selected"); return;
    }
    if (game::dist(game::coords(v), game::coords(game::me())) > range) {
        util::notify("Select a vehicle within 200 m first"); return;
    }
    selected = v;
    selectedName = name(v);
    util::notify("Selected vehicle: %s", selectedName.c_str());
}
void flip() {
    const auto v = target();
    if (!v.valid()) return;
    const auto r = ENTITY::GET_ENTITY_ROTATION(v, 2);
    ENTITY::SET_ENTITY_ROTATION(v, game::vec(0, 0, r.z), 2, TRUE);
}
void engine(bool on) {
    const auto v = target();
    if (v.valid()) VEHICLE::SET_VEHICLE_ENGINE_ON(v, on ? TRUE : FALSE, TRUE, FALSE);
}
void lock(bool on) {
    const auto v = target();
    if (v.valid()) VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, on ? 2 : 1);
}
void areaAction(bool repair) {
    const auto me = game::me();
    if (!me.valid()) return;
    const auto at = game::coords(me);
    const auto own = game::vehicle();
    int changed = 0;
    for (const auto& v : game::nearbyVehicles(areaRadius, 24)) {
        if (changed >= 24) break;
        if (v == own || !game::exists(v) || game::dist(at, game::coords(v)) > areaRadius) continue;
        if (repair) {
            VEHICLE::SET_VEHICLE_FIXED(v);
            VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1000.f);
            VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 1000.f);
            VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 1000.f);
            VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
            for (int i = 0; i < 8; ++i) VEHICLE::SET_VEHICLE_TYRE_FIXED(v, i);
        } else {
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 0.f, FALSE);
            ENTITY::SET_ENTITY_VELOCITY(v, game::vec(0, 0, 0));
        }
        ++changed;
    }
    util::notify("Vehicles affected: %d", changed);
}

}

int buildMenu() {
    const int menu = ui::create("Vehicle Remote");
    const int nearby = ui::create("Nearby Vehicles");
    const int area = ui::create("Area Vehicle Actions");
    ui::get(area)
        .real("Action Radius", &areaRadius, 10.f, 100.f, 10.f, "%.0f m", "One-shot actions affect up to 24 nearby vehicles, excluding your current vehicle.")
        .action("Stop Nearby Vehicles", "Stop nearby traffic once. Vehicles can move again afterwards.", [] { areaAction(false); })
        .action("Repair Nearby Vehicles", "Repair nearby engines, bodies, tanks and tyres, then wash the vehicles.", [] { areaAction(true); });
    ui::get(nearby).rebuild = [menu](ui::Menu& m) {
        m.action("Refresh Nearby Vehicles", "Scans only when you open or refresh this list.", [] { ui::refresh(); });
        if (!game::me().valid()) return;
        const auto origin = game::coords(game::me());
        struct Row { Vehicle v; float distance; };
        std::vector<Row> rows;
        for (const auto& v : game::nearbyVehicles(100, 48)) rows.push_back({v, game::dist(origin, game::coords(v))});
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.distance < b.distance; });
        for (const auto& row : rows) {
            m.link(name(row.v), menu, "Select this vehicle for remote control.", [v = row.v] { choose(v); })
                .val([distance = row.distance] { return util::fmt("%.0f m", distance); });
        }
    };
    ui::get(menu)
        .info("Selected Vehicle", "Remote actions work within 200 m.", [] { return target(false).valid() ? selectedName : std::string("None"); })
        .action("Select Aimed Vehicle", "Aim at a vehicle, then open this menu within ten seconds.", [] { choose(game::recentAimedVehicle(10)); })
        .action("Select Current Vehicle", "Remembers the vehicle you are sitting in.", [] { choose(game::vehicle()); })
        .link("Area Vehicle Actions", area, "Stop or repair nearby traffic within a chosen radius.")
        .link("Nearby Vehicles", nearby, "Choose from up to 48 nearby vehicles, sorted by distance.")
        .action("Remote Repair", "Repairs and washes the selected vehicle without entering it.", [] {
            const auto v = target(); if (!v.valid()) return;
            VEHICLE::SET_VEHICLE_FIXED(v);
            VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1000.f);
            VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 1000.f);
            VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 1000.f);
            VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
            for (int i = 0; i < 8; ++i) VEHICLE::SET_VEHICLE_TYRE_FIXED(v, i);
        })
        .action("Remote Stop", "Stops the selected vehicle and clears its velocity.", [] {
            const auto v = target(); if (!v.valid()) return;
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 0.f, FALSE);
            ENTITY::SET_ENTITY_VELOCITY(v, game::vec(0, 0, 0));
        })
        .action("Remote Flip Upright", "Puts the selected vehicle back on its wheels.", flip)
        .real("Launch Strength", &launchSpeed, 5.f, 40.f, 5.f, "%.0f m/s", "Velocity added by the launch commands.")
        .action("Launch Vehicle Up", "Releases the hold and throws the selected vehicle upward.", [] {
            const auto v = target(); if (!v.valid()) return;
            release();
            ENTITY::SET_ENTITY_VELOCITY(v, game::vec(0, 0, launchSpeed));
        })
        .action("Throw Vehicle Forward", "Releases the hold and throws the vehicle in the direction your character faces.", [] {
            const auto v = target(); if (!v.valid()) return;
            const auto at = game::coords(game::me());
            const auto ahead = game::offset(game::me(), 0, 1, 0);
            release();
            ENTITY::SET_ENTITY_VELOCITY(v, game::vec((ahead.x - at.x) * launchSpeed, (ahead.y - at.y) * launchSpeed, 3));
        })
        .action("Enter Empty Driver Seat", "Moves you into the selected vehicle only if its driver seat is empty.", [] {
            const auto v = target(); if (!v.valid()) return;
            if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1).valid()) { util::notify("The driver seat is occupied"); return; }
            release();
            PED::SET_PED_INTO_VEHICLE(game::me(), v, -1);
        })
        .action("Remote Engine On", "Starts the selected vehicle's engine.", [] { engine(true); })
        .action("Remote Engine Off", "Stops the selected vehicle's engine.", [] { engine(false); })
        .action("Remote Unlock", "Unlocks the selected vehicle's doors.", [] { lock(false); })
        .action("Remote Lock", "Locks the selected vehicle's doors.", [] { lock(true); })
        .toggle("Freeze Selected Vehicle", &freeze, "Pins the vehicle in place until released or another vehicle is selected.", applyFreeze)
        .toggle("Hold Vehicle Ahead", &hold, "Telekinesis for an empty vehicle while you are on foot. Releases if occupied, lost or too far away.", [] {
            if (hold && !canHold(target())) { hold = false; util::notify("Stand on foot and select an empty vehicle"); }
            nextHold = 0;
            applyFreeze();
        })
        .real("Hold Distance", &holdDistance, 4.f, 15.f, 0.5f, "%.1f m", "Distance in front of your character while holding a vehicle.")
        .action("Release Selected Vehicle", "Releases the hold and any freeze set by this remote.", release);
    if (!game::nativeOk(0x3465D18749B305EBull)) {
        for (auto& item : ui::get(menu).items) if (item.label == "Remote Engine On" || item.label == "Remote Engine Off") item.badge = ui::Badge::NA;
    }
    if (!game::nativeOk(0xF8A2AA2669087595ull)) {
        for (auto& item : ui::get(menu).items) if (item.label == "Remote Lock" || item.label == "Remote Unlock") item.badge = ui::Badge::NA;
    }
    if (!game::nativeOk(0x8832864DA60C0E9Aull)) {
        for (auto& item : ui::get(menu).items) if (item.label == "Hold Vehicle Ahead") item.badge = ui::Badge::NA;
    }
    if (!game::nativeOk(0x61E3F9C208A4F29Dull)) {
        for (auto& item : ui::get(menu).items) if (item.label == "Enter Empty Driver Seat") item.badge = ui::Badge::NA;
    }
    if (!game::nativeOk(0x91692E90E3664484ull)) {
        for (auto& item : ui::get(menu).items)
            if (item.label == "Launch Vehicle Up" || item.label == "Throw Vehicle Forward") item.badge = ui::Badge::NA;
    }
    return menu;
}

void tick(double now) {
    if ((!hold && !freeze && !appliedFreeze) || now < nextHold) return;
    nextHold = now + (hold ? 0.05 : 0.25);
    const auto v = target(false);
    if (!v.valid()) { release(); return; }
    if (!hold) return;
    if (!canHold(v)) {
        hold = false;
        if (!v.valid()) release();
        else applyFreeze();
        util::notify("Vehicle hold released");
        return;
    }
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    appliedFreeze = true;
    ENTITY::SET_ENTITY_VELOCITY(v, game::vec(0, 0, 0));
    game::teleport(v, game::offset(game::me(), 0, holdDistance, 1.5f));
}
void reset() { release(); selected = {}; selectedName.clear(); }
}  // namespace remote
