// Twitch chat reading (workshop_twitch.hpp): IRC lines with tags, bits, subs, gifted subs, raids, chat votes, channels.
#include "workshop_twitch.hpp"

#include <iostream>

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; ++g_failures; } } while (0)

using namespace workshop::twitch;
namespace lv = workshop::live;

static std::vector<lv::Event> eventsIn(const std::string& raw) {
    Line l;
    if (!parseLine(raw, &l)) return {};
    return eventsOf(l);
}

int main() {
    // channel names
    CHECK(normalizeChannel("https://www.twitch.tv/Some_Streamer") == "some_streamer");
    CHECK(normalizeChannel("@Name") == "name" && normalizeChannel("#name ") == "name");
    CHECK(normalizeChannel("twitch.tv/abc/videos") == "abc");
    CHECK(normalizeChannel("") == "");

    // tag escapes
    CHECK(unescapeTag("a\\sb\\:c\\\\d") == "a b;c\\d");

    // a plain line: prefix, command, params, trailing
    Line l;
    const std::string join = ":justinfan1!justinfan1@justinfan1.tmi.twitch.tv JOIN #chan";
    CHECK(parseLine(join, &l) && l.command == "JOIN" && l.params.size() == 1 && l.params[0] == "#chan" && l.nick() == "justinfan1");
    CHECK(parseLine("PING :tmi.twitch.tv\r\n", &l) && l.command == "PING" && l.params.size() == 1 && l.params[0] == "tmi.twitch.tv");
    CHECK(!parseLine("", &l) && !parseLine("@a=b", &l));

    // chat: a vote in Russian, the display name with a space escaped
    const std::string chat = "@badge-info=;display-name=Big\\sFan;user-id=1 :bigfan!bigfan@bigfan.tmi.twitch.tv PRIVMSG #chan :!ураган давай";
    auto ev = eventsIn(chat);
    CHECK(ev.size() == 1 && ev[0].kind == lv::Kind::Chat && ev[0].user == "Big Fan" && lv::voteOf(ev[0].what) == lv::effectIndex("hurricane"));

    // bits: a gift by amount
    const std::string cheer = "@bits=250;display-name=Cheery :cheery!cheery@cheery.tmi.twitch.tv PRIVMSG #chan :Cheer250 go";
    ev = eventsIn(cheer);
    CHECK(ev.size() == 1 && ev[0].kind == lv::Kind::Gift && ev[0].coins == 250 && lv::tierForCoins(ev[0].coins) == 3);

    // a sub and a resub: big
    const std::string sub = "@msg-id=sub;display-name=Subby;login=subby :tmi.twitch.tv USERNOTICE #chan";
    ev = eventsIn(sub);
    CHECK(ev.size() == 1 && ev[0].kind == lv::Kind::Gift && lv::tierForCoins(ev[0].coins) == 3 && ev[0].user == "Subby");
    const std::string resub = "@msg-id=resub;display-name=Again :tmi.twitch.tv USERNOTICE #chan :6 months!";
    CHECK(eventsIn(resub).size() == 1);

    // ten gifted at once: huge, and the ten single gift notices of that batch don't count again
    const std::string mystery = "@msg-id=submysterygift;msg-param-mass-gift-count=10;display-name=Santa :tmi.twitch.tv USERNOTICE #chan";
    ev = eventsIn(mystery);
    CHECK(ev.size() == 1 && ev[0].count == 10 && lv::tierForCoins(ev[0].coins) == 4);
    const std::string batchGift = "@msg-id=subgift;msg-param-community-gift-id=123;display-name=Santa :tmi.twitch.tv USERNOTICE #chan";
    CHECK(eventsIn(batchGift).empty());
    const std::string singleGift = "@msg-id=subgift;display-name=Kind :tmi.twitch.tv USERNOTICE #chan";
    CHECK(eventsIn(singleGift).size() == 1);

    // raids: big, huge from 100 viewers; named after the raider
    const std::string raid = "@msg-id=raid;msg-param-displayName=Raider;msg-param-viewerCount=150;login=raider :tmi.twitch.tv USERNOTICE #chan";
    ev = eventsIn(raid);
    CHECK(ev.size() == 1 && ev[0].user == "Raider" && lv::tierForCoins(ev[0].coins) == 4);
    const std::string smallRaid = "@msg-id=raid;msg-param-viewerCount=5 :tmi.twitch.tv USERNOTICE #chan";
    ev = eventsIn(smallRaid);
    CHECK(ev.size() == 1 && lv::tierForCoins(ev[0].coins) == 3);

    // other notices and commands: nothing
    CHECK(eventsIn("@msg-id=announcement :tmi.twitch.tv USERNOTICE #chan :hi").empty());
    CHECK(eventsIn(":tmi.twitch.tv 366 justinfan1 #chan :End of /NAMES list").empty());

    // lines split across messages
    std::string buf = "PING :a\r\n:x PRIVMSG #c :hel";
    auto lines = takeLines(&buf);
    CHECK(lines.size() == 1 && lines[0] == "PING :a" && buf == ":x PRIVMSG #c :hel");
    buf += "lo\r\n";
    lines = takeLines(&buf);
    CHECK(lines.size() == 1 && lines[0] == ":x PRIVMSG #c :hello" && buf.empty());

    if (g_failures) { std::cerr << g_failures << " check(s) failed\n"; return 1; }
    std::cout << "twitch: all checks passed\n";
    return 0;
}
