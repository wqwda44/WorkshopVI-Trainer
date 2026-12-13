// Stream mode rules (workshop_live.hpp): tiers, chat commands, the queue, votes, picking an effect.
#include "workshop_live.hpp"

#include <iostream>

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; ++g_failures; } } while (0)

using namespace workshop::live;

int main() {
    // tiers by total cost
    CHECK(tierForCoins(1) == 1 && tierForCoins(9) == 1 && tierForCoins(10) == 2 && tierForCoins(99) == 2);
    CHECK(tierForCoins(100) == 3 && tierForCoins(999) == 3 && tierForCoins(1000) == 4 && tierForCoins(30000) == 4);

    // every effect has a tier 1-4, a unique id, and a label unless it's the combo
    for (int i = 0; i < kEffectCount; ++i) {
        CHECK(kEffects[i].tier >= 1 && kEffects[i].tier <= 4);
        CHECK(effectIndex(kEffects[i].id) == i);
        CHECK(std::string(kEffects[i].id) == "mega" || kEffects[i].label[0] != 0);
    }
    for (const char* part : kMegaParts) CHECK(effectIndex(part) >= 0 && kEffects[effectIndex(part)].toggle);
    for (int t = 1; t <= 4; ++t) {
        int n = 0;
        for (const Effect& e : kEffects) n += e.tier == t;
        CHECK(n >= 3);
    }

    // chat commands: Russian, Ukrainian, English, any case, words after it; not tier 4; not without "!"
    CHECK(voteOf("!ураган") == effectIndex("hurricane"));
    CHECK(voteOf("  ! УРАГАН давай") == effectIndex("hurricane"));
    CHECK(voteOf("!Hurricane") == effectIndex("hurricane"));
    CHECK(voteOf("!дощ") == effectIndex("carrain"));
    CHECK(voteOf("!ЇЖАК") == -1);
    CHECK(voteOf("!невагомість") == effectIndex("zerog"));
    CHECK(voteOf("!ЗІРКА") == effectIndex("wanted"));
    CHECK(voteOf("!meteors") == effectIndex("meteors"));
    CHECK(voteOf("!хаос") == -1);  // the combo is gifts only
    CHECK(voteOf("ураган") == -1);
    CHECK(voteOf("!") == -1);
    CHECK(lowerUtf8("ЁЖИК Ґанок ІЇЄ") == "ёжик ганок іїє" || lowerUtf8("ЁЖИК Ґанок ІЇЄ") == "\xD1\x91жик \xD2\x91анок іїє");

    // queue: spacing, the number running, and the cheapest oldest dropped when full
    Scheduler s;
    s.spacing = 3;
    s.maxActive = 2;
    s.cap = 3;
    s.add({1, -1, "a", ""});
    s.add({3, -1, "b", ""});
    s.add({1, -1, "c", ""});
    s.add({2, -1, "d", ""});  // full: drops "a" (tier 1, oldest)
    CHECK(s.waiting() == 3);
    Job j;
    CHECK(s.next(10.0, 0, &j) && j.who == "b");
    CHECK(!s.next(11.0, 0, &j));          // spacing
    CHECK(!s.next(14.0, 2, &j));          // two running
    CHECK(s.next(14.0, 1, &j) && j.who == "c");
    s.add({1, -1, "e", ""});
    s.add({1, -1, "f", ""});              // full of tier 2 / 1 / 1: a tier 1 beyond that is dropped... not, "c" left:
    CHECK(s.waiting() == 3);
    s.add({1, -1, "g", ""});              // full: drops the oldest tier 1 ("e")
    CHECK(s.next(20.0, 0, &j) && j.who == "d");

    // votes: one per viewer, the most named wins after the window
    VoteBox v;
    v.window = 60;
    v.vote("u1", 5, 100);
    v.vote("u1", 6, 101);  // second vote of u1 ignored
    v.vote("u2", 6, 102);
    v.vote("u3", 6, 103);
    CHECK(v.open() && v.left(130) == 30.0);
    CHECK(v.close(150) == -1);  // still open
    CHECK(v.tally().front().first == 6 && v.tally().front().second == 2);
    CHECK(v.close(161) == 6);
    CHECK(!v.open() && v.close(300) == -1);

    // picking: right tier, nothing needing a vehicle on foot, not the recent ones while others are left
    std::mt19937 rng(7);
    std::deque<int> recent;
    for (int i = 0; i < 200; ++i) {
        const int e = pickEffect(4, false, recent, rng);
        CHECK(e >= 0 && kEffects[e].tier == 4 && !kEffects[e].needsVehicle);
        const int f = pickEffect(2, true, recent, rng);
        CHECK(f >= 0 && kEffects[f].tier == 2);
        recent.push_back(f);
        if (recent.size() > 3) recent.pop_front();
        const int g = pickEffect(2, true, recent, rng);
        CHECK(std::find(recent.begin(), recent.end(), g) == recent.end());
    }

    // inbox keeps at most 200
    Inbox in;
    for (int i = 0; i < 250; ++i) in.put(Event{});
    CHECK(in.take().size() == 200 && in.take().empty());

    if (g_failures) std::cerr << g_failures << " checks failed\n";
    return g_failures ? 1 : 0;
}
