// Achievements (workshop_achievements.hpp): the list, counting, unlocking, saving and loading.
#include "workshop_achievements.hpp"

#include <iostream>
#include <limits>
#include <set>
#include <string>

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; ++g_failures; } } while (0)

using namespace workshop::ach;

int main() {
    // unique ids, a name, a description, a goal and points each; every stat has a unique key
    std::set<std::string> ids, keys;
    for (const Def& d : kDefs) {
        CHECK(ids.insert(d.id).second);
        CHECK(d.name[0] && d.desc[0] && d.goal > 0 && d.points > 0 && d.stat < Stat::Count);
        CHECK(defIndex(d.id) >= 0);
    }
    for (const StatInfo& s : kStats) CHECK(keys.insert(s.key).second);
    static_assert(kDefCount == 32, "32 achievements");
    CHECK(totalPoints() > 0);

    Book b;
    CHECK(b.unlockedCount() == 0 && b.points() == 0);

    // a total adds up; the first spawn unlocks one, the 50th another
    auto got = b.add(Stat::Spawns, 1);
    CHECK(got.size() == 1 && std::string(kDefs[size_t(got[0])].id) == "first_spawn");
    CHECK(b.add(Stat::Spawns, 1).empty());
    for (int i = 0; i < 47; ++i) CHECK(b.add(Stat::Spawns, 1).empty());
    got = b.add(Stat::Spawns, 1);
    CHECK(got.size() == 1 && std::string(kDefs[size_t(got[0])].id) == "spawn_50");
    CHECK(b.value(Stat::Spawns) == 50);

    // a best keeps the highest: 310 km/h unlocks both speed ones at once, a slower run changes nothing
    got = b.add(Stat::TopSpeed, 310);
    CHECK(got.size() == 2);
    b.add(Stat::TopSpeed, 150);
    CHECK(b.value(Stat::TopSpeed) == 310);

    // nothing for zero, negative or NaN
    CHECK(b.add(Stat::DriveMeters, 0).empty() && b.add(Stat::DriveMeters, -5).empty());
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK(b.add(Stat::DriveMeters, nan).empty() && b.value(Stat::DriveMeters) == 0);

    // progress
    b.add(Stat::DriveMeters, 5000);
    const int road = defIndex("drive_10");
    CHECK(b.fraction(size_t(road)) > 0.49 && b.fraction(size_t(road)) < 0.51);
    CHECK(b.fraction(size_t(defIndex("first_spawn"))) == 1);
    CHECK(b.unlockedCount() == 4 && b.points() == 5 + 25 + 15 + 30);

    // saved and loaded again: the same counters and achievements
    const std::string text = b.save();
    Book c;
    c.load(text);
    CHECK(c.value(Stat::Spawns) == 50 && c.value(Stat::TopSpeed) == 310 && c.value(Stat::DriveMeters) == 5000);
    CHECK(c.unlockedCount() == 4 && c.points() == b.points());
    CHECK(!c.dirty());
    c.recordSave(false);
    CHECK(c.dirty());
    c.recordSave(true);
    CHECK(!c.dirty());

    // unknown keys and ids, CRLF, junk values: skipped
    Book d;
    d.load("# x\r\nspawns=3\r\nnot_a_stat=9\r\nwasted=abc\r\ngot=tp_1,nope,,wave_5\r\ntop_speed_kmh=-4\r\n");
    CHECK(d.value(Stat::Spawns) == 3 && d.value(Stat::Wasted) == 0 && d.value(Stat::TopSpeed) == 0);
    CHECK(d.unlocked(size_t(defIndex("tp_1"))) && d.unlocked(size_t(defIndex("wave_5"))));
    CHECK(d.unlocked(size_t(defIndex("first_spawn"))));  // the counter was past the goal already
    CHECK(d.unlockedCount() == 3);

    // a file written before an achievement existed: the counter unlocks it on load, quietly
    Book e;
    e.load("teleports=120\n");
    CHECK(e.unlocked(size_t(defIndex("tp_1"))) && e.unlocked(size_t(defIndex("tp_100"))));

    // clear
    c.clear();
    CHECK(c.unlockedCount() == 0 && c.value(Stat::Spawns) == 0 && c.dirty());
    c.load("spawns=50oops\nwasted=nan\nteleports=1e999\n");
    CHECK(c.unlockedCount() == 0 && c.value(Stat::Spawns) == 0);
    CHECK(c.add(Stat::Spawns, 1e20).empty() && !c.dirty());
    c.add(Stat::DriveMeters, 9999.9999);
    c.load(c.save());
    CHECK(c.value(Stat::DriveMeters) == 9999.9999 && !c.unlocked(size_t(road)));

    // moves: a step a car or a runner could make counts, a teleport doesn't
    CHECK(plausibleStep(20, 0.25, 130));
    CHECK(!plausibleStep(500, 0.25, 130));
    CHECK(plausibleStep(2, 0.25, 14) && !plausibleStep(40, 0.25, 14));
    CHECK(!plausibleStep(0.01, 0.25, 14) && !plausibleStep(5, 0, 14));

    if (g_failures) { std::cerr << g_failures << " check(s) failed\n"; return 1; }
    std::cout << "achievements: all checks passed\n";
    return 0;
}
