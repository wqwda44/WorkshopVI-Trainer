// Production remote menu and update loop, with deterministic game/native adapters.
#include "kerosene.h"
#include "workshop_remote.hpp"
#include <array>
#include <map>

namespace {
std::vector<ui::Menu> menus;
Entity current, aimed;
std::map<uint64_t, Vector3> positions = {{1, {}}, {2, {0, 20, 0}}, {3, {0, 30, 0}}};
std::map<uint64_t, bool> frozen;
bool occupied = false;
uint64_t nativeId = 0;
std::vector<uint64_t> arguments;
std::array<uint64_t, 16> result{};
int nativeCalls = 0;
Vector3 velocity;
Entity entity(uint64_t id) { Entity e; e.a = id; return e; }
}
extern "C" void nativeInit(uint64_t id) { nativeId = id; arguments.clear(); result.fill(0); }
extern "C" void nativePush64(uint64_t cell) { arguments.push_back(cell); }
extern "C" uint64_t* nativeCall() {
    ++nativeCalls;
    if (nativeId == 0xA03313B33C26950Bull) result[0] = arguments[0] == 2 || arguments[0] == 3;
    if (nativeId == 0x294E68AB82610485ull) frozen[arguments[0]] = arguments[2] != 0;
    if (nativeId == 0x8F49AC9944BF22DDull && occupied) result[0] = 9;
    if (nativeId == 0x91692E90E3664484ull) std::memcpy(&velocity, arguments.data() + 2, sizeof(velocity));
    if (nativeId == 0x61E3F9C208A4F29Dull) current = entity(arguments[2]);
    return result.data();
}
namespace util {
std::string fmt(const char* format, ...) {
    char text[512]; va_list args; va_start(args, format);
    vsnprintf(text, sizeof(text), format, args); va_end(args); return text;
}
void notify(const char*, ...) {}
}
namespace models {
const Model* find(Kind, uint64_t) { return nullptr; }
std::string prettyName(const std::string& value) { return value; }
}
namespace game {
Ped me() { return entity(1); }
Vehicle vehicle() { return current; }
bool exists(const Entity& e) { return positions.count(e.a) != 0; }
Vector3 coords(const Entity& e) { return positions.at(e.a); }
float dist(Vector3 a, Vector3 b) { return std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z); }
uint64_t modelOf(const Entity& e) { return e.a; }
Vehicle recentAimedVehicle(double) { return aimed; }
std::vector<Vehicle> nearbyVehicles(float, int) { return {entity(2), entity(3)}; }
bool nativeOk(uint64_t) { return true; }
Vector3 vec(float x, float y, float z) { return {x, y, z}; }
Vector3 offset(const Entity&, float x, float y, float z) { return {x, y, z}; }
void teleport(const Entity& e, Vector3 p) { positions[e.a] = p; }
}
namespace ui {
int create(const char* title, const char*) { menus.emplace_back(); menus.back().title = title; return int(menus.size() - 1); }
Menu& get(int id) { return menus.at(std::size_t(id)); }
void refresh() {}
Menu& Menu::action(std::string label, std::string desc, std::function<void()> fn) {
    Item item; item.label = label; item.desc = desc; item.fn = fn; items.push_back(item); return *this;
}
Menu& Menu::link(std::string label, int target, std::string desc, std::function<void()> fn) {
    action(label, desc, fn); items.back().target = target; return *this;
}
Menu& Menu::info(std::string label, std::string desc, std::function<std::string()> value) {
    action(label, desc, {}); items.back().value = value; return *this;
}
Menu& Menu::toggle(std::string label, bool* state, std::string desc, std::function<void()> fn) {
    action(label, desc, fn); items.back().b = state; return *this;
}
Menu& Menu::real(std::string label, float* value, float, float, float, const char*, std::string desc, std::function<void()> fn) {
    action(label, desc, fn); items.back().f = value; return *this;
}
Menu& Menu::val(std::function<std::string()> value) { items.back().value = value; return *this; }
}
int main() {
    const int menu = remote::buildMenu();
    auto item = [menu](const char* label) -> ui::Item& {
        for (auto& i : ui::get(menu).items) if (i.label == label) return i;
        throw "missing remote command";
    };
    current = entity(2);
    item("Select Current Vehicle").fn();
    current = {};
    *item("Freeze Selected Vehicle").b = true;
    item("Freeze Selected Vehicle").fn();
    if (!frozen[2]) return 1;
    aimed = entity(3);
    item("Select Aimed Vehicle").fn();
    if (frozen[2]) return 2;  // changing target must release the old vehicle
    *item("Hold Vehicle Ahead").b = true;
    item("Hold Vehicle Ahead").fn();
    remote::tick(1);
    if (!frozen[3] || positions[3].y != 6 || positions[3].z != 1.5f) return 3;
    occupied = true;
    remote::tick(1.1);
    if (frozen[3] || *item("Hold Vehicle Ahead").b) return 4;
    occupied = false;
    *item("Freeze Selected Vehicle").b = true;
    item("Freeze Selected Vehicle").fn();
    remote::reset();
    if (frozen[3]) return 5;
    current = entity(2);
    item("Select Current Vehicle").fn();
    *item("Freeze Selected Vehicle").b = true;
    item("Freeze Selected Vehicle").fn();
    aimed = {};
    item("Select Aimed Vehicle").fn();
    const int calls = nativeCalls;
    item("Remote Repair").fn();
    if (frozen[2] || nativeCalls != calls) return 6;  // failed selection must not act on the old target
    current = entity(3);
    item("Select Current Vehicle").fn();
    current = {};
    *item("Hold Vehicle Ahead").b = true;
    item("Hold Vehicle Ahead").fn();
    positions.erase(3);
    remote::tick(2);
    if (*item("Hold Vehicle Ahead").b) return 7;
    const int idleCalls = nativeCalls;
    remote::tick(3);
    if (nativeCalls != idleCalls) return 8;  // idle remote must do no native work
    current = entity(2);
    item("Select Current Vehicle").fn();
    current = {};
    *item("Freeze Selected Vehicle").b = true;
    item("Freeze Selected Vehicle").fn();
    positions[2] = {0, 250, 0};
    remote::tick(4);
    if (frozen[2] || *item("Freeze Selected Vehicle").b) return 9;
    positions[2] = {0, 20, 0};
    current = entity(2);
    item("Select Current Vehicle").fn();
    current = {};
    *item("Hold Vehicle Ahead").b = true;
    item("Hold Vehicle Ahead").fn();
    item("Launch Vehicle Up").fn();
    if (frozen[2] || velocity.z != 20 || *item("Hold Vehicle Ahead").b) return 10;
    item("Throw Vehicle Forward").fn();
    if (velocity.y != 20 || velocity.z != 3) return 11;
    occupied = true;
    item("Enter Empty Driver Seat").fn();
    if (current.valid()) return 12;
    occupied = false;
    item("Enter Empty Driver Seat").fn();
    if (current.a != 2) return 13;
    const int area = item("Area Vehicle Actions").target;
    auto areaItem = [area](const char* label) -> ui::Item& {
        for (auto& i : ui::get(area).items) if (i.label == label) return i;
        throw "missing area command";
    };
    const int ownCalls = nativeCalls;
    areaItem("Stop Nearby Vehicles").fn();
    if (nativeCalls != ownCalls) return 14; // current car and stale car excluded
    current = {};
    velocity = {5, 5, 5};
    areaItem("Stop Nearby Vehicles").fn();
    if (nativeCalls != ownCalls + 2 || velocity.x || velocity.y || velocity.z) return 15;
    positions[2] = {0, 90, 0};
    const int outsideCalls = nativeCalls;
    areaItem("Repair Nearby Vehicles").fn();
    if (nativeCalls != outsideCalls) return 16; // out of radius
    positions[2] = {0, 20, 0};
    areaItem("Repair Nearby Vehicles").fn();
    if (nativeCalls != outsideCalls + 13) return 17; // full repair and 8 tyres
    return 0;
}
