// Workshop Trainer - extras (0.11 - 1.0): shared helpers, and the frame tick, reset and draw of every part.
//
// Everything in the extras files is built on natives from the bundled NativeDB. A row whose native this build doesn't
// have is shown N/A (game::nativeOk). Per-frame work is throttled; nothing on the UI fiber waits. The parts are listed in
// workshop_extras_internal.hpp.
#include "workshop_extras_internal.hpp"
#include "workshop_language.hpp"

namespace extras {
namespace detail {

std::mt19937& rng() {
    static std::mt19937 r{std::random_device{}()};
    return r;
}
float rnd(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng()); }

Vehicle currentVehicle(bool tell) {
    Vehicle v = game::vehicle();
    if (!v.valid() && tell) util::notify("Get in a vehicle first");
    return v;
}

bool driving(const Vehicle& v) { return v.valid() && Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1)) == game::me(); }

bool keptPed(const Ped& p) {
    return p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p);
}

bool keptVehicle(const Vehicle& v) {
    if (!v.valid()) return true;
    if (isMag(v)) return true;
    if (v == game::vehicle() || v == Vehicle(PLAYER::GET_PLAYERS_LAST_VEHICLE())) return true;
    for (int seat = -1; seat < 3; ++seat) {
        const Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
        if (occ.valid() && game::exists(occ) && keptPed(occ)) return true;
    }
    return false;
}

void needs(ui::Menu& m, std::initializer_list<uint64_t> ids) {
    for (uint64_t id : ids)
        if (!game::nativeOk(id)) { m.na(); return; }
}

Vector3 velocityOf(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }

Vector3 camDir() { return game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)); }

const char* const kKeyNames[9] = {"Caps Lock", "Left Shift", "Left Alt", "X", "Z", "E", "B", "Q", "C"};
const int kKeyVk[9] = {VK_CAPITAL, VK_SHIFT, VK_MENU, 'X', 'Z', 'E', 'B', 'Q', 'C'};
std::vector<std::string> keyNames() { return std::vector<std::string>(std::begin(kKeyNames), std::end(kKeyNames)); }

std::string ru(const char* s) { return workshop::russian(s); }

void drawBanner(const std::string& line, uint32_t rgba) {
    const float w = ui::PX(560), h = ui::PY(40);
    ui::rect(0.5f - w * 0.5f, 0.075f, w, h, 0x0A0713C8);
    ui::rect(0.5f - w * 0.5f, 0.075f, w, ui::PY(2), rgba);
    ui::text(line, 0.5f, 0.075f + h * 0.5f, 0.028f, rgba, 1);
}

}  // namespace detail

void tick(double now) {
    const Ped p = game::me();
    if (!game::exists(p)) return;
    detail::pl::tick(now, p);
    detail::veh::tick(now);
    detail::guns::tick(now, p);
    detail::chaos::tick(now);
    detail::chal::tick(now);
}

void draw() {
    if (ui::hidden()) return;
    detail::chal::draw();
    detail::pl::draw();
}

void reset() {
    detail::pl::reset();
    detail::veh::reset();
    detail::guns::reset();
    detail::chaos::reset();
    detail::chal::reset();
}

}  // namespace extras
