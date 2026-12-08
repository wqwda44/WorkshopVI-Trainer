#include "kerosene.h"
#include "workshop_loot.hpp"
#include "workshop_language.hpp"

namespace loot {
namespace {
struct Model { const char* name; int category; };
const Model models[] = {
#include "workshop_loot_models.inc"
};
constexpr std::size_t count = sizeof(models) / sizeof(models[0]);
struct Hit { Object object; std::size_t model; double seen; };
std::vector<Hit> hits;
bool enabled = false, categories[3] = {true, true, true}, names = false;
float radius = 80;
std::size_t cursor = 0;
double nextScan = 0;
bool supported() { return getGameVersion() == KEROSENE_GAME_BUILD && game::nativeOk(0xB6C9BC961EBC05DDull); }
const char* categoryName(int c) { return c == 0 ? "Safe (prop)" : c == 1 ? "Drugs (prop)" : "Cash (prop)"; }
}
void reset() { enabled = false; hits.clear(); cursor = 0; nextScan = 0; }
int buildMenu() {
    const int id = ui::create("Loot ESP");
    ui::get(id)
        .info("Model-based Detection", "Marks loaded safe, drug and cash props. A marker does not confirm contents, rewards or interaction. Finds the nearest object of each model.")
        .toggle("Show Loot Props", &enabled, "Incremental local search; no memory scan. First results may take several seconds.", [] {
            hits.clear(); cursor = 0; nextScan = 0;
            if (enabled && !supported()) { enabled = false; util::notify("Loot search unavailable on this build"); }
        });
    if (!supported()) ui::get(id).na();
    ui::get(id)
        .toggle("Safes", &categories[0], "Robbery safe models from the local game catalogue.")
        .toggle("Drug Packages", &categories[1], "Drug bags, bales, packaged products and selected meth containers.")
        .toggle("Cash Props", &categories[2], "Cash piles, bundles, rolls and bags. Decorative props can match too.")
        .real("Loot Distance", &radius, 10, 150, 10, "%.0f m", "Only currently loaded objects can be found.", [] { hits.clear(); cursor = 0; nextScan = 0; })
        .toggle("Loot Model Names", &names, "Show exact model names for checking a detected prop.")
        .info("Detected Props", "Nearest matching objects cached by the incremental search; at most 64 markers.", [] { return std::to_string(hits.size()); })
        .action("Rescan Loot", "Clear cached hits and restart the local search.", [] { hits.clear(); cursor = 0; nextScan = 0; });
    return id;
}
void tick(double now) {
    if (!enabled) return;
    if (!supported()) { reset(); return; }
    const auto me = game::me();
    if (!me.valid() || ENTITY::IS_ENTITY_DEAD(me)) { hits.clear(); return; }
    if (now < nextScan) return;
    nextScan = now + 0.05;
    const auto at = game::coords(me);
    hits.erase(std::remove_if(hits.begin(), hits.end(), [&](const Hit& h) {
        return !categories[models[h.model].category] || now - h.seen > 8 || !game::exists(h.object) ||
               game::dist(at, game::coords(h.object)) > radius;
    }), hits.end());
    // At most two spatial queries per update. The SDK's generated signature is wrong:
    // build 1.0.2.1 reads vector3 at +0, radius +0x10, a 64-bit model key +0x18, flag +0x28.
    for (int attempts = 0, queries = 0; attempts < int(count) && queries < 2; ++attempts) {
        const auto index = cursor;
        cursor = (cursor + 1) % count;
        if (!categories[models[index].category]) continue;
        ++queries;
        const auto key = util::modelKey(models[index].name);
        const auto object = vh::invoke<Object>(0xB6C9BC961EBC05DDull, at, radius, key, FALSE, FALSE, FALSE);
        if (!object.valid() || !game::exists(object) || ENTITY::IS_ENTITY_A_PED(object) || ENTITY::IS_ENTITY_A_VEHICLE(object) ||
            game::modelOf(object) != key || game::dist(at, game::coords(object)) > radius) continue;
        auto found = std::find_if(hits.begin(), hits.end(), [&](const Hit& h) { return h.object == object; });
        if (found != hits.end()) { found->model = index; found->seen = now; }
        else if (hits.size() < 64) hits.push_back({object, index, now});
    }
}
void draw() {
    if (!enabled || ui::hidden()) return;
    const auto me = game::me();
    if (!me.valid()) return;
    const auto at = game::coords(me);
    for (const auto& h : hits) {
        const auto& model = models[h.model];
        if (!categories[model.category] || !game::exists(h.object)) continue;
        const auto position = game::coords(h.object);
        const auto distance = game::dist(at, position);
        if (distance > radius) continue;
        float x, y;
        if (!GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(position, reinterpret_cast<Any>(&x), reinterpret_cast<Any>(&y))) continue;
        const uint32_t colour = model.category == 0 ? 0xFFE14AFF : model.category == 1 ? 0x4CE06AFF : 0x3EE0F0FF;
        ui::rect(x - ui::PX(3), y - ui::PY(3), ui::PX(6), ui::PY(6), colour);
        const auto text = workshop::russian(categoryName(model.category)) + util::fmt("  %.0f m", distance);
        ui::text(text, x, y - ui::PY(13), ui::PY(13), colour, 1);
        if (names) ui::text(model.name, x, y + ui::PY(14), ui::PY(11), colour, 1);
    }
}
}
