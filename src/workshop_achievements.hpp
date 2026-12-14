// Workshop Trainer - achievements (1.2.0): the list, the counters behind it and how progress is saved. Header-only and
// free of game code, so tests/workshop_achievements_test.cpp checks it on its own. The game side (what gets measured,
// the popup, the menu) is workshop_achievements.cpp.
#pragma once
#include <charconv>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace workshop::ach {

// What is counted. Kind::Best keeps the highest value seen (top speed...), Kind::Total adds up (distance...).
enum class Stat : uint8_t {
    Spawns, TopSpeed, AirTime, DriveMeters, FlyMeters, FootMeters, Wanted, Wasted, Teleports,
    SurvivalWave, SurvivalKills, ZombieKills, Treasures, ChaosEffects, PlayMinutes, TaxiFares, PoliceArrests, Patients, FiresOut, Deliveries, Count
};
enum class Kind : uint8_t { Total, Best };

struct StatInfo { const char* key; Kind kind; };
inline constexpr StatInfo kStats[] = {
    {"spawns", Kind::Total},       {"top_speed_kmh", Kind::Best}, {"air_time_s", Kind::Best},   {"drive_m", Kind::Total},
    {"fly_m", Kind::Total},        {"foot_m", Kind::Total},       {"wanted", Kind::Best},       {"wasted", Kind::Total},
    {"teleports", Kind::Total},    {"survival_wave", Kind::Best}, {"survival_kills", Kind::Total}, {"zombie_kills", Kind::Total},
    {"treasures", Kind::Total},    {"chaos_effects", Kind::Total}, {"play_min", Kind::Total},    {"taxi_fares", Kind::Total},
    {"police_arrests", Kind::Total}, {"patients", Kind::Total},     {"fires_out", Kind::Total},   {"deliveries", Kind::Total},
};
static_assert(sizeof(kStats) / sizeof(kStats[0]) == size_t(Stat::Count), "one entry per Stat");

struct Def {
    const char* id;    // saved in achievements.ini; never change one that has shipped
    const char* name;  // English; the menu language comes from the translation table
    const char* desc;
    Stat stat;
    double goal;
    int points;
};

inline constexpr Def kDefs[] = {
    {"first_spawn", "Fresh Wheels", "Spawn your first vehicle.", Stat::Spawns, 1, 5},
    {"spawn_50", "Car Collector", "Spawn 50 vehicles.", Stat::Spawns, 50, 25},
    {"speed_200", "Speed Demon", "Reach 200 km/h in a vehicle.", Stat::TopSpeed, 200, 15},
    {"speed_300", "Faster Than Sound", "Reach 300 km/h in a vehicle.", Stat::TopSpeed, 300, 30},
    {"air_3", "Air Time", "Keep a vehicle in the air for 3 seconds.", Stat::AirTime, 3, 15},
    {"air_8", "Frequent Flyer", "Keep a vehicle in the air for 8 seconds.", Stat::AirTime, 8, 30},
    {"drive_10", "Road Trip", "Drive 10 km.", Stat::DriveMeters, 10000, 15},
    {"drive_100", "Long Haul", "Drive 100 km.", Stat::DriveMeters, 100000, 40},
    {"fly_1", "Wings on Wheels", "Fly 1 km in a Flying Car.", Stat::FlyMeters, 1000, 20},
    {"foot_5", "Sightseer", "Travel 5 km on foot.", Stat::FootMeters, 5000, 15},
    {"wanted_3", "Most Wanted", "Reach a 3-star wanted level.", Stat::Wanted, 3, 10},
    {"wanted_5", "Public Enemy", "Reach a 5-star wanted level.", Stat::Wanted, 5, 30},
    {"wasted_10", "Comeback Kid", "Get wasted 10 times.", Stat::Wasted, 10, 10},
    {"tp_1", "Beam Me Up", "Teleport for the first time.", Stat::Teleports, 1, 5},
    {"tp_100", "Everywhere at Once", "Teleport 100 times.", Stat::Teleports, 100, 25},
    {"wave_5", "Holding the Line", "Reach wave 5 in Survival Waves.", Stat::SurvivalWave, 5, 20},
    {"wave_10", "Last One Standing", "Reach wave 10 in Survival Waves.", Stat::SurvivalWave, 10, 40},
    {"kills_100", "Army of One", "Take down 100 Survival Waves enemies.", Stat::SurvivalKills, 100, 30},
    {"zombie_50", "Zombie Slayer", "Take down 50 zombies in Survival Waves.", Stat::ZombieKills, 50, 25},
    {"treasure_8", "Treasure Hunter", "Find 8 treasures in Treasure Hunt.", Stat::Treasures, 8, 20},
    {"chaos_10", "Agent of Chaos", "Have 10 stream or Auto-Chaos effects set off.", Stat::ChaosEffects, 10, 15},
    {"chaos_100", "Showrunner", "Have 100 stream or Auto-Chaos effects set off.", Stat::ChaosEffects, 100, 35},
    {"taxi_1", "First Fare", "Drive a fare to their stop in the Taxi Job.", Stat::TaxiFares, 1, 5},
    {"taxi_25", "Cabbie", "Drive 25 fares in the Taxi Job.", Stat::TaxiFares, 25, 30},
    {"arrest_1", "Badge and Cuffs", "Arrest a suspect alive in the Police Job.", Stat::PoliceArrests, 1, 5},
    {"arrest_25", "Supercop", "Arrest 25 suspects alive in the Police Job.", Stat::PoliceArrests, 25, 30},
    {"patient_1", "Lifesaver", "Get a patient to hospital in time in the Paramedic Job.", Stat::Patients, 1, 5},
    {"patient_15", "Angel of Leonida", "Get 15 patients to hospital in time.", Stat::Patients, 15, 30},
    {"fire_5", "Smoke Eater", "Put out 5 fires in the Firefighter Job.", Stat::FiresOut, 5, 25},
    {"deliver_10", "Special Delivery", "Deliver 10 packages or cars.", Stat::Deliveries, 10, 25},
    {"play_60", "Regular", "Play for 1 hour with the trainer.", Stat::PlayMinutes, 60, 10},
    {"play_600", "Resident of Leonida", "Play for 10 hours with the trainer.", Stat::PlayMinutes, 600, 40},
};
inline constexpr size_t kDefCount = sizeof(kDefs) / sizeof(kDefs[0]);

inline int totalPoints() {
    int n = 0;
    for (const Def& d : kDefs) n += d.points;
    return n;
}

inline int statIndex(const char* key) {
    for (size_t i = 0; i < size_t(Stat::Count); ++i)
        if (std::strcmp(kStats[i].key, key) == 0) return int(i);
    return -1;
}
inline int defIndex(const char* id) {
    for (size_t i = 0; i < kDefCount; ++i)
        if (std::strcmp(kDefs[i].id, id) == 0) return int(i);
    return -1;
}

// Counters and what is unlocked. add / best return the achievements this call unlocked (index into kDefs).
class Book {
public:
    Book() { clear(); }

    void clear() {
        for (double& v : stat_) v = 0;
        for (bool& g : got_) g = false;
        dirty_ = true;
    }

    std::vector<int> add(Stat s, double n) {
        if (!(n > 0 && n < 1e12) || s >= Stat::Count) return {};
        double& v = stat_[size_t(s)];
        if (kStats[size_t(s)].kind == Kind::Best) { if (n <= v) return {}; v = n; }
        else if (v + n < 1e12) v += n;
        else return {};
        dirty_ = true;
        return unlockNew();
    }

    double value(Stat s) const { return s < Stat::Count ? stat_[size_t(s)] : 0; }
    bool unlocked(size_t i) const { return i < kDefCount && got_[i]; }
    double fraction(size_t i) const {
        if (i >= kDefCount) return 0;
        if (got_[i]) return 1;
        const double f = stat_[size_t(kDefs[i].stat)] / kDefs[i].goal;
        return f < 0 ? 0 : (f > 1 ? 1 : f);
    }
    int unlockedCount() const {
        int n = 0;
        for (size_t i = 0; i < kDefCount; ++i) n += got_[i] ? 1 : 0;
        return n;
    }
    int points() const {
        int n = 0;
        for (size_t i = 0; i < kDefCount; ++i) n += got_[i] ? kDefs[i].points : 0;
        return n;
    }

    bool dirty() const { return dirty_; }
    void recordSave(bool success) { dirty_ = !success; }

    // One "key=value" per line: the counters, then "got=" with the unlocked ids. Unknown keys and ids are skipped, so
    // a file from a newer or older version still loads.
    std::string save() const {
        std::string out = "# Workshop Trainer achievements (written by the trainer)\n";
        char buf[96];
        for (size_t i = 0; i < size_t(Stat::Count); ++i) {
            const auto digits = std::to_chars(buf, buf + sizeof buf, stat_[i], std::chars_format::general);
            out += kStats[i].key;
            out += '=';
            out.append(buf, digits.ptr);
            out += '\n';
        }
        std::string ids;
        for (size_t i = 0; i < kDefCount; ++i)
            if (got_[i]) { if (!ids.empty()) ids += ','; ids += kDefs[i].id; }
        out += "got=" + ids + "\n";
        return out;
    }

    void load(const std::string& text) {
        clear();
        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = line.substr(0, eq), val = line.substr(eq + 1);
            if (key == "got") {
                size_t p = 0;
                while (p <= val.size()) {
                    size_t c = val.find(',', p);
                    if (c == std::string::npos) c = val.size();
                    const int d = defIndex(val.substr(p, c - p).c_str());
                    if (d >= 0) got_[size_t(d)] = true;
                    p = c + 1;
                }
                continue;
            }
            const int s = statIndex(key.c_str());
            if (s < 0) continue;
            double v = 0;
            const char* endValue = val.data() + val.size();
            const auto result = std::from_chars(val.data(), endValue, v);
            if (result.ec == std::errc{} && result.ptr == endValue && v >= 0 && v < 1e12)
                stat_[size_t(s)] = v;
        }
        unlockNew();  // a counter already past a goal (an older file) unlocks it, quietly
        dirty_ = false;
    }

private:
    std::vector<int> unlockNew() {
        std::vector<int> out;
        for (size_t i = 0; i < kDefCount; ++i)
            if (!got_[i] && stat_[size_t(kDefs[i].stat)] >= kDefs[i].goal) { got_[i] = true; out.push_back(int(i)); }
        return out;
    }

    double stat_[size_t(Stat::Count)];
    bool got_[kDefCount];
    bool dirty_ = true;
};

// Distance moved between two samples counts only when it's a plausible move, not a teleport or a respawn.
inline bool plausibleStep(double meters, double seconds, double maxSpeed) {
    return meters > 0.05 && seconds > 0 && meters <= maxSpeed * seconds + 1.0;
}

}  // namespace workshop::ach
