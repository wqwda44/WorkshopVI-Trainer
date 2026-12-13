// Workshop Trainer - achievements (1.2.0): 24 achievements with points, an unlock popup and the Achievements menu.
// Distances, top speed, air time, wanted stars, deaths and play time are measured here from natives the trainer already
// uses; spawns, teleports, Survival Waves, Treasure Hunt and stream effects call achievements::add from their modules.
// Progress is kept in WorkshopTrainer\achievements.ini. Nothing here changes the game.
#include "kerosene.h"
#include "workshop_achievements.hpp"
#include "workshop_language.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>

namespace achievements {
namespace {
namespace ac = workshop::ach;
using ac::Stat;

ac::Book g_book;
bool g_loaded = false, g_popups = true, g_resetArmed = false;
double g_resetUntil = 0, g_nextSave = 0, g_nextSample = 0, g_lastSample = 0;
std::deque<int> g_queue;  // unlocked, waiting for their popup
int g_showing = -1;
double g_showUntil = 0;

// the last sample
bool g_haveLast = false, g_wasDriving = false, g_wasDead = false;
Vector3 g_lastPos{};
double g_airSince = 0;

std::string ru(const char* s) { return workshop::russian(s); }
std::wstring iniPath() { return util::dataDir() + L"achievements.ini"; }

void load() {
    g_loaded = true;
    FILE* f = _wfopen(iniPath().c_str(), L"rb");
    if (!f) return;
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    fclose(f);
    g_book.load(text);
    if (text.find("popups=0") != std::string::npos) g_popups = false;
}

void save() {
    const std::string text = g_book.save() + (g_popups ? "popups=1\n" : "popups=0\n");
    const std::wstring path = iniPath(), tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    fclose(f);
    if (ok) MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    else DeleteFileW(tmp.c_str());
}

void unlocked(const std::vector<int>& got) {
    for (int i : got) {
        const ac::Def& d = ac::kDefs[size_t(i)];
        util::log("achievement unlocked: %s", d.id);
        g_queue.push_back(i);
    }
    if (!got.empty()) g_nextSave = 0;  // save at once
}

std::string amount(Stat s, double v) {
    switch (s) {
    case Stat::TopSpeed: return util::fmt("%.0f km/h", v);
    case Stat::AirTime: return util::fmt("%.1f s", v);
    case Stat::DriveMeters: case Stat::FlyMeters: case Stat::FootMeters: return util::fmt("%.1f km", v / 1000.0);
    case Stat::PlayMinutes: return util::fmt("%.1f h", v / 60.0);
    default: return util::fmt("%.0f", std::floor(v));
    }
}

std::string progressOf(size_t i) {
    const ac::Def& d = ac::kDefs[i];
    if (g_book.unlocked(i)) return ru("Unlocked") + util::fmt("  %d G", d.points);
    return amount(d.stat, std::min(g_book.value(d.stat), d.goal)) + " / " + amount(d.stat, d.goal);
}

// Four times a second: distance on foot, driving or flying, top speed, air time, stars, deaths, play time.
void sample(double now) {
    const Ped me = game::me();
    const double dt = g_lastSample > 0 ? std::min(2.0, now - g_lastSample) : 0.0;
    g_lastSample = now;
    if (!game::exists(me)) { g_haveLast = false; return; }
    const bool dead = PED::IS_PED_DEAD_OR_DYING(me, TRUE) != FALSE;
    if (dead && !g_wasDead) unlocked(g_book.add(Stat::Wasted, 1));
    g_wasDead = dead;
    if (dead) { g_haveLast = false; g_airSince = 0; return; }
    unlocked(g_book.add(Stat::PlayMinutes, dt / 60.0));
    unlocked(g_book.add(Stat::Wanted, double(PLAYER::GET_PLAYER_WANTED_LEVEL(me))));

    const Vehicle v = game::vehicle();
    const bool driving = v.valid() && game::exists(v);
    const Vector3 pos = game::coords(driving ? Entity(v) : Entity(me));
    const bool skip = noclip::active() || freecam::active() || teleport::busy() || driving != g_wasDriving;
    if (g_haveLast && !skip) {
        const double step = game::dist(pos, g_lastPos);
        if (driving) {
            if (ac::plausibleStep(step, dt, 130.0))
                unlocked(g_book.add(extras::flyingCarUp() ? Stat::FlyMeters : Stat::DriveMeters, step));
        } else if (ac::plausibleStep(step, dt, 14.0)) {
            unlocked(g_book.add(Stat::FootMeters, step));
        }
    }
    g_lastPos = pos;
    g_haveLast = true;
    g_wasDriving = driving;

    if (!driving || skip) { g_airSince = 0; return; }
    unlocked(g_book.add(Stat::TopSpeed, double(ENTITY::GET_ENTITY_SPEED(v)) * 3.6));
    if (ENTITY::IS_ENTITY_IN_AIR(v)) {
        if (g_airSince == 0) g_airSince = now;
        else unlocked(g_book.add(Stat::AirTime, now - g_airSince));
    } else {
        g_airSince = 0;
    }
}
}  // namespace

void add(Stat s, double n) {
    if (!g_loaded) load();
    unlocked(g_book.add(s, n));
}

void tick(double now) {
    if (!g_loaded) load();
    if (now >= g_nextSample) {
        g_nextSample = now + 0.25;
        sample(now);
    }
    if (g_resetArmed && now > g_resetUntil) g_resetArmed = false;
    if (now >= g_nextSave) {
        g_nextSave = now + 30.0;
        if (g_book.takeDirty()) save();
    }
}

void draw() {
    const double now = util::now();
    if (g_showing >= 0 && now > g_showUntil) g_showing = -1;
    if (g_showing < 0 && !g_queue.empty()) {
        g_showing = g_queue.front();
        g_queue.pop_front();
        g_showUntil = now + 5.0;
        if (!g_popups) { g_showing = -1; g_queue.clear(); }
    }
    if (g_showing < 0 || ui::hidden()) return;
    const ac::Def& d = ac::kDefs[size_t(g_showing)];
    const float w = ui::PX(460), h = ui::PY(66), x = 0.5f - w * 0.5f, y = 0.80f;
    const float age = float(5.0 - (g_showUntil - now));
    const float slide = age < 0.25f ? (0.25f - age) * ui::PY(160) : 0.f;
    ui::rect(x, y + slide, w, h, 0x101418E8);
    ui::rect(x, y + slide, ui::PX(66), h, 0x107C10FF);  // the badge
    ui::text(util::fmt("%d", d.points), x + ui::PX(33), y + slide + h * 0.42f, 0.03f, 0xFFFFFFFF, 1);
    ui::text("G", x + ui::PX(33), y + slide + h * 0.78f, 0.016f, 0xFFFFFFC0, 1);
    ui::text(ru("Achievement unlocked"), x + ui::PX(80), y + slide + h * 0.30f, 0.018f, 0xB8C4CCFF, 0);
    ui::text(ru(d.name), x + ui::PX(80), y + slide + h * 0.68f, 0.026f, 0xFFFFFFFF, 0);
}

void flush() {
    if (g_loaded && g_book.takeDirty()) save();
}

int buildMenu() {
    if (!g_loaded) load();
    const int id = ui::create("Achievements");
    ui::Menu& m = ui::get(id);
    m.info("Progress", "Achievements unlocked and points earned. Progress is kept in WorkshopTrainer\\achievements.ini.", [] {
        return util::fmt("%d / %d  |  %d / %d G", g_book.unlockedCount(), int(ac::kDefCount), g_book.points(), ac::totalPoints());
    });
    m.toggle("Achievement Popups", &g_popups, "Shows a popup at the bottom of the screen when you unlock one. Hidden in Clean "
             "Recording Mode.", [] { save(); });
    for (size_t i = 0; i < ac::kDefCount; ++i) {
        const ac::Def& d = ac::kDefs[i];
        m.info(d.name, d.desc, [i] { return progressOf(i); });
    }
    m.action("Reset Progress", "Clears every achievement and counter. Select it twice within 4 seconds.", [] {
        const double now = util::now();
        if (!g_resetArmed) {
            g_resetArmed = true;
            g_resetUntil = now + 4.0;
            util::notify("Select Reset Progress again to clear every achievement");
            return;
        }
        g_resetArmed = false;
        g_book.clear();
        g_queue.clear();
        g_showing = -1;
        save();
        util::notify("Achievements reset");
    });
    return id;
}

}  // namespace achievements
