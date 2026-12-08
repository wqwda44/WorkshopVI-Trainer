#include "core.h"
#include "workshop_language.hpp"
#include "workshop_navigation.hpp"
#include <iomanip>
#include <sstream>

namespace navigation {
namespace {
struct Saved { std::string menu, label; };
std::vector<Saved> favorites;
std::string query;
int searchMenu = -1, favoritesMenu = -1;

std::wstring path() { return util::dataDir() + L"favorites.txt"; }
bool save() {
    std::ostringstream text;
    for (const auto& entry : favorites) text << std::quoted(entry.menu) << ' ' << std::quoted(entry.label) << '\n';
    if (util::writeFile(path(), text.str())) return true;
    util::notify("Could not save favorites");
    return false;
}
bool command(const ui::Item& item) { return item.type != ui::Type::Info && item.badge != ui::Badge::NA; }
void search() {
    ui::textInput("Find a command in Russian or English:", query, [](const std::string& text) {
        query = util::utf8Prefix(util::trim(text), 64);
        if (ui::currentMenu() == searchMenu) ui::refresh();
        else ui::push(searchMenu);
    });
}
int findMenu(const std::string& title) {
    for (int id = 0; id < ui::menuCount(); ++id)
        if (id != searchMenu && id != favoritesMenu && !ui::get(id).rebuild && ui::get(id).title == title) return id;
    return -1;
}
}

bool isFavorite(int menu, const std::string& label) {
    if (favorites.empty() || menu < 0 || menu >= ui::menuCount()) return false;
    const auto& originalMenu = ui::get(menu);
    if (originalMenu.rebuild) {
        if (menu != searchMenu && menu != favoritesMenu) return false;
        const auto item = std::find_if(originalMenu.items.begin(), originalMenu.items.end(), [&](const ui::Item& i) { return i.label == label; });
        return item != originalMenu.items.end() && item->originMenu >= 0 && isFavorite(item->originMenu, item->originLabel);
    }
    return std::any_of(favorites.begin(), favorites.end(), [&](const Saved& s) { return s.menu == originalMenu.title && s.label == label; });
}

void toggleFavorite(int menu, const std::string& label) {
    if (menu < 0 || menu >= ui::menuCount()) return;
    const auto& originalMenu = ui::get(menu);
    const auto found = std::find_if(originalMenu.items.begin(), originalMenu.items.end(), [&](const ui::Item& i) { return i.label == label; });
    if (found == originalMenu.items.end()) return;
    if (found->originMenu >= 0) { toggleFavorite(found->originMenu, found->originLabel); return; }
    if (originalMenu.rebuild || !command(*found)) {
        util::notify("Pin a command or catalogue link, not an individual model"); return;
    }
    const auto old = favorites;
    const auto existing = std::find_if(favorites.begin(), favorites.end(), [&](const Saved& s) {
        return s.menu == originalMenu.title && s.label == label;
    });
    const bool removing = existing != favorites.end();
    if (removing) favorites.erase(existing);
    else {
        if (favorites.size() >= 32) { util::notify("Favorites is full (32 commands)"); return; }
        favorites.push_back({originalMenu.title, label});
    }
    if (!save()) favorites = old;
    else util::notify(removing ? "Removed from favorites" : "Added to favorites");
    if (ui::currentMenu() == favoritesMenu) ui::refresh();
}

int buildMenu() {
    searchMenu = ui::create("Find Commands");
    favoritesMenu = ui::create("Favorites");
    favorites.clear();
    for (const auto& line : util::readLines(path())) {
        Saved s;
        std::istringstream input(line);
        if (favorites.size() < 32 && input >> std::quoted(s.menu) >> std::quoted(s.label) &&
            s.menu.size() <= 256 && s.label.size() <= 256) favorites.push_back(s);
    }
    ui::get(searchMenu).rebuild = [](ui::Menu& m) {
        m.action("Search Commands...", "Searches command names, descriptions and sections in either language.", search);
        if (query.empty()) return;
        struct Hit { int menu; std::string label; int score; };
        std::vector<Hit> hits;
        for (int id = 1; id < ui::menuCount(); ++id) {
            const auto& source = ui::get(id);
            if (id == searchMenu || id == favoritesMenu || source.rebuild) continue;
            for (const auto& item : source.items) {
                if (!command(item)) continue;
                const auto translatedLabel = workshop::translateRussian(item.label);
                const auto title = source.title + " " + workshop::translateRussian(source.title);
                if (!matches(query, item.label + " " + translatedLabel + " " + item.desc + " " +
                             workshop::translateRussian(item.desc) + " " + title)) continue;
                const int score = matches(query, item.label + " " + translatedLabel) ? 0 : 1;
                hits.push_back({id, item.label, score});
            }
        }
        std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.score < b.score; });
        for (std::size_t i = 0; i < std::min<std::size_t>(hits.size(), 80); ++i) {
            const auto hit = hits[i];
            const auto& source = ui::get(hit.menu);
            m.action(hit.label, workshop::russian(source.title) + " · " + workshop::russian("Opens the section and highlights this command."),
                     [hit] { ui::focusCommand(hit.menu, hit.label); });
            m.items.back().originMenu = hit.menu;
            m.items.back().originLabel = hit.label;
            m.val([id = hit.menu] { return workshop::russian(ui::get(id).title); });
        }
        m.info("Search Results", "The first 80 matches are shown. Refine the query for more specific results.", [n = hits.size()] { return std::to_string(n); });
    };
    ui::get(favoritesMenu).rebuild = [](ui::Menu& m) {
        m.info("Pin with Tab / Pad X", "Select a command in its section, then press Tab or gamepad X to add or remove it.");
        bool moved = false;
        for (auto& entry : favorites) {
            int id = findMenu(entry.menu);
            auto has = [&](int menu) {
                if (menu < 0) return false;
                for (const auto& item : ui::get(menu).items)
                    if (item.label == entry.label && command(item)) return true;
                return false;
            };
            if (!has(id)) {  // the menu layout changed since it was pinned: look in every section
                id = -1;
                for (int other = 1; other < ui::menuCount() && id < 0; ++other)
                    if (other != searchMenu && other != favoritesMenu && !ui::get(other).rebuild && has(other)) id = other;
                if (id >= 0) { entry.menu = ui::get(id).title; moved = true; }  // remembered under its new section
            }
            if (id < 0) continue;
            for (const auto& item : ui::get(id).items) {
                if (item.label != entry.label || !command(item)) continue;
                auto copy = item;
                copy.originMenu = id; copy.originLabel = item.label;
                copy.desc = workshop::russian(entry.menu) + " · " + workshop::russian(item.desc);
                copy.valueAt = -1;
                m.items.push_back(std::move(copy));
                break;
            }
        }
        if (moved) save();
    };
    ui::get(0)
        .action("Search Commands...", "Type a feature name in Russian or English instead of browsing every section.", search)
        .link("Favorites", favoritesMenu, "Your pinned commands. Add or remove with Tab or gamepad X.");
    return searchMenu;
}
}  // namespace navigation
