// Workshop Trainer - extras for vehicles: Doors, Windows & Lights, Auto Flip, Moon Car, Autopilot, Nitro, Car Jump and
// the Speed Limiter. Lights, hazards, interior light and moon car follow you into the next vehicle and are undone on the
// one you left. Flying Car (1.2.0): hold the lift key and the car takes off, then flies where the camera looks. Silent Siren
// (1.2.0, EXP): the emergency lights flash without the siren sound.
#include "workshop_extras_internal.hpp"

#include <cmath>

namespace extras {
namespace {
using namespace detail;

int g_lights = 0;  // 0 game, 1 off, 2 on
bool g_hazards = false, g_interior = false, g_moonCar = false, g_autoFlip = false;
Vehicle g_lightsVeh{}, g_moonVeh{};
double g_upsideSince = 0, g_nextSlow = 0;

int g_autopilotStyle = 0;  // 0 normal, 1 rushed
float g_autopilotKmh = 80.f;
bool g_autopilotOn = false;

bool g_nitro = false, g_carJump = false;
int g_nitroKey = 0, g_jumpKey = 3;
float g_nitroPower = 25.f;  // m/s gained per second
double g_lastNitro = 0;

float g_speedLimitKmh = 0.f;  // 0: off
Vehicle g_limitedVeh{};

bool g_flyCar = false, g_flyUp = false, g_silentSiren = false;
int g_flyKey = 1;               // Left Shift
float g_flyTop = 60.f;          // m/s
Vehicle g_flyVeh{}, g_sirenVeh{};
double g_lastFly = 0;
constexpr uint64_t kMutedSirens = 0xA8F21F3C1960BF50ull;

void setLights(const Vehicle& v, int mode) {
    if (v.valid() && game::nativeOk(kLights)) VEHICLE::SET_VEHICLE_LIGHTS(v, mode);
}

void setHazards(const Vehicle& v, bool on) {
    if (!v.valid() || !game::nativeOk(kIndicators)) return;
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, FALSE, on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, TRUE, on ? TRUE : FALSE);
}

void setInterior(const Vehicle& v, bool on) {
    if (v.valid() && game::exists(v) && game::nativeOk(kInteriorLight)) VEHICLE::SET_VEHICLE_INTERIORLIGHT(v, on ? TRUE : FALSE);
}

void setMoon(const Vehicle& v, bool on) {
    if (v.valid() && game::exists(v) && game::nativeOk(kVehGravity)) VEHICLE::SET_VEHICLE_GRAVITY(v, on ? FALSE : TRUE);
}

void flipUpright(const Vehicle& v) {
    const Vector3 r = ENTITY::GET_ENTITY_ROTATION(v, 2);
    ENTITY::SET_ENTITY_ROTATION(v, game::vec(0, 0, r.z), 2, TRUE);
}

void followTick(double now) {
    const Vehicle v = game::vehicle();
    if (v != g_lightsVeh) {
        if (g_lightsVeh.valid() && game::exists(g_lightsVeh)) {
            if (g_lights) setLights(g_lightsVeh, 0);
            if (g_hazards) setHazards(g_lightsVeh, false);
            if (g_interior) setInterior(g_lightsVeh, false);
        }
        g_lightsVeh = v;
        if (v.valid()) {
            if (g_lights) setLights(v, g_lights);
            if (g_hazards) setHazards(v, true);
            if (g_interior) setInterior(v, true);
        }
    }
    if (g_moonCar && v != g_moonVeh) {
        setMoon(g_moonVeh, false);
        g_moonVeh = v;
        setMoon(v, true);
    }
    if (!v.valid()) { g_upsideSince = 0; return; }
    if (g_autoFlip && game::nativeOk(kUpsideDown)) {
        const bool stuck = ENTITY::IS_ENTITY_UPSIDEDOWN(v) && ENTITY::GET_ENTITY_SPEED(v) < 2.f;
        if (!stuck) g_upsideSince = 0;
        else if (g_upsideSince == 0) g_upsideSince = now;
        else if (now - g_upsideSince > 1.5) { flipUpright(v); g_upsideSince = 0; }
    }
    if (g_autopilotOn && !driving(v)) g_autopilotOn = false;
}

void stopAutopilot(bool tell) {
    Ped p = game::me();
    Vehicle v = game::vehicle();
    if (game::exists(p) && game::nativeOk(kClearTasks)) {
        TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        if (v.valid() && game::exists(v)) PED::SET_PED_INTO_VEHICLE(p, v, -1);  // clearing tasks can stand you up
    }
    g_autopilotOn = false;
    if (tell) util::notify("Autopilot off");
}

void autopilotToWaypoint() {
    Vehicle v = currentVehicle();
    if (!v.valid()) return;
    if (!driving(v)) return util::notify("Take the driver seat first");
    if (!HUD::IS_WAYPOINT_ACTIVE()) return util::notify("Set a waypoint on the map first");
    const Vector3 to = MAP::_GET_WAYPOINT_COORDS();
    const int style = g_autopilotStyle ? kDriveStyleRushed : kDriveStyleNormal;
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(game::me(), v, to, g_autopilotKmh / 3.6f, 1, Hash(uint32_t(game::modelOf(v))), style, 10.f, 1.f);
    g_autopilotOn = true;
    util::notify("Autopilot: driving to the waypoint");
}

void autopilotWander() {
    Vehicle v = currentVehicle();
    if (!v.valid()) return;
    if (!driving(v)) return util::notify("Take the driver seat first");
    TASK::TASK_VEHICLE_DRIVE_WANDER(game::me(), v, g_autopilotKmh / 3.6f, Hash(g_autopilotStyle ? kDriveStyleRushed : kDriveStyleNormal), FALSE);
    g_autopilotOn = true;
    util::notify("Autopilot: cruising");
}

// Nitro and Car Jump: held / pressed keys while you drive (never while the menu or a text field is open).
void driveKeysTick(double now) {
    const Vehicle v = game::vehicle();
    const double dt = std::min(0.1, now - g_lastNitro);
    g_lastNitro = now;
    if (!v.valid() || !driving(v) || ui::isOpen() || ui::textInputActive()) return;
    if (g_nitro && ui::keyDown(kKeyVk[g_nitroKey])) {
        const float speed = ENTITY::GET_ENTITY_SPEED(v);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, std::min(110.f, speed + g_nitroPower * float(dt)), FALSE);
    }
    if (g_carJump && ui::keyPressed(kKeyVk[g_jumpKey]) && !ENTITY::IS_ENTITY_IN_AIR(v)) {
        const Vector3 vel = velocityOf(v);
        ENTITY::SET_ENTITY_VELOCITY(v, game::vec(vel.x, vel.y, vel.z + 8.f));
    }
}

void speedLimitTick() {
    const Vehicle v = game::vehicle();
    if (v != g_limitedVeh) {
        if (g_limitedVeh.valid() && game::exists(g_limitedVeh)) ENTITY::SET_ENTITY_MAX_SPEED(g_limitedVeh, 500.f);
        g_limitedVeh = Vehicle{};
    }
    if (!v.valid() || g_speedLimitKmh <= 0.f) return;
    ENTITY::SET_ENTITY_MAX_SPEED(v, g_speedLimitKmh / 3.6f);
    g_limitedVeh = v;
}
void setSilent(const Vehicle& v, bool on) {
    if (v.valid() && game::exists(v) && game::nativeOk(kMutedSirens)) VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, on ? TRUE : FALSE);
}

void sirenTick() {
    const Vehicle v = game::vehicle();
    if (v == g_sirenVeh) return;
    setSilent(g_sirenVeh, false);
    g_sirenVeh = v;
    if (g_silentSiren) setSilent(v, true);
}

void landFlying() {
    if (g_flyUp) setMoon(g_flyVeh, g_moonCar && g_flyVeh == g_moonVeh);  // gravity back, unless Moon Car keeps it off
    g_flyUp = false;
}

// Flying Car: the lift key raises the car and switches its gravity off; in the air it keeps its speed and turns toward
// where the camera looks (look up to climb, down to dive). W speeds up, S slows down. Touching down gives gravity back.
void flyTick(double now) {
    const double dt = std::min(0.1, now - g_lastFly);
    g_lastFly = now;
    const Vehicle v = game::vehicle();
    if (!g_flyCar || !v.valid() || !driving(v)) { landFlying(); g_flyVeh = Vehicle{}; return; }
    if (v != g_flyVeh) { landFlying(); g_flyVeh = v; }
    const bool keys = !ui::isOpen() && !ui::textInputActive();
    const bool lift = keys && ui::keyDown(kKeyVk[g_flyKey]);
    if (!lift && !ENTITY::IS_ENTITY_IN_AIR(v)) { landFlying(); return; }
    if (!g_flyUp) { setMoon(v, true); g_flyUp = true; }
    Vector3 vel = velocityOf(v);
    const float speed = std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z);
    float target = speed;
    if (keys && ui::keyDown('W')) target = std::min(g_flyTop, speed + 20.f * float(dt));
    if (keys && ui::keyDown('S')) target = std::max(0.f, speed - 30.f * float(dt));
    const Vector3 d = camDir();
    const float k = std::min(1.f, 2.5f * float(dt));
    vel.x += (d.x * target - vel.x) * k;
    vel.y += (d.y * target - vel.y) * k;
    vel.z += (d.z * target - vel.z) * k;
    if (lift) vel.z = std::min(20.f, vel.z + 16.f * float(dt));
    ENTITY::SET_ENTITY_VELOCITY(v, vel);
    // nose where it's going, wings level
    const float h = std::atan2(-d.x, d.y) * 57.2957795f;
    const float pitch = std::max(-35.f, std::min(35.f, std::asin(std::max(-1.f, std::min(1.f, d.z))) * 57.2957795f));
    const float u = game::rotIsDegrees() ? 1.f : 0.01745329252f;
    ENTITY::SET_ENTITY_ROTATION(v, game::vec(pitch * u, 0.f, h * u), 2, TRUE);
}
}  // namespace

bool flyingCarUp() { return g_flyCar && g_flyUp; }

namespace detail::veh {
void tick(double now) {
    followTick(now);
    if (g_flyCar || g_flyUp) flyTick(now);
    if (g_silentSiren || g_sirenVeh.valid()) sirenTick();
    if (g_nitro || g_carJump) driveKeysTick(now);
    if (g_speedLimitKmh > 0.f || g_limitedVeh.valid()) { if (game::nativeOk(kMaxSpeed)) speedLimitTick(); }
    if (now < g_nextSlow) return;
    g_nextSlow = now + 1.0;
    if (g_moonCar && g_moonVeh.valid()) setMoon(g_moonVeh, true);  // the game may put gravity back
    if (g_lights && g_lightsVeh.valid()) setLights(g_lightsVeh, g_lights);
}

void reset() {
    if (g_lightsVeh.valid() && game::exists(g_lightsVeh)) {
        if (g_lights) setLights(g_lightsVeh, 0);
        if (g_hazards) setHazards(g_lightsVeh, false);
        if (g_interior) setInterior(g_lightsVeh, false);
    }
    g_lights = 0;
    g_hazards = g_interior = false;
    g_lightsVeh = Vehicle{};
    if (g_moonCar) setMoon(g_moonVeh, false);
    g_moonCar = false;
    g_moonVeh = Vehicle{};
    g_autoFlip = false;
    if (g_autopilotOn) stopAutopilot(false);
    g_nitro = g_carJump = false;
    g_speedLimitKmh = 0.f;
    if (g_limitedVeh.valid() && game::exists(g_limitedVeh)) ENTITY::SET_ENTITY_MAX_SPEED(g_limitedVeh, 500.f);
    g_limitedVeh = Vehicle{};
    landFlying();
    g_flyCar = false;
    g_flyVeh = Vehicle{};
    setSilent(g_sirenVeh, false);
    g_silentSiren = false;
    g_sirenVeh = Vehicle{};
}
}  // namespace detail::veh

int buildVehicleExtras() {
    settingsm::keepFloat("x_autopilot_kmh", &g_autopilotKmh, 20.f, 250.f);
    settingsm::keepInt("x_autopilot_style", &g_autopilotStyle, 0, 1);
    settingsm::keepInt("x_nitro_key", &g_nitroKey, 0, 8);
    settingsm::keepInt("x_car_jump_key", &g_jumpKey, 0, 8);
    settingsm::keepFloat("x_nitro_power", &g_nitroPower, 5.f, 80.f);
    settingsm::keepInt("x_fly_key", &g_flyKey, 0, 8);
    settingsm::keepFloat("x_fly_top", &g_flyTop, 20.f, 120.f);
    int id = ui::create("Doors, Lights & Autopilot");
    ui::Menu& m = ui::get(id);
    m.action("Open All Doors", "Opens every door, the bonnet and the boot.", [] {
        Vehicle v = currentVehicle(); if (!v.valid()) return;
        for (int d = 0; d < 6; ++d) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, d, FALSE, FALSE);
    });
    needs(m, {kDoorOpen});
    m.action("Close All Doors", "Shuts every door, the bonnet and the boot.", [] {
        Vehicle v = currentVehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_DOORS_SHUT(v, FALSE);
    });
    needs(m, {kDoorsShut});
    m.action("Open Bonnet", "Opens the bonnet.", [] {
        Vehicle v = currentVehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, 4, FALSE, FALSE);
    });
    needs(m, {kDoorOpen});
    m.action("Open Boot", "Opens the boot.", [] {
        Vehicle v = currentVehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, 5, FALSE, FALSE);
    });
    needs(m, {kDoorOpen});
    m.action("Roll Down Windows", "Rolls every window down.", [] {
        Vehicle v = currentVehicle(); if (v.valid()) VEHICLE::ROLL_DOWN_WINDOWS(v);
    });
    needs(m, {kRollDown});
    m.action("Roll Up Windows", "Rolls every window up.", [] {
        Vehicle v = currentVehicle(); if (!v.valid()) return;
        for (int w = 0; w < 4; ++w) VEHICLE::ROLL_UP_WINDOW(v, w);
    });
    needs(m, {kRollUp});
    m.list("Headlights", &g_lights, {"Game", "Always Off", "Always On"}, "Overrides the headlights of the vehicle you're in.",
           [] { setLights(game::vehicle(), g_lights); });
    needs(m, {kLights});
    m.toggle("Hazard Lights", &g_hazards, "Both indicators flash.", [] { setHazards(game::vehicle(), g_hazards); });
    needs(m, {kIndicators});
    m.toggle("Interior Light", &g_interior, "Turns the cabin light on.", [] { setInterior(game::vehicle(), g_interior); });
    needs(m, {kInteriorLight});
    m.toggle("Auto Flip", &g_autoFlip, "Puts the vehicle back on its wheels when it has been on its roof for 1.5 seconds.");
    needs(m, {kUpsideDown});
    m.toggle("Moon Car", &g_moonCar, "The vehicle you're in ignores gravity: it floats off ramps and bumps.", [] {
        if (g_moonCar) { g_moonVeh = game::vehicle(); setMoon(g_moonVeh, true); }
        else { setMoon(g_moonVeh, false); g_moonVeh = Vehicle{}; }
    });
    needs(m, {kVehGravity});
    m.real("Autopilot Speed", &g_autopilotKmh, 20.f, 250.f, 10.f, "%.0f km/h", "How fast the autopilot drives.");
    m.list("Autopilot Style", &g_autopilotStyle, {"Careful", "Rushed"}, "Careful stops at lights and for traffic; Rushed overtakes and ignores lights.");
    m.action("Drive to Waypoint", "The game drives your vehicle to your map waypoint. Steer or brake to take over, or use Stop Autopilot.",
             autopilotToWaypoint);
    needs(m, {kDriveTo});
    m.action("Cruise Around", "The game drives your vehicle around the city.", autopilotWander);
    needs(m, {kWander});
    m.action("Stop Autopilot", "Hands the wheel back to you.", [] { stopAutopilot(true); });
    needs(m, {kClearTasks});
    m.toggle("Nitro", &g_nitro, "Hold the Nitro key while driving to speed up hard.");
    m.list("Nitro Key", &g_nitroKey, keyNames(), "The key Nitro uses.");
    m.real("Nitro Power", &g_nitroPower, 5.f, 80.f, 5.f, "%.0f", "Speed gained per second while Nitro is held (m/s).");
    m.toggle("Car Jump", &g_carJump, "Press the Car Jump key while driving to hop over traffic.");
    m.list("Car Jump Key", &g_jumpKey, keyNames(), "The key Car Jump uses.");
    m.real("Speed Limiter", &g_speedLimitKmh, 0.f, 300.f, 10.f, "%.0f km/h", "Caps the speed of the vehicle you're in. 0 switches it off.",
           [] { if (g_speedLimitKmh <= 0.f) speedLimitTick(); });
    needs(m, {kMaxSpeed});
    m.toggle("Flying Car", &g_flyCar, "Hold the Lift key while driving and the car takes off. In the air it flies where the camera "
             "looks: look up to climb, down to dive; W speeds up, S slows down. Land to drive again.", [] { if (!g_flyCar) landFlying(); });
    needs(m, {kVehGravity, kVelocity});
    m.list("Lift Key", &g_flyKey, keyNames(), "The key Flying Car uses to take off and climb.");
    m.real("Flying Top Speed", &g_flyTop, 20.f, 120.f, 5.f, "%.0f m/s", "How fast W takes a Flying Car.");
    m.toggle("Silent Siren", &g_silentSiren, "Emergency vehicles: the lights flash, the siren stays quiet. Switch the siren on as "
             "usual; this mutes its sound.", [] {
                 g_sirenVeh = game::vehicle();
                 setSilent(g_sirenVeh, g_silentSiren);
             });
    m.exp();
    needs(m, {kMutedSirens});
    return id;
}

}  // namespace extras
