// Workshop Trainer - Object Editor (1.3.0, World > Object Editor): spawn any of the game's 11,000+ prop archetypes
// (data/props.txt, by category or by name), place them, move and turn them with keys, freeze them, copy and delete
// them, and save the whole set as a scene to load again later (WorkshopTrainer\scenes\<name>.txt).
//
// Creation is ViceHook's spawnObject (the game's async object create, on the worker fiber) after the model is loaded;
// the object is made a mission entity so the world keeps it, shown, and set down on the ground in front of you.
// Moving and turning use SET_ENTITY_COORDS_NO_OFFSET and SET_ENTITY_ROTATION, which the trainer already uses for
// vehicles; rotations are kept here in degrees and handed to the game in its own units (game::rotIsDegrees).
#include "kerosene.h"
#include "workshop_language.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <iomanip>
#include "workshop_scene.hpp"

namespace objects {
namespace {
namespace scene = workshop::scene;

struct Obj {
    Object e{};
    std::string name;
    uint64_t key = 0;
    Vector3 pos{};
    Vector3 rot{};  // degrees: pitch, roll, yaw
    bool frozen = true;
};

constexpr size_t kMax = 150;
std::vector<Obj> g_objs;
int g_sel = -1;
bool g_edit = false, g_collision = true, g_spawning = false;
bool g_cancelPlacement = false;
float g_step = 0.5f, g_turn = 15.f;
double g_lastEdit = 0;
std::map<std::string, std::vector<std::string>> g_catalog;  // category -> names
std::vector<std::string> g_cats;
std::string g_search;

std::string ru(const char* s) { return workshop::russian(s); }
float unit() { return game::rotIsDegrees() ? 1.f : 0.01745329252f; }
std::wstring scenesDir() { return util::dataDir() + L"scenes\\"; }

void loadCatalog() {
    if (!g_catalog.empty()) return;
    for (const std::string& line : util::readLines(util::dataDir() + L"props.txt")) {
        if (line.empty() || line[0] == '#') continue;
        const size_t bar = line.find('|');
        if (bar == std::string::npos) continue;
        g_catalog[line.substr(0, bar)].push_back(line.substr(bar + 1));
    }
    for (const auto& kv : g_catalog) g_cats.push_back(kv.first);
    // the useful ones first, "Other" last
    std::stable_sort(g_cats.begin(), g_cats.end(), [](const std::string& a, const std::string& b) {
        auto rank = [](const std::string& c) { return c == "Ramps & Racing" ? 0 : c == "Barriers & Cones" ? 1 : c == "Other" ? 3 : 2; };
        return rank(a) < rank(b);
    });
}

bool alive(const Obj& o) { return o.e.valid() && game::exists(o.e); }

void syncPose(Obj& o) {
    if (o.frozen) return;
    o.pos = game::coords(o.e);
    const Vector3 rot = ENTITY::GET_ENTITY_ROTATION(o.e, 2);
    const float u = unit();
    o.rot = game::vec(rot.x / u, rot.y / u, rot.z / u);
}

void apply(Obj& o) {
    if (!alive(o)) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o.e, o.pos, FALSE, FALSE, FALSE, 0.f);
    const float u = unit();
    ENTITY::SET_ENTITY_ROTATION(o.e, game::vec(o.rot.x * u, o.rot.y * u, o.rot.z * u), 2, TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(o.e, o.frozen ? TRUE : FALSE);
    ENTITY::SET_ENTITY_COLLISION(o.e, g_collision ? TRUE : FALSE, TRUE, FALSE);
}

Obj* selected() {
    if (g_sel < 0 || g_sel >= int(g_objs.size())) return nullptr;
    Obj& o = g_objs[size_t(g_sel)];
    if (!alive(o)) return nullptr;
    syncPose(o);
    return &o;
}

void prune() {
    for (size_t i = 0; i < g_objs.size();) {
        if (alive(g_objs[i])) { ++i; continue; }
        g_objs.erase(g_objs.begin() + long(i));
        if (g_sel >= int(i)) --g_sel;
    }
    if (g_sel < 0 && !g_objs.empty()) g_sel = 0;
    if (g_sel >= int(g_objs.size())) g_sel = int(g_objs.size()) - 1;
}

// Worker fiber: one object of `name` at `pos`, turned `rot` (degrees). false (and a log line) if the game won't.
bool make(const std::string& name, Vector3 pos, Vector3 rot, bool frozen, bool ground) {
    if (g_cancelPlacement) return false;
    const uint64_t key = util::modelKey(name);
    if (!game::loadModel(key, 5000)) {
        util::log("objects: %s (0x%016llX) didn't load", name.c_str(), (unsigned long long)key);
        return false;
    }
    Object o{};
    const bool ok = !g_cancelPlacement && spawnObject(key, pos, &o) && o.valid();
    game::releaseModel(key);
    if (g_cancelPlacement) {
        if (ok) game::deleteEntity(o);
        return false;
    }
    if (!ok) {
        util::log("objects: spawnObject %s failed", name.c_str());
        return false;
    }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(o, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(o, TRUE);
    Obj rec;
    rec.e = o;
    rec.name = name;
    rec.key = key;
    rec.pos = pos;
    rec.rot = rot;
    rec.frozen = frozen;
    apply(rec);
    if (ground) {
        OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY(o, FALSE, FALSE);
        rec.pos = game::coords(o);
    }
    g_objs.push_back(rec);
    g_sel = int(g_objs.size()) - 1;
    return true;
}

// Delete All can run on the UI fiber while creation waits for a model or the new object.
void place(const char* label, std::function<void()> job) {
    g_cancelPlacement = false;
    g_spawning = jobs::post(label, [job = std::move(job)] {
        if (!g_cancelPlacement) job();
        g_spawning = false;
    });
}

void spawn(const std::string& name) {
    prune();
    if (g_objs.size() >= kMax) return util::notify("Object limit reached (%d): delete some first", int(kMax));
    if (g_spawning) return util::notify("Still placing the last object");
    const Ped me = game::me();
    Vector3 at = game::offset(game::vehicle().valid() ? Entity(game::vehicle()) : Entity(me), 0.f, 4.f, 0.f);
    float gz = 0;
    if (game::groundZ(at, &gz)) at.z = gz;
    const float yaw = game::heading(me) * (game::rotIsDegrees() ? 1.f : 57.2957795f);
    place("Placing an object", [name, at, yaw] {
        const bool ok = make(name, at, game::vec(0, 0, yaw), true, true);
        if (g_cancelPlacement) return;
        if (ok) util::notify("Placed %s", models::prettyName(name).c_str());
        else util::notify("This game build won't create %s", models::prettyName(name).c_str());
    });
}

void move(float right, float fwd, float up) {
    Obj* o = selected();
    if (!o) return util::notify("Spawn or select an object first");
    // relative to where the camera looks, flattened
    const Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    float fx = d.x, fy = d.y;
    const float len = std::sqrt(fx * fx + fy * fy);
    if (len > 1e-3f) { fx /= len; fy /= len; } else { fx = 0; fy = 1; }
    o->pos.x += fx * fwd + fy * right;
    o->pos.y += fy * fwd - fx * right;
    o->pos.z += up;
    apply(*o);
}

void turn(float pitch, float roll, float yaw) {
    Obj* o = selected();
    if (!o) return util::notify("Spawn or select an object first");
    o->rot.x = std::fmod(o->rot.x + pitch, 360.f);
    o->rot.y = std::fmod(o->rot.y + roll, 360.f);
    o->rot.z = std::fmod(o->rot.z + yaw, 360.f);
    apply(*o);
}

void deleteAll() {
    g_cancelPlacement = true;
    for (Obj& o : g_objs)
        if (alive(o)) game::deleteEntity(o.e);
    g_objs.clear();
    g_sel = -1;
}

void saveScene(const std::string& name) {
    if (g_spawning) return util::notify("Still placing objects");
    prune();
    if (g_objs.empty()) return util::notify("Nothing to save: spawn some objects first");
    if (!scene::validName(name)) return util::notify("Give the scene a name");
    CreateDirectoryW(scenesDir().c_str(), nullptr);
    const std::wstring path = scenesDir() + util::toWide(name) + L".txt";
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << "# Workshop Trainer scene: model|x|y|z|pitch|roll|yaw|frozen\n" << std::fixed;
    for (Obj& o : g_objs) {
        syncPose(o);
        text << o.name << '|' << std::setprecision(3) << o.pos.x << '|' << o.pos.y << '|' << o.pos.z
             << '|' << std::setprecision(2) << o.rot.x << '|' << o.rot.y << '|' << o.rot.z << '|' << o.frozen << '\n';
    }
    if (!text || !util::writeFile(path, text.str())) return util::notify("Couldn't write the scene file");
    util::notify("Scene \"%s\" saved: %d objects", name.c_str(), int(g_objs.size()));
}

std::vector<std::string> sceneNames() {
    std::vector<std::string> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((scenesDir() + L"*.txt").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        std::wstring w = fd.cFileName;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || w.size() <= 4) continue;
        out.push_back(util::toUtf8(w.substr(0, w.size() - 4)));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}

void loadScene(const std::string& name) {
    if (g_spawning) return util::notify("Still placing objects");
    prune();
    if (g_objs.size() >= kMax) return util::notify("Object limit reached (%d): delete some first", int(kMax));
    const std::wstring path = scenesDir() + util::toWide(name) + L".txt";
    struct Row { std::string model; Vector3 pos, rot; bool frozen; };
    std::vector<Row> rows;
    for (const std::string& line : util::readLines(path)) {
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> p = util::split(line, '|');
        std::array<float, 6> v{};
        if (!scene::parseRow(p, v)) continue;
        Row r;
        r.model = p[0];
        r.pos = game::vec(v[0], v[1], v[2]);
        r.rot = game::vec(v[3], v[4], v[5]);
        r.frozen = p[7] != "0";
        rows.push_back(r);
    }
    if (rows.empty()) return util::notify("That scene is empty");
    place("Loading a scene", [rows = std::move(rows), name] {
        int made = 0;
        for (const Row& r : rows) {
            if (g_objs.size() >= kMax) break;
            if (make(r.model, r.pos, r.rot, r.frozen, false)) ++made;
            if (g_cancelPlacement) return;
        }
        util::notify("Scene \"%s\": %d of %d objects placed", name.c_str(), made, int(rows.size()));
    });
}

// Edit keys, with the menu closed: arrows move on the ground (relative to the camera), Page Up / Page Down raise and
// lower, Q / E turn, Shift is faster, Alt finer. Held keys repeat.
void editTick(double now) {
    if (!g_edit || ui::isOpen() || ui::textInputActive() || !selected()) return;
    const double dt = std::min(0.1, now - g_lastEdit);
    g_lastEdit = now;
    float speed = 2.f * float(dt);  // metres per frame at 2 m/s
    float spin = 45.f * float(dt);
    if (ui::keyDown(VK_SHIFT)) { speed *= 4.f; spin *= 3.f; }
    if (ui::keyDown(VK_MENU)) { speed *= 0.2f; spin *= 0.2f; }
    float r = 0, f = 0, u = 0, y = 0;
    if (ui::keyDown(VK_UP)) f += speed;
    if (ui::keyDown(VK_DOWN)) f -= speed;
    if (ui::keyDown(VK_RIGHT)) r += speed;
    if (ui::keyDown(VK_LEFT)) r -= speed;
    if (ui::keyDown(VK_PRIOR)) u += speed;
    if (ui::keyDown(VK_NEXT)) u -= speed;
    if (ui::keyDown('Q')) y += spin;
    if (ui::keyDown('E')) y -= spin;
    if (r != 0 || f != 0 || u != 0) move(r, f, u);
    if (y != 0) turn(0, 0, y);
}

void addCategory(ui::Menu& m, const std::string& cat, const std::string& filter) {
    const std::string f = util::lower(filter);
    int shown = 0;
    for (const std::string& name : g_catalog[cat]) {
        if (!f.empty() && name.find(f) == std::string::npos) continue;
        if (++shown > 600) { m.info("More...", "Search to narrow this list down.", [] { return std::string(); }); break; }
        m.action(models::prettyName(scene::label(name)), "Place this object in front of you. Model \"" + name + "\".", [name] { spawn(name); });
    }
}
}  // namespace

void tick(double now) {
    if (g_objs.empty() && !g_edit) return;
    editTick(now);
}

void draw() {
    if (ui::hidden()) return;
    const Obj* o = (g_sel >= 0 && g_sel < int(g_objs.size())) ? &g_objs[size_t(g_sel)] : nullptr;
    if (!o || !alive(*o)) return;
    const Vector3 p = game::coords(o->e);
    float sx = 0, sy = 0;
    if (!game::worldToScreen(game::vec(p.x, p.y, p.z + 1.2f), &sx, &sy)) return;
    ui::rect(sx - ui::PX(7), sy - ui::PY(7), ui::PX(14), ui::PY(14), g_edit ? 0x35E8F0E0 : 0xFFC46BE0);
    ui::text(models::prettyName(scene::label(o->name)) + (g_edit ? "  [" + ru("edit") + "]" : ""), sx, sy - ui::PY(18), 0.018f, 0xFFFFFFFF, 1);
    if (g_edit) {
        ui::text(ru("Arrows move, PgUp/PgDn up/down, Q/E turn, Shift faster, Alt finer"), 0.5f, 0.93f, 0.02f, 0x35E8F0FF, 1);
    }
}

void reset() {
    g_edit = false;
}

int buildMenu() {
    loadCatalog();
    const int id = ui::create("Object Editor");
    const int spawnM = ui::create("Spawn Object");
    std::vector<int> catMenus;
    for (const std::string& c : g_cats) {
        const int sub = ui::create(c.c_str());
        ui::get(sub).rebuild = [c](ui::Menu& mm) { addCategory(mm, c, ""); };
        catMenus.push_back(sub);
    }
    ui::get(spawnM).rebuild = [catMenus](ui::Menu& m) {
        m.action("Search All Objects...", "Type part of a name (ramp, cone, container, bbq, statue...).", [] {
            ui::textInput("Search objects:", g_search, [](const std::string& s) { g_search = s; ui::refresh(); });
        });
        if (!g_search.empty()) {
            m.action("Clear Search", "Show the categories again.", [] { g_search.clear(); ui::refresh(); });
            for (const std::string& c : g_cats) addCategory(m, c, g_search);
            return;
        }
        for (size_t i = 0; i < g_cats.size(); ++i)
            m.link(g_cats[i], catMenus[i], util::fmt(ru("%d objects.").c_str(), int(g_catalog[g_cats[i]].size())));
    };
    const int scenesM = ui::create("Scenes");
    ui::get(scenesM).rebuild = [](ui::Menu& m) {
        m.action("Save Scene...", "Saves every object you placed (model, position, angle) under a name.", [] {
            ui::textInput("Scene name:", std::string(), [](const std::string& s) { saveScene(s); ui::refresh(); });
        });
        for (const std::string& n : sceneNames())
            m.action(n, "Places this scene's objects where they were saved.", [n] { loadScene(n); });
    };
    ui::get(id)
        .link("Spawn Object", spawnM, "11,000+ objects of the game by category: ramps, barriers, containers, furniture, lights, signs...")
        .info("Placed Objects", "Objects you placed and the one selected (marked on screen).", [] {
            prune();
            const Obj* o = selected();
            return util::fmt("%d / %d", int(g_objs.size()), int(kMax)) + (o ? "  |  " + models::prettyName(scene::label(o->name)) : std::string());
        })
        .action("Select Next", "Selects the next object you placed.", [] { prune(); if (!g_objs.empty()) g_sel = (g_sel + 1) % int(g_objs.size()); })
        .action("Select Previous", "Selects the previous object you placed.", [] {
            prune();
            if (!g_objs.empty()) g_sel = (g_sel + int(g_objs.size()) - 1) % int(g_objs.size());
        })
        .toggle("Edit With Keys", &g_edit, "With the menu closed: arrows move the selected object (relative to the camera), "
                "Page Up / Page Down raise and lower it, Q / E turn it; Shift faster, Alt finer.")
        .real("Move Step", &g_step, 0.05f, 5.f, 0.05f, "%.2f m", "How far the Move rows below move the object.")
        .action("Move Forward", "Moves the selected object away from the camera.", [] { move(0, g_step, 0); })
        .action("Move Back", "Moves the selected object toward the camera.", [] { move(0, -g_step, 0); })
        .action("Move Left", "Moves the selected object to the left.", [] { move(-g_step, 0, 0); })
        .action("Move Right", "Moves the selected object to the right.", [] { move(g_step, 0, 0); })
        .action("Move Up", "Raises the selected object.", [] { move(0, 0, g_step); })
        .action("Move Down", "Lowers the selected object.", [] { move(0, 0, -g_step); })
        .real("Turn Step", &g_turn, 1.f, 90.f, 1.f, "%.0f deg", "How far the Turn rows below turn the object.")
        .action("Turn Left", "Turns the selected object left.", [] { turn(0, 0, g_turn); })
        .action("Turn Right", "Turns the selected object right.", [] { turn(0, 0, -g_turn); })
        .action("Tilt Forward", "Tilts the selected object forward (a ramp gets steeper).", [] { turn(g_turn, 0, 0); })
        .action("Tilt Back", "Tilts the selected object back.", [] { turn(-g_turn, 0, 0); })
        .action("Roll", "Rolls the selected object sideways.", [] { turn(0, g_turn, 0); })
        .action("Straighten", "Levels the selected object (keeps which way it faces).", [] {
            Obj* o = selected(); if (!o) return; o->rot.x = o->rot.y = 0; apply(*o);
        })
        .action("Set on Ground", "Drops the selected object onto the ground below it.", [] {
            Obj* o = selected(); if (!o) return;
            OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY(o->e, FALSE, FALSE);
            o->pos = game::coords(o->e);
        })
        .action("Bring to Me", "Moves the selected object in front of you.", [] {
            Obj* o = selected(); if (!o) return;
            o->pos = game::offset(game::me(), 0.f, 4.f, 0.f);
            float gz = 0; if (game::groundZ(o->pos, &gz)) o->pos.z = gz;
            apply(*o);
        })
        .action("Freeze / Unfreeze", "A frozen object stays exactly where you put it; an unfrozen one falls and can be pushed.", [] {
            Obj* o = selected(); if (!o) return;
            o->frozen = !o->frozen; apply(*o);
            util::notify(o->frozen ? "Object frozen" : "Object unfrozen");
        })
        .toggle("Collision", &g_collision, "Objects you placed block you and vehicles. Off: you pass through them.", [] {
            for (const Obj& o : g_objs)
                if (alive(o)) ENTITY::SET_ENTITY_COLLISION(o.e, g_collision ? TRUE : FALSE, TRUE, FALSE);
        })
        .action("Copy Selected", "Places a copy of the selected object one step to its right.", [] {
            Obj* o = selected(); if (!o) return;
            if (g_objs.size() >= kMax || g_spawning) return util::notify("Can't place more objects right now");
            const Obj c = *o;
            const Vector3 at = game::offset(o->e, g_step, 0.f, 0.f);
            place("Copying an object", [c, at] {
                if (!make(c.name, at, c.rot, c.frozen, false) && !g_cancelPlacement)
                    util::notify("This game build won't create %s", models::prettyName(c.name).c_str());
            });
        })
        .action("Delete Selected", "Removes the selected object.", [] {
            Obj* o = selected(); if (!o) return;
            game::deleteEntity(o->e);
            prune();
        })
        .action("Delete All Placed", "Removes every object you placed.", [] { deleteAll(); util::notify("Objects removed"); })
        .link("Scenes", scenesM, "Save everything you placed as a scene, or load one.");
    return id;
}

}  // namespace objects
