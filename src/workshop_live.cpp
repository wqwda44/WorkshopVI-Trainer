// Workshop Trainer - stream mode ("Stream Mode (TikTok & Twitch)"): viewers set off effects in your game.
//
// Set your TikTok username once and switch Stream Mode on: from then on the trainer waits for you to go live and
// connects by itself (workshop_tiktok_client.hpp, on a thread of its own). Gifts set off an effect by what they cost
// (tiers in workshop_live.hpp), every N likes a small one, follows and shares a small one, and "!command" in chat is a
// vote: every window the most named effect wins. Auto-Chaos sets off a random effect on a timer, with or without a
// stream. Effects are the menu's own rows (by label), so they behave exactly as from the menu; toggles are switched
// off again when their time is up, unless you had them on yourself. Nothing here touches saves, money or garages.
#include "kerosene.h"
#include "workshop_achievements.hpp"
#include "workshop_language.hpp"
#include "workshop_live.hpp"
#include "workshop_overlay.hpp"
#include "workshop_tiktok_client.hpp"
#include "workshop_twitch.hpp"

#include <deque>

namespace live {
namespace {
namespace lv = workshop::live;
namespace tt = workshop::tiktok;
namespace tw = workshop::twitch;

// ---- settings (WorkshopTrainer\live.ini) ----
bool g_overlay = false;  // OBS overlay page (1.2.0)
bool g_on = false, g_autoChaos = false, g_votes = true, g_socialEffects = true, g_panel = true, g_paused = false;
int g_autoEvery = 45, g_likesPer = 500, g_voteWindow = 60;
std::string g_handle, g_twitch;

std::wstring iniPath() { return util::dataDir() + L"live.ini"; }
void load() {
    util::Ini ini;
    if (!ini.load(iniPath())) return;
    g_handle = ini.get("tiktok_username");
    g_twitch = tw::normalizeChannel(ini.get("twitch_channel"));
    g_on = ini.geti("stream_mode", 0) != 0;
    g_autoChaos = ini.geti("auto_chaos", 0) != 0;
    g_autoEvery = std::max(20, std::min(300, ini.geti("auto_chaos_every", g_autoEvery)));
    g_votes = ini.geti("chat_votes", 1) != 0;
    g_voteWindow = std::max(20, std::min(180, ini.geti("vote_window", g_voteWindow)));
    g_likesPer = std::max(100, std::min(10000, ini.geti("likes_per_effect", g_likesPer)));
    g_socialEffects = ini.geti("follow_share_effects", 1) != 0;
    g_panel = ini.geti("show_panel", 1) != 0;
    g_overlay = ini.geti("obs_overlay", 0) != 0;
}
void save() {
    util::Ini ini;
    ini.set("tiktok_username", g_handle);
    ini.set("twitch_channel", g_twitch);
    ini.seti("stream_mode", g_on);
    ini.seti("auto_chaos", g_autoChaos);
    ini.seti("auto_chaos_every", g_autoEvery);
    ini.seti("chat_votes", g_votes);
    ini.seti("vote_window", g_voteWindow);
    ini.seti("likes_per_effect", g_likesPer);
    ini.seti("follow_share_effects", g_socialEffects);
    ini.seti("show_panel", g_panel);
    ini.seti("obs_overlay", g_overlay);
    ini.save(iniPath(), "# Workshop Trainer stream mode (written by the menu)\n");
}

// ---- the TikTok reader, on a thread that holds a reference to this DLL until it ends ----
lv::Inbox g_inbox;
tt::Client g_client;
std::atomic<bool> g_running{false};
std::string g_runHandle;

DWORD WINAPI clientThread(LPVOID module) {
    g_client.run(g_runHandle, [](lv::Event e) { g_inbox.put(std::move(e)); });
    g_running = false;
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}
void startClient() {
    if (g_running || g_handle.empty()) return;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&clientThread), &self)) return;
    g_runHandle = g_handle;
    g_running = true;
    HANDLE t = CreateThread(nullptr, 0, clientThread, self, 0, nullptr);
    if (!t) { g_running = false; FreeLibrary(self); return; }
    CloseHandle(t);
    util::log("live: TikTok reader started for @%s", tt::normalizeHandle(g_handle).c_str());
}
void stopClient() {
    if (g_running) g_client.stop();
}

// ---- the Twitch chat reader (1.2.0), the same way ----
tw::Client g_twClient;
std::atomic<bool> g_twRunning{false};
std::string g_twRunChannel;

DWORD WINAPI twitchThread(LPVOID module) {
    g_twClient.run(g_twRunChannel, [](lv::Event e) { g_inbox.put(std::move(e)); });
    g_twRunning = false;
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}
void startTwitch() {
    if (g_twRunning || g_twitch.empty()) return;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&twitchThread), &self)) return;
    g_twRunChannel = g_twitch;
    g_twRunning = true;
    HANDLE t = CreateThread(nullptr, 0, twitchThread, self, 0, nullptr);
    if (!t) { g_twRunning = false; FreeLibrary(self); return; }
    CloseHandle(t);
    util::log("live: Twitch chat reader started for #%s", g_twitch.c_str());
}
void stopTwitch() {
    if (g_twRunning) g_twClient.stop();
}

// ---- effects ----
struct Active { int effect; double until; bool owned; };
std::vector<Active> g_active;
lv::Scheduler g_sched;
lv::VoteBox g_box;
std::deque<int> g_recent;
std::deque<std::string> g_lines;  // what happened, newest last
std::mt19937 g_rng{std::random_device{}()};
double g_nextAuto = 0;
long long g_likeAcc = 0, g_eventsSeen = 0;

std::string ru(const char* s) { return workshop::russian(s); }
std::string effectName(int e) { return e < 0 ? "?" : lv::kEffects[e].label[0] ? ru(lv::kEffects[e].label) : ru("Chaos Combo"); }
void line(const std::string& s) {
    g_lines.push_back(s);
    while (g_lines.size() > 4) g_lines.pop_front();
}

// The menu row an effect runs: of the right kind (a toggle with its switch for a toggle, an action with its
// function for an action), the original rather than a Favorites / Quick Actions / search copy, not marked N/A.
// The kind matters: a copy of a toggle in search results is an action row with the same label and no switch, and
// taking it for the toggle read through a null pointer (1.1.0, the first Big Gift test).
ui::Item* rowOf(const char* label, bool toggle) {
    ui::Item* copy = nullptr;
    for (int m = 0; m < ui::menuCount(); ++m)
        for (ui::Item& it : ui::get(m).items) {
            if (it.label != label || it.badge == ui::Badge::NA) continue;
            if (toggle ? (it.type != ui::Type::Toggle || !it.b) : (it.type != ui::Type::Action || !it.fn)) continue;
            if (it.originMenu < 0) return &it;
            if (!copy) copy = &it;
        }
    return copy;
}

int runningTimed() {
    int n = 0;
    for (const Active& a : g_active) n += lv::kEffects[a.effect].toggle && a.owned;
    return n;
}

// Starts one effect for `seconds` (a toggle's own length when 0). false if the menu row isn't there.
bool startEffect(int e, int seconds, double now) {
    const lv::Effect& fx = lv::kEffects[e];
    ui::Item* row = rowOf(fx.label, fx.toggle);
    if (!row) { util::log("live: no usable menu row for %s", fx.label); return false; }
    if (!fx.toggle) {
        if (!row->fn) return false;
        row->fn();
        g_active.push_back({e, now + 4.0, false});  // shown for a moment
        return true;
    }
    const int len = seconds > 0 ? seconds : fx.seconds;
    for (Active& a : g_active)
        if (a.effect == e && a.owned) { a.until = std::max(a.until, now + len); return true; }  // already ours: longer
    if (!row->b) return false;
    if (*row->b) {  // you had it on yourself: leave it to you
        g_active.push_back({e, now + 4.0, false});
        return true;
    }
    *row->b = true;
    if (row->fn) row->fn();
    if (len > 0) g_active.push_back({e, now + len, true});
    else g_active.push_back({e, now + 4.0, false});  // ends by itself (Speed Bomb)
    return true;
}

void endEffect(const Active& a) {
    if (!a.owned) return;
    ui::Item* row = rowOf(lv::kEffects[a.effect].label, true);
    if (!row || !row->b || !*row->b) return;
    *row->b = false;
    if (row->fn) row->fn();
}

void endAll() {
    for (const Active& a : g_active) endEffect(a);
    g_active.clear();
    g_sched.clear();
}

void startJob(const lv::Job& j, double now) {
    const bool inVehicle = game::vehicle().valid();
    int e = j.effect;
    if (e >= 0 && lv::kEffects[e].needsVehicle && !inVehicle) e = -1;
    bool ok = false;
    std::deque<int> tried = g_recent;
    // An effect this game build can't run (its row is N/A) gives way to another of the same tier: the gift still counts.
    for (int attempt = 0; attempt < 4 && !ok; ++attempt) {
        if (e < 0) e = lv::pickEffect(j.tier, inVehicle, tried, g_rng);
        if (e < 0) return;
        if (std::string_view(lv::kEffects[e].id) == "mega") {
            for (const char* part : lv::kMegaParts) ok |= startEffect(lv::effectIndex(part), lv::kEffects[e].seconds, now);
            if (ok) g_active.push_back({e, now + lv::kEffects[e].seconds, false});
        } else {
            ok = startEffect(e, 0, now);
        }
        if (!ok) { tried.push_back(e); e = -1; }
    }
    if (!ok) return;
    achievements::add(workshop::ach::Stat::ChaosEffects);
    g_recent.push_back(e);
    while (g_recent.size() > 3) g_recent.pop_front();
    line(j.why.empty() ? util::fmt("%s -> %s", j.who.c_str(), effectName(e).c_str())
                       : util::fmt("%s: %s -> %s", j.who.c_str(), j.why.c_str(), effectName(e).c_str()));
}

void take(const lv::Event& ev, double now) {
    ++g_eventsSeen;
    switch (ev.kind) {
    case lv::Kind::Gift: {
        const std::string what = ev.count > 1 ? util::fmt("%s x%d", ev.what.c_str(), ev.count) : ev.what;
        g_sched.add({lv::tierForCoins(ev.coins), -1, ev.user, what});
        break;
    }
    case lv::Kind::Likes:
        g_likeAcc += ev.count;
        while (g_likeAcc >= g_likesPer) {
            g_likeAcc -= g_likesPer;
            g_sched.add({1, -1, ru("Likes"), util::fmt("%d", g_likesPer)});
        }
        break;
    case lv::Kind::Follow:
    case lv::Kind::Share:
        if (g_socialEffects) g_sched.add({1, -1, ev.user, ru(ev.kind == lv::Kind::Follow ? "follow" : "share")});
        else line(util::fmt(ru(ev.kind == lv::Kind::Follow ? "%s followed" : "%s shared the stream").c_str(), ev.user.c_str()));
        break;
    case lv::Kind::Chat:
        if (g_votes) g_box.vote(ev.user, lv::voteOf(ev.what), now);
        break;
    default:
        g_sched.add({ev.tier ? ev.tier : lv::tierForCoins(ev.coins), ev.effect, ev.user, ev.what});
        break;
    }
}

int autoTier() {
    const int r = std::uniform_int_distribution<int>(1, 100)(g_rng);
    return r <= 50 ? 1 : r <= 85 ? 2 : 3;
}

std::string twitchConnection() {
    if (g_twitch.empty()) return ru("not set");
    if (!g_on) return ru("Off");
    switch (g_twClient.state()) {
    case tw::Client::Connecting: return ru("Connecting...");
    case tw::Client::Connected: return ru("Connected");
    case tw::Client::Failed: {
        const std::string d = g_twClient.detail();
        return ru("Reconnecting: ") + (d.empty() ? std::string("?") : ru(d.c_str()));
    }
    default: return ru("Starting...");
    }
}

std::string connection() {
    if (g_handle.empty()) return g_twitch.empty() ? ru("Set your TikTok username") : ru("not set");
    if (!g_on) return ru("Off");
    switch (g_client.state()) {
    case tt::Client::Looking: return ru("Looking up @") + tt::normalizeHandle(g_handle);
    case tt::Client::Offline: return ru("Waiting for you to go live");
    case tt::Client::Connecting: return ru("Connecting...");
    case tt::Client::Connected: return ru("Connected");
    case tt::Client::Failed: {
        const std::string d = g_client.detail();
        return ru("Reconnecting: ") + (d.empty() ? std::string("?") : ru(d.c_str()));
    }
    default: return ru("Starting...");
    }
}

void test(int tier, const char* what) {
    lv::Event e;
    e.kind = lv::Kind::Test;
    e.user = ru("Test");
    e.what = ru(what);
    e.tier = tier;
    g_inbox.put(e);
}
}  // namespace

namespace {
bool g_faulted = false;
void tickBody(double now);
// SEH around the frame's work: a fault in an effect (a menu row behaving unexpectedly) pauses stream mode and is
// logged, instead of taking the whole trainer down. No C++ objects here (__try needs a function without unwinding).
bool guardedTick(double now) {
    __try {
        tickBody(now);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

void tick(double now) {
    if (g_faulted) return;
    if (!guardedTick(now)) {
        g_faulted = true;
        g_paused = true;
        util::log("live: an effect faulted; stream mode is paused until the game restarts");
        util::notify("Stream mode hit an error and is paused until the game restarts (details in the log)");
    }
}

namespace {
void tickBody(double now) {
    for (const lv::Event& e : g_inbox.take()) take(e, now);
    if (g_on && !g_handle.empty() && !g_running) startClient();
    if (!g_on && g_running) stopClient();
    if (g_on && !g_twitch.empty() && !g_twRunning) startTwitch();
    if (!g_on && g_twRunning) stopTwitch();
    if (g_overlay && !workshop::overlay::running()) {
        static double nextTry = 0;
        if (now >= nextTry) {
            nextTry = now + 30.0;
            if (!workshop::overlay::start()) util::notify("OBS overlay: no free port (7781-7790)");
        }
    }
    if (!g_overlay && workshop::overlay::running()) workshop::overlay::stop();
    if (g_votes) {
        const int winner = g_box.close(now);
        if (winner >= 0) g_sched.add({lv::kEffects[winner].tier, winner, ru("Chat"), ru("vote")});
    }
    if (g_autoChaos) {
        if (g_nextAuto == 0) g_nextAuto = now + g_autoEvery;
        if (now >= g_nextAuto) {
            g_nextAuto = now + g_autoEvery;
            if (!g_paused) g_sched.add({autoTier(), -1, ru("Auto-Chaos"), ""});
        }
    } else {
        g_nextAuto = 0;
    }
    for (auto it = g_active.begin(); it != g_active.end();) {
        if (now < it->until) { ++it; continue; }
        endEffect(*it);
        it = g_active.erase(it);
    }
    const Ped me = game::me();
    if (g_paused || !game::exists(me) || PED::IS_PED_DEAD_OR_DYING(me, TRUE) || ui::textInputActive()) return;
    lv::Job j;
    if (g_sched.next(now, runningTimed(), &j)) startJob(j, now);
}

}  // namespace

std::vector<std::pair<std::string, uint32_t>> panelRows(double now) {
    std::vector<std::pair<std::string, uint32_t>> rows;
    const uint32_t red = 0xFF3B5CFF, dim = 0xC8C2DDFF, white = 0xFFFFFFFF;
    if (g_on) {
        if (!g_handle.empty() || g_twitch.empty()) rows.push_back({std::string("\xE2\x80\xA2 ") + ru("LIVE") + "  TikTok: " + connection(), red});
        if (!g_twitch.empty()) rows.push_back({std::string("\xE2\x80\xA2 ") + ru("LIVE") + "  Twitch: " + twitchConnection(), 0xA970FFFF});
    }
    else if (g_autoChaos) rows.push_back({std::string("\xE2\x80\xA2 ") + ru("AUTO-CHAOS"), red});
    if (g_paused) rows.push_back({ru("Paused"), 0xFFB547FF});
    if (g_autoChaos && g_nextAuto > 0)
        rows.push_back({util::fmt(ru("Next random effect in %.0f s").c_str(), std::max(0.0, g_nextAuto - now)), dim});
    for (const Active& a : g_active) {
        if (lv::kEffects[a.effect].toggle && !a.owned) continue;
        if (!lv::kEffects[a.effect].toggle && std::string_view(lv::kEffects[a.effect].id) != "mega") continue;
        rows.push_back({util::fmt("> %s  %.0f %s", effectName(a.effect).c_str(), std::max(0.0, a.until - now), ru("s").c_str()), white});
    }
    if (g_sched.waiting()) rows.push_back({util::fmt(ru("Waiting: %d").c_str(), int(g_sched.waiting())), dim});
    if (g_votes && g_box.open()) {
        std::string v = util::fmt(ru("Vote %.0f s:").c_str(), g_box.left(now));
        int n = 0;
        for (const auto& kv : g_box.tally()) {
            if (n++ == 3) break;
            v += util::fmt("  !%s %d", lv::kEffects[kv.first].id, kv.second);
        }
        rows.push_back({v, 0x8FE3FFFF});
    }
    for (const std::string& l : g_lines) rows.push_back({l, dim});
    return rows;
}

// The panel as text in WorkshopTrainer\live_panel.txt, once a second while it changes: OBS can show it with a
// "Text (GDI+)" source reading from that file, for streams that capture only the game.
void writePanelFile(const std::vector<std::pair<std::string, uint32_t>>& rows, double now) {
    static double next = 0;
    static std::string last;
    if (now < next) return;
    next = now + 1.0;
    std::string text;
    for (const auto& r : rows) text += r.first + "\r\n";
    if (text == last) return;
    last = text;
    FILE* f = _wfopen((util::dataDir() + L"live_panel.txt").c_str(), L"wb");
    if (!f) return;
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

// The OBS overlay page gets the panel twice a second (empty when there's nothing to show).
void publishOverlay(double now) {
    static double next = 0;
    if (now < next) return;
    next = now + 0.5;
    const bool any = g_on || g_autoChaos || !g_active.empty();
    workshop::overlay::publish(workshop::overlay::panelJson(any ? panelRows(now) : std::vector<std::pair<std::string, uint32_t>>{}));
}

bool copyToClipboard(const std::string& text) {
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    bool ok = false;
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1)) {
        if (char* p = static_cast<char*>(GlobalLock(h))) {
            memcpy(p, text.c_str(), text.size() + 1);
            GlobalUnlock(h);
            ok = SetClipboardData(CF_TEXT, h) != nullptr;
        }
        if (!ok) GlobalFree(h);
    }
    CloseClipboard();
    return ok;
}

std::string overlayAddress() {
    const int port = workshop::overlay::port();
    return port ? util::fmt("http://127.0.0.1:%d/", port) : std::string();
}

void draw() {
    if (g_overlay && workshop::overlay::running()) publishOverlay(util::now());
    if (!g_panel || (!g_on && !g_autoChaos && g_active.empty())) return;
    const double now = util::now();
    const auto rows = panelRows(now);
    writePanelFile(rows, now);
    const float w = ui::PX(380), lh = ui::PY(24), x = 1.f - w - ui::PX(18), y = 0.16f;
    const float h = lh * float(rows.size()) + ui::PY(12);
    ui::rect(x, y, w, h, 0x0A0713D0);
    ui::rect(x, y, ui::PX(3), h, 0xFF3B5CFF);
    for (size_t i = 0; i < rows.size(); ++i)
        ui::text(rows[i].first, x + ui::PX(14), y + ui::PY(6) + lh * (float(i) + 0.5f), i == 0 ? 0.022f : 0.019f, rows[i].second, 0);
}

void reset() {
    endAll();
    g_box = lv::VoteBox{};
    g_box.window = g_voteWindow;
}

void shutdown() {
    endAll();
    stopClient();
    stopTwitch();
    workshop::overlay::stop();
}

int buildMenu() {
    load();
    g_box.window = g_voteWindow;
    const int id = ui::create("Stream Mode (TikTok & Twitch)");
    auto persist = [] { save(); };
    ui::get(id)
        .toggle("Stream Mode", &g_on, "Viewers of your TikTok LIVE set off effects in your game. Switch it on once: from then on the "
                "trainer waits for you to go live and connects by itself, every time the game starts.", [] {
                    save();
                    if (!g_on) endAll();
                    else if (g_handle.empty() && g_twitch.empty()) util::notify("Set your TikTok username or Twitch channel first");
                })
        .action("TikTok Username", "Your TikTok handle (the @name in your profile link). Only public stream events are read: no login, "
                "nothing is posted.", [] {
                    ui::textInput("TikTok username (without @):", g_handle, [](const std::string& s) {
                        g_handle = tt::normalizeHandle(s);
                        save();
                        stopClient();
                        util::notify(g_handle.empty() ? "TikTok username cleared" : "TikTok username saved");
                    });
                })
        .val([] { return g_handle.empty() ? ru("not set") : "@" + tt::normalizeHandle(g_handle); })
        .info("Connection", "Waiting for you to go live, connected, or why it's reconnecting.", [] { return connection(); })
        .action("Twitch Channel", "Your Twitch channel name (the end of twitch.tv/...). Its chat is read as a guest: no login, no "
                "token, nothing is posted. Works together with TikTok when you stream to both.", [] {
                    ui::textInput("Twitch channel:", g_twitch, [](const std::string& s) {
                        g_twitch = tw::normalizeChannel(s);
                        save();
                        stopTwitch();
                        util::notify(g_twitch.empty() ? "Twitch channel cleared" : "Twitch channel saved");
                    });
                })
        .val([] { return g_twitch.empty() ? ru("not set") : g_twitch; })
        .info("Twitch Connection", "Connected to your Twitch chat, or why it's reconnecting.", [] { return twitchConnection(); })
        .info("How Twitch Works", "Bits work like gifts: 1-9 a small effect, 10-99 a medium one, 100-999 a big one, 1000+ a huge "
              "one. A sub, resub or gifted sub sets off a big effect, 10 gifted subs at once a huge one; a raid a big one (100+ "
              "viewers: huge). !commands in chat vote, as on TikTok.", [] { return std::string("bits / subs / raids"); })
        .info("Events Received", "Gifts, likes, chat messages, follows and shares read from the stream since the game started.",
              [] { return util::fmt("%lld", g_eventsSeen); })
        .info("How Gifts Work", "What a gift costs in coins (all of a combo) picks the effect: 1-9 coins a small one (cars thrown, "
              "bouncy cars, ped rain...), 10-99 a medium one (meteors, car rain, Florida Man, +1 star...), 100-999 a big one "
              "(hurricane, enemies, road rage, zero-G...), 1000+ a huge one (the chaos combo, Speed Bomb, ejector seat).",
              [] { return std::string("1 / 10 / 100 / 1000"); })
        .toggle("Chat Votes", &g_votes, "Viewers type !command in chat (!ураган, !дождь, !метеор, !враги, !хил...; Russian, Ukrainian or "
                "English): every vote window the most named effect wins. One vote per viewer per window.", persist)
        .integer("Vote Window", &g_voteWindow, 20, 180, 10, "%d s", "How long a vote runs.", [] { g_box.window = g_voteWindow; save(); })
        .integer("Likes per Effect", &g_likesPer, 100, 10000, 100, "%d", "Every this many likes sets off a small effect.", persist)
        .toggle("Follows & Shares Set Off Effects", &g_socialEffects, "A follow or a share sets off a small effect. Off: they're only "
                "shown on the panel.", persist)
        .toggle("Auto-Chaos", &g_autoChaos, "A random effect on a timer, with or without a stream: half small, a third medium, the "
                "rest big.", persist)
        .integer("Auto-Chaos Every", &g_autoEvery, 20, 300, 5, "%d s", "Time between two random effects.", persist)
        .toggle("Show Stream Panel", &g_panel, "The panel on the right: the connection, effects running with their time left, the "
                "vote and who set off what. It shows even in Clean Recording Mode. Viewers see it when the stream captures the screen "
                "(not Game Capture) and Hide From Capture (ESP & Radar) is off; for Game Capture, add WorkshopTrainer\\live_panel.txt "
                "as a text source (OBS: Text (GDI+), Read from file).", persist)
        .toggle("OBS Overlay", &g_overlay, "The stream panel as a web page for OBS: add a Browser source with the address "
                "below (width 700, height 500). Works with Game Capture, transparent background, only on this PC.", [] {
                    save();
                    if (!g_overlay) workshop::overlay::stop();
                })
        .action("Copy Overlay Address", "Copies the OBS overlay address, to paste into a Browser source's URL.", [] {
            const std::string a = overlayAddress();
            if (a.empty()) return util::notify("Switch OBS Overlay on first");
            util::notify(copyToClipboard(a) ? "Overlay address copied: %s" : "Overlay address: %s", a.c_str());
        })
        .val([] { const std::string a = overlayAddress(); return a.empty() ? ru("Off") : a; })
        .toggle("Pause", &g_paused, "Holds new effects (they wait in line); running ones finish.")
        .action("Stop Stream Effects", "Switches off every effect the stream started and empties the line.", [] {
            endAll();
            util::notify("Stream effects stopped");
        })
        .action("Test: Small Gift", "Sets off what a 1-9 coin gift would, to try it without a stream.", [] { test(1, "Rose"); })
        .action("Test: Medium Gift", "Sets off what a 10-99 coin gift would.", [] { test(2, "Doughnut"); })
        .action("Test: Big Gift", "Sets off what a 100-999 coin gift would.", [] { test(3, "Confetti"); })
        .action("Test: Huge Gift", "Sets off what a 1000+ coin gift would.", [] { test(4, "Lion"); });
    return id;
}

}  // namespace live
