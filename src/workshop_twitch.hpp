// Workshop Trainer - a Twitch chat reader for stream mode (1.2.0): bits, subs, gifted subs, raids and !command votes
// from a channel's chat. Read-only and anonymous: it joins the chat as a "justinfan" guest (Twitch's read-only login,
// no account, no token) over Twitch's own WebSocket chat endpoint, wss://irc-ws.chat.twitch.tv, and never sends a
// chat message. The line reading (IRC with Twitch's tags) is free of Windows code, so tests/workshop_twitch_test.cpp
// checks it; the connection is the Client below (WinHTTP), and tools/twitch_probe.cpp runs it from a console.
#pragma once
#include "workshop_live.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace workshop::twitch {

// "https://www.twitch.tv/Name", "@Name", "#name" -> "name"
inline std::string normalizeChannel(std::string s) {
    for (const char* cut : {"https://", "http://", "www.", "m.twitch.tv/", "twitch.tv/"}) {
        const size_t p = s.find(cut);
        if (p != std::string::npos) s.erase(p, std::char_traits<char>::length(cut));
    }
    const size_t slash = s.find('/');
    if (slash != std::string::npos) s.erase(slash);
    std::string out;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') out.push_back(c);
    }
    return out.size() > 25 ? out.substr(0, 25) : out;
}

// Tag values escape ';' ' ' '\' CR LF as \: \s \\ \r \n.
inline std::string unescapeTag(std::string_view v) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] != '\\' || i + 1 >= v.size()) { if (v[i] != '\\') out.push_back(v[i]); continue; }
        const char n = v[++i];
        out.push_back(n == ':' ? ';' : n == 's' ? ' ' : n == 'r' ? '\r' : n == 'n' ? '\n' : n);
    }
    return out;
}

struct Line {
    std::map<std::string, std::string> tags;
    std::string prefix, command;
    std::vector<std::string> params;  // the trailing one (after " :") last
    std::string tag(const char* k) const { auto it = tags.find(k); return it == tags.end() ? std::string() : it->second; }
    int tagInt(const char* k) const { const std::string v = tag(k); return v.empty() ? 0 : std::atoi(v.c_str()); }
    std::string nick() const { const size_t bang = prefix.find('!'); return prefix.substr(0, bang); }
};

// One IRC line (without CR LF): [@tags ][:prefix ]COMMAND [params...][ :trailing]
inline bool parseLine(std::string_view s, Line* out) {
    *out = Line{};
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    if (s.empty()) return false;
    if (s[0] == '@') {
        const size_t sp = s.find(' ');
        if (sp == std::string_view::npos) return false;
        std::string_view tags = s.substr(1, sp - 1);
        s.remove_prefix(sp + 1);
        while (!tags.empty()) {
            const size_t semi = tags.find(';');
            const std::string_view kv = tags.substr(0, semi);
            const size_t eq = kv.find('=');
            if (!kv.empty()) out->tags[std::string(kv.substr(0, eq))] = eq == std::string_view::npos ? std::string() : unescapeTag(kv.substr(eq + 1));
            if (semi == std::string_view::npos) break;
            tags.remove_prefix(semi + 1);
        }
    }
    while (!s.empty() && s[0] == ' ') s.remove_prefix(1);
    if (!s.empty() && s[0] == ':') {
        const size_t sp = s.find(' ');
        if (sp == std::string_view::npos) return false;
        out->prefix = std::string(s.substr(1, sp - 1));
        s.remove_prefix(sp + 1);
    }
    const size_t sp = s.find(' ');
    out->command = std::string(s.substr(0, sp));
    if (out->command.empty()) return false;
    s = sp == std::string_view::npos ? std::string_view() : s.substr(sp + 1);
    while (!s.empty()) {
        if (s[0] == ':') { out->params.emplace_back(s.substr(1)); break; }
        const size_t next = s.find(' ');
        if (next != 0) out->params.emplace_back(s.substr(0, next));
        if (next == std::string_view::npos) break;
        s.remove_prefix(next + 1);
    }
    return true;
}

// What a sub is worth to stream mode, in the same scale as TikTok coins (a tier-1 sub is about $5, 500 bits): a
// sub or a gifted sub sets off a big effect, ten gifted at once a huge one.
inline constexpr int kSubCoins = 500;

inline std::string displayName(const Line& l) {
    std::string n = l.tag("display-name");
    if (n.empty()) n = l.tag("login");
    if (n.empty()) n = l.nick();
    return n.empty() ? std::string("Twitch") : n;
}

// The stream-mode events in one line (most lines have none).
inline std::vector<live::Event> eventsOf(const Line& l) {
    std::vector<live::Event> out;
    live::Event e;
    e.user = displayName(l);
    if (l.command == "PRIVMSG" && l.params.size() >= 2) {
        const int bits = l.tagInt("bits");
        if (bits > 0) {
            e.kind = live::Kind::Gift;
            e.coins = bits;
            e.what = std::to_string(bits) + " bits";
        } else {
            e.kind = live::Kind::Chat;
            e.what = l.params[1];
        }
        out.push_back(std::move(e));
    } else if (l.command == "USERNOTICE") {
        const std::string id = l.tag("msg-id");
        e.kind = live::Kind::Gift;
        if (id == "sub" || id == "resub") {
            e.coins = kSubCoins;
            e.what = "sub";
        } else if (id == "subgift" || id == "anonsubgift") {
            if (!l.tag("msg-param-community-gift-id").empty()) return out;  // one of a batch: counted with the batch
            e.coins = kSubCoins;
            e.what = "gift sub";
        } else if (id == "submysterygift" || id == "anonsubmysterygift") {
            const int n = std::max(1, l.tagInt("msg-param-mass-gift-count"));
            e.coins = kSubCoins * n;
            e.what = "gift sub";
            e.count = n;
        } else if (id == "raid") {
            const int viewers = std::max(1, l.tagInt("msg-param-viewerCount"));
            e.coins = viewers >= 100 ? 1000 : 100;
            e.what = "raid " + std::to_string(viewers);
            if (const std::string from = l.tag("msg-param-displayName"); !from.empty()) e.user = from;
        } else {
            return out;
        }
        out.push_back(std::move(e));
    }
    return out;
}

// Splits what arrived into whole lines; a partial last line stays in `buf` for the next message.
inline std::vector<std::string> takeLines(std::string* buf) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t nl = buf->find('\n', start);
        if (nl == std::string::npos) break;
        std::string line = buf->substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) out.push_back(std::move(line));
        start = nl + 1;
    }
    buf->erase(0, start);
    return out;
}

}  // namespace workshop::twitch

#ifdef _WIN32
#include "workshop_tiktok_client.hpp"  // WinHTTP, widenAscii, kUserAgent

namespace workshop::twitch {

class Client {
public:
    enum State : int { Off, Connecting, Connected, Failed };
    using Sink = std::function<void(live::Event)>;

    // Runs until stop(): call on a thread of its own. Events go to `sink` (from this thread).
    void run(const std::string& channel, Sink sink) {
        channel_ = normalizeChannel(channel);
        stop_ = false;
        int backoff = 5;
        while (!stop_) {
            if (channel_.empty()) { set(Failed, "no Twitch channel set"); return; }
            std::string why;
            const DWORD started = GetTickCount();
            const bool joined = connect(sink, &why);
            if (stop_) break;
            set(Failed, why);
            backoff = joined && GetTickCount() - started > 60000 ? 5 : std::min(backoff * 2, 120);
            sleep(backoff);
        }
        set(Off, "");
    }
    void stop() { stop_ = true; }  // any thread, never blocks: run() ends within a second or two
    int state() const { return state_; }
    std::string detail() const { std::lock_guard<std::mutex> lock(mu_); return detail_; }
    std::string channel() const { return channel_; }
    long long events() const { return events_; }

private:
    std::atomic<int> state_{Off};
    std::atomic<bool> stop_{false};
    std::atomic<long long> events_{0};
    mutable std::mutex mu_;
    std::string detail_, channel_;
    std::mutex wsMu_;
    HINTERNET ws_ = nullptr;

    void set(State s, const std::string& d) {
        std::lock_guard<std::mutex> lock(mu_);
        detail_ = d;
        state_ = s;
    }
    void sleep(int seconds) {
        for (int i = 0; i < seconds * 10 && !stop_; ++i) Sleep(100);
    }
    bool send(const std::string& line) {
        std::lock_guard<std::mutex> lock(wsMu_);
        if (!ws_) return false;
        const std::string msg = line + "\r\n";
        return WinHttpWebSocketSend(ws_, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, const_cast<char*>(msg.data()), DWORD(msg.size())) == NO_ERROR;
    }

    // One connection; returns when it ends. true if the chat was joined.
    bool connect(const Sink& sink, std::string* why) {
        set(Connecting, "");
        using tiktok::widenAscii;
        HINTERNET s = WinHttpOpen(widenAscii(tiktok::kUserAgent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!s) s = WinHttpOpen(widenAscii(tiktok::kUserAgent).c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!s) { *why = "WinHTTP is unavailable"; return false; }
        WinHttpSetTimeouts(s, 10000, 10000, 10000, 45000);  // we ping every 20 s, so 45 s of nothing means it's gone
        HINTERNET c = WinHttpConnect(s, L"irc-ws.chat.twitch.tv", INTERNET_DEFAULT_HTTPS_PORT, 0);
        HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", L"/", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
        bool upgraded = false;
        if (r && WinHttpSetOption(r, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) &&
            WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
            DWORD status = 0, size = sizeof status;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
            if (status == 101) {
                if (HINTERNET w = WinHttpWebSocketCompleteUpgrade(r, 0)) {
                    std::lock_guard<std::mutex> lock(wsMu_);
                    ws_ = w;
                    upgraded = true;
                }
            } else {
                *why = "Twitch refused the chat connection (" + std::to_string(status) + ")";
            }
        } else {
            const DWORD e = GetLastError();
            *why = e == ERROR_WINHTTP_NAME_NOT_RESOLVED ? "no internet connection" : "couldn't reach Twitch chat";
        }
        if (r) WinHttpCloseHandle(r);
        if (!upgraded) {
            if (c) WinHttpCloseHandle(c);
            WinHttpCloseHandle(s);
            return false;
        }

        std::mt19937 rng{std::random_device{}()};
        send("CAP REQ :twitch.tv/tags twitch.tv/commands");
        send("PASS SCHMOOPIIE");  // any password: guests aren't checked
        send("NICK justinfan" + std::to_string(10000 + rng() % 89999));
        send("JOIN #" + channel_);

        // A ping every 20 s keeps answers coming. On stop(), or after 60 s with nothing at all from Twitch, the
        // connection is shut down from here, which ends the blocking receive below at once.
        std::atomic<bool> pinging{true}, quiet{false};
        std::atomic<DWORD> lastHeard{GetTickCount()};
        std::thread pinger([&] {
            int tick = 0;
            while (pinging) {
                Sleep(100);
                if (!pinging) break;
                const bool dead = GetTickCount() - lastHeard > 60000;
                if (stop_ || dead) {
                    quiet = dead && !stop_;
                    std::lock_guard<std::mutex> lock(wsMu_);
                    if (ws_) WinHttpWebSocketShutdown(ws_, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
                    break;
                }
                if (++tick % 200 == 0) send("PING :workshopvi");
            }
        });

        bool joined = false;
        std::string pending;
        std::vector<char> buf(32 * 1024);
        *why = "the chat connection closed";
        bool over = false;
        while (!stop_ && !over) {
            DWORD read = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
            const DWORD err = WinHttpWebSocketReceive(ws_, buf.data(), DWORD(buf.size()), &read, &type);
            if (err != NO_ERROR) { *why = quiet || err == ERROR_WINHTTP_TIMEOUT ? "the chat connection went quiet" : "the chat connection dropped"; break; }
            if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) { *why = quiet ? "the chat connection went quiet" : "Twitch closed the chat connection"; break; }
            lastHeard = GetTickCount();
            pending.append(buf.data(), read);
            if (pending.size() > (size_t(1) << 20)) { *why = "a message was too large"; break; }
            for (const std::string& text : takeLines(&pending)) {
                Line l;
                if (!parseLine(text, &l)) continue;
                if (l.command == "PING") { send("PONG :" + (l.params.empty() ? std::string("tmi.twitch.tv") : l.params.back())); continue; }
                if (l.command == "RECONNECT") { *why = "Twitch asked to reconnect"; over = true; break; }
                if (l.command == "NOTICE" && l.tag("msg-id").find("suspended") != std::string::npos) {
                    *why = "this Twitch channel is suspended";
                    over = true;
                    break;
                }
                if (!joined && (l.command == "ROOMSTATE" || l.command == "366")) {
                    joined = true;
                    set(Connected, "");
                }
                for (live::Event& e : eventsOf(l)) {
                    ++events_;
                    sink(std::move(e));
                }
            }
        }
        pinging = false;
        pinger.join();
        {
            std::lock_guard<std::mutex> lock(wsMu_);
            WinHttpCloseHandle(ws_);
            ws_ = nullptr;
        }
        WinHttpCloseHandle(c);
        WinHttpCloseHandle(s);
        return joined;
    }
};

}  // namespace workshop::twitch
#endif
