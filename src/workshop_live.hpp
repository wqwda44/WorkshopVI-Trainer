// Workshop Trainer - stream mode ("Live"): what viewers can set off, and the rules that turn gifts, likes, follows and
// chat votes into effects. Header-only and free of game code, so the tests use it as is; workshop_live.cpp runs the
// effects through the menu's own rows, and workshop_tiktok.cpp feeds it events from a TikTok LIVE.
#pragma once
#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace workshop::live {

// One effect: a menu row (by its English label) and how long a toggle stays on. Tier 1 is set off by the cheapest
// gifts, tier 4 by the most expensive. seconds 0 on a toggle: it ends by itself (Speed Bomb).
struct Effect {
    const char* id;
    const char* label;   // the menu row; "" for the combo
    bool toggle;
    int seconds;
    int tier;
    bool needsVehicle;
    const char* aliases; // chat words for votes, separated by '|': Russian, Ukrainian, English
};

inline constexpr Effect kEffects[] = {
    {"launch", "Launch Nearby Vehicles", false, 0, 1, false, "подброс|подкинь|підкинь|launch"},
    {"bouncy", "Bouncy Cars", true, 15, 1, false, "прыг|прыжки|стрибки|bouncy"},
    {"pedrain", "Ped Rain", true, 15, 1, false, "люди|дождьлюдей|дощлюдей|pedrain"},
    {"alarms", "Set Off Car Alarms", false, 0, 1, false, "сигналка|сигналізація|alarm|alarms"},
    {"tyres", "Burst Nearby Tyres", false, 0, 1, false, "шины|шини|tyres|tires"},
    {"heal", "Heal & Restore Vitals", false, 0, 1, false, "хил|лечи|лікуй|heal"},
    {"night", "Midnight 00:00", false, 0, 1, false, "ночь|ніч|night"},
    {"day", "Noon 12:00", false, 0, 1, false, "день|day"},
    {"meteors", "Meteor Shower", true, 20, 2, false, "метеор|метеоры|метеори|meteor|meteors"},
    {"carrain", "Vehicle Rain", true, 20, 2, false, "дождь|машины|дощ|машини|rain|cars"},
    {"quake", "Earthquake", true, 15, 2, false, "землетрясение|землетрус|quake"},
    {"florida", "Florida Man", true, 45, 2, false, "флорида|florida"},
    {"wanted", "Wanted Level +1", false, 0, 2, false, "звезда|розыск|зірка|розшук|wanted|police"},
    {"fire", "Set Nearby Peds on Fire", false, 0, 2, false, "огонь|поджечь|вогонь|fire"},
    {"traffic", "Aggressive Traffic", true, 30, 2, false, "трафик|трафік|traffic"},
    {"fans", "Fan Club", true, 30, 2, false, "фанаты|фанати|fans"},
    {"hurricane", "Hurricane", true, 30, 3, false, "ураган|шторм|hurricane|storm"},
    {"enemies", "Spawn Enemies", false, 0, 3, false, "враги|вороги|enemies|attack"},
    {"rage", "Road Rage", true, 30, 3, false, "ярость|лють|rage"},
    {"zerog", "Zero-G Zone", true, 20, 3, false, "невесомость|невагомість|zerog|gravity"},
    {"blackhole", "Black Hole", true, 15, 3, false, "дыра|діра|blackhole"},
    {"explode", "Explode Nearby Vehicles", false, 0, 3, false, "взрыв|вибух|boom|explode"},
    {"clearwanted", "Clear Wanted Level", false, 0, 3, false, "амнистия|амністія|clear"},
    {"mega", "", false, 30, 4, false, "хаос|chaos|mega"},
    {"speedbomb", "Speed Bomb", true, 0, 4, true, "бомба|bomb"},
    {"ejector", "Ejector Seat", false, 0, 4, true, "катапульта|eject"},
};
inline constexpr int kEffectCount = int(sizeof kEffects / sizeof kEffects[0]);
inline constexpr const char* kMegaParts[] = {"hurricane", "meteors", "carrain", "rage"};

inline int effectIndex(std::string_view id) {
    for (int i = 0; i < kEffectCount; ++i)
        if (id == kEffects[i].id) return i;
    return -1;
}

// The tier a gift sets off, from what it cost in total (coins x count): 1-9, 10-99, 100-999, 1000+.
inline int tierForCoins(int coins) { return coins >= 1000 ? 4 : coins >= 100 ? 3 : coins >= 10 ? 2 : 1; }

// Lower case for ASCII and Russian / Ukrainian letters (UTF-8), for chat commands typed in capitals.
inline std::string lowerUtf8(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 'A' && c <= 'Z') { out.push_back(char(c + 32)); continue; }
        if (c == 0xD0 && i + 1 < s.size()) {
            const unsigned char d = static_cast<unsigned char>(s[i + 1]);
            if (d >= 0x90 && d <= 0x9F) { out += "\xD0"; out.push_back(static_cast<char>(d + 0x20)); ++i; continue; }  // А-П
            if (d >= 0xA0 && d <= 0xAF) { out += "\xD1"; out.push_back(static_cast<char>(d - 0x20)); ++i; continue; }  // Р-Я
            if (d == 0x81) { out += "\xD1\x91"; ++i; continue; }  // Ё
            if (d == 0x84) { out += "\xD1\x94"; ++i; continue; }  // Є
            if (d == 0x86) { out += "\xD1\x96"; ++i; continue; }  // І
            if (d == 0x87) { out += "\xD1\x97"; ++i; continue; }  // Ї
        }
        if (c == 0xD2 && i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0x90) { out += "\xD2\x91"; ++i; continue; }  // Ґ
        out.push_back(char(c));
    }
    return out;
}

// The effect a chat message votes for: "!ураган", "! Ураган", "!hurricane please" -> hurricane. -1 if it isn't a
// command or names nothing; tier 4 can only be bought with gifts.
inline int voteOf(std::string_view message) {
    size_t i = 0;
    while (i < message.size() && message[i] == ' ') ++i;
    if (i >= message.size() || message[i] != '!') return -1;
    ++i;
    while (i < message.size() && message[i] == ' ') ++i;
    size_t end = message.find(' ', i);
    const std::string word = lowerUtf8(message.substr(i, end == std::string_view::npos ? std::string_view::npos : end - i));
    if (word.empty()) return -1;
    for (int e = 0; e < kEffectCount; ++e) {
        if (kEffects[e].tier >= 4) continue;
        std::string_view a(kEffects[e].aliases);
        while (!a.empty()) {
            const size_t bar = a.find('|');
            if (a.substr(0, bar) == word || word == kEffects[e].id) return e;
            if (bar == std::string_view::npos) break;
            a.remove_prefix(bar + 1);
        }
    }
    return -1;
}

// ---- events from the stream (any thread) ----
enum class Kind : uint8_t { Gift, Likes, Follow, Share, Chat, Auto, Test };
struct Event {
    Kind kind = Kind::Test;
    std::string user;    // display name
    std::string what;    // gift name or chat text
    int coins = 0;       // a gift's total cost (coins x count)
    int count = 1;
    int effect = -1;     // a chosen effect (tests, votes); -1: by tier
    int tier = 0;        // 0: from coins
};

class Inbox {  // the stream's thread puts events in, the game's UI fiber takes them out
public:
    void put(Event e) {
        std::lock_guard<std::mutex> lock(mu_);
        if (q_.size() >= 200) q_.pop_front();
        q_.push_back(std::move(e));
    }
    std::vector<Event> take() {
        std::lock_guard<std::mutex> lock(mu_);
        std::vector<Event> out(q_.begin(), q_.end());
        q_.clear();
        return out;
    }
private:
    std::mutex mu_;
    std::deque<Event> q_;
};

// ---- what's waiting to start ----
struct Job {
    int tier = 1;
    int effect = -1;  // -1: a random one of the tier, picked when it starts
    std::string who, why;
};

class Scheduler {
public:
    double spacing = 3.0;  // seconds between two effects starting
    int maxActive = 3;     // effects running at once
    size_t cap = 30;       // waiting at most; the cheapest oldest goes first when full

    void add(Job j) {
        if (q_.size() >= cap) {
            auto victim = std::min_element(q_.begin(), q_.end(), [](const Job& a, const Job& b) { return a.tier < b.tier; });
            if (victim->tier > j.tier) return;  // everything waiting is worth more than this one
            q_.erase(victim);
        }
        q_.push_back(std::move(j));
    }
    // The next job to start now, if the spacing and the number running allow it.
    bool next(double now, int active, Job* out) {
        if (q_.empty() || now < nextAt_ || active >= maxActive) return false;
        *out = std::move(q_.front());
        q_.pop_front();
        nextAt_ = now + spacing;
        return true;
    }
    size_t waiting() const { return q_.size(); }
    void clear() { q_.clear(); }
private:
    std::deque<Job> q_;
    double nextAt_ = 0;
};

// ---- chat votes: every window, the effect named most wins (one vote per viewer per window) ----
class VoteBox {
public:
    double window = 60.0;
    void vote(const std::string& user, int effect, double now) {
        if (effect < 0) return;
        if (start_ == 0) start_ = now;
        if (!voters_.insert(user).second) return;
        ++counts_[effect];
    }
    bool open() const { return start_ != 0; }
    double left(double now) const { return open() ? std::max(0.0, start_ + window - now) : 0.0; }
    // The winner once the window is over (-1 while it runs or nobody voted); the box starts over.
    int close(double now) {
        if (!open() || now < start_ + window) return -1;
        int best = -1, most = 0;
        for (const auto& kv : counts_)
            if (kv.second > most) { most = kv.second; best = kv.first; }
        start_ = 0;
        counts_.clear();
        voters_.clear();
        return best;
    }
    std::vector<std::pair<int, int>> tally() const {  // (effect, votes), most first
        std::vector<std::pair<int, int>> v(counts_.begin(), counts_.end());
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        return v;
    }
private:
    double start_ = 0;
    std::map<int, int> counts_;
    std::set<std::string> voters_;
};

// A random effect of `tier`, not one of the last few and not one that needs a vehicle when there's none.
inline int pickEffect(int tier, bool inVehicle, const std::deque<int>& recent, std::mt19937& rng) {
    std::vector<int> pool, fallback;
    for (int e = 0; e < kEffectCount; ++e) {
        if (kEffects[e].tier != tier || (kEffects[e].needsVehicle && !inVehicle)) continue;
        fallback.push_back(e);
        if (std::find(recent.begin(), recent.end(), e) == recent.end()) pool.push_back(e);
    }
    if (pool.empty()) pool = fallback;
    if (pool.empty()) return tier > 1 ? pickEffect(tier - 1, inVehicle, recent, rng) : -1;
    return pool[std::uniform_int_distribution<size_t>(0, pool.size() - 1)(rng)];
}

}  // namespace workshop::live
