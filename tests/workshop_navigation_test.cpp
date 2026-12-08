#include "core.h"
#include "workshop_language.hpp"
#include "workshop_navigation.hpp"
#include <deque>
#include <sstream>

namespace {
std::deque<ui::Menu> menus;
int current = 0, focusedMenu = -1;
std::string entered, focusedLabel, saved;
bool failSave = false, god = false;
int acted = 0;
}
namespace util {
std::wstring dataDir() { return L"fixture/"; }
std::vector<std::string> readLines(const std::wstring&) {
    std::istringstream input(saved);
    std::vector<std::string> lines;
    for (std::string line; std::getline(input, line);) lines.push_back(line);
    return lines;
}
bool writeFile(const std::wstring&, const std::string& value) { if (failSave) return false; saved = value; return true; }
void notify(const char*, ...) {}
std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(' ');
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(' ') - first + 1);
}
std::string utf8Prefix(const std::string& value, size_t) { return value; }
}
namespace ui {
int create(const char* title, const char*) { menus.emplace_back(); menus.back().title = title; return int(menus.size() - 1); }
Menu& get(int id) { return menus.at(std::size_t(id)); }
int menuCount() { return int(menus.size()); }
int currentMenu() { return current; }
void refresh() { auto& m = get(current); if (m.rebuild) { m.items.clear(); m.rebuild(m); } }
void push(int id) { current = id; refresh(); }
void focusCommand(int id, const std::string& label) { focusedMenu = id; focusedLabel = label; }
void textInput(const std::string&, const std::string&, std::function<void(const std::string&)> done) { done(entered); }
Menu& Menu::action(std::string label, std::string desc, std::function<void()> fn) {
    Item item; item.label = label; item.desc = desc; item.fn = fn; items.push_back(item); return *this;
}
Menu& Menu::link(std::string label, int target, std::string desc, std::function<void()> fn) {
    action(label, desc, fn); items.back().target = target; items.back().type = Type::Link; return *this;
}
Menu& Menu::info(std::string label, std::string desc, std::function<std::string()> value) {
    action(label, desc, {}); items.back().type = Type::Info; items.back().value = value; return *this;
}
Menu& Menu::val(std::function<std::string()> value) { items.back().value = value; return *this; }
}
int main() {
    using namespace navigation;
    if (!matches("РОЗЫСК", "Снять розыск") || !matches("ЁЖ", "ёж") || matches("   ", "God Mode")) return 1;
    if (!matches("god mode", "God Mode protection") || matches("god money", "God Mode protection")) return 2;
    ui::create("Home");
    const int abilities = ui::create("Abilities & Movement");
    ui::get(abilities).action("God Mode", "Invincibility", [] { ++acted; });
    ui::get(abilities).items.back().type = ui::Type::Toggle;
    ui::get(abilities).items.back().b = &god;
    const int dynamic = ui::create("Model catalogue");
    ui::get(dynamic).rebuild = [](ui::Menu&) {};
    ui::get(dynamic).action("God fake model", "Must not be indexed", [] {});
    const int search = buildMenu();
    const int favorites = ui::get(0).items.back().target;
    workshop::language = 1;
    entered = "НЕУЯЗВ";
    const auto searchAction = ui::get(0).items[0].fn;
    searchAction();
    if (current != search || ui::get(search).items.size() != 3 || ui::get(search).items[1].label != "God Mode") return 3;
    ui::get(search).items[1].fn();
    if (focusedMenu != abilities || focusedLabel != "God Mode") return 4;
    toggleFavorite(search, "God Mode");
    if (!isFavorite(abilities, "God Mode")) return 11;
    ui::push(favorites);
    if (ui::get(favorites).items.size() != 2 || ui::get(favorites).items[1].b != &god) return 5;
    ui::get(favorites).items[1].fn();
    if (acted != 1) return 6;
    failSave = true;
    toggleFavorite(favorites, "God Mode");
    if (ui::get(favorites).items.size() != 2) return 7;
    failSave = false;
    toggleFavorite(favorites, "God Mode");
    if (ui::get(favorites).items.size() != 1) return 8;
    if (isFavorite(abilities, "God Mode")) return 12;
    toggleFavorite(dynamic, "God fake model");
    ui::refresh();
    if (ui::get(favorites).items.size() != 1) return 9;
    entered = "god";
    searchAction();
    if (ui::get(search).items.size() != 3) return 10;  // dynamic models stay out of command search
    return 0;
}
