// Workshop Trainer - a TikTok LIVE reader: finds the creator's room, waits until they go live, connects and turns
// gifts, likes, chat, follows and shares into stream-mode events. Read-only: no login, nothing is ever sent to the
// stream, and the only data sent anywhere is the creator's public handle / room id.
//
// The connection follows TikTok-Live-Connector 2.6 (zerodytrash, AGPL-3.0; protocol facts only, no code copied):
//   1. https://www.tiktok.com/api-live/user/room/?uniqueId=... -> room id and live status (TikTok's own web API)
//   2. https://api.eulerstream.com/webcast/rooms/<room>/connect -> a signed first fetch (protobuf), its cookie
//      (x-set-tt-cookie) and the push server; Euler Stream signs it for free by room id, without an API key
//   3. the push server over WebSocket: send im_enter_room, a heartbeat every 10 s, an ack where asked
// Windows only (WinHTTP); free of game code, so tools/tiktok_probe.cpp runs it from a console.
#pragma once
#include "workshop_tiktok_proto.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>

namespace workshop::tiktok {

inline constexpr const char* kUserAgent =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

inline std::string urlEncode(std::string_view s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(char(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

// "@name", "https://www.tiktok.com/@name/live", " name " -> "name"
inline std::string normalizeHandle(std::string s) {
    for (const char* cut : {"https://", "http://", "www.tiktok.com/", "tiktok.com/", "/live"}) {
        const size_t p = s.find(cut);
        if (p != std::string::npos) s.erase(p, std::strlen(cut));
    }
    s.erase(std::remove_if(s.begin(), s.end(), [](char c) { return c == '@' || c == ' ' || c == '/' || c == '\t'; }), s.end());
    return s;
}

inline std::wstring widenAscii(std::string_view s) { return std::wstring(s.begin(), s.end()); }

struct HttpResult {
    DWORD status = 0;
    std::string body;
    std::map<std::string, std::string> headers;  // only the ones asked for
};

// One HTTPS GET. Headers in `want` (lower case) are returned when present.
inline bool httpsGet(const std::string& url, const std::wstring& extraHeaders, std::initializer_list<const char*> want, HttpResult* out,
                     std::string* why) {
    const std::wstring wurl = widenAscii(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;
    wchar_t host[256] = {};
    std::wstring pathBuf(url.size() + 1, L'\0'), extra(url.size() + 1, L'\0');
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = pathBuf.data();
    uc.dwUrlPathLength = DWORD(pathBuf.size());
    uc.lpszExtraInfo = extra.data();
    uc.dwExtraInfoLength = DWORD(extra.size());
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) { *why = "bad address"; return false; }
    const std::wstring object = std::wstring(uc.lpszUrlPath, uc.dwUrlPathLength) + std::wstring(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    HINTERNET s = WinHttpOpen(widenAscii(kUserAgent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(widenAscii(kUserAgent).c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) { *why = "WinHTTP is unavailable"; return false; }
    WinHttpSetTimeouts(s, 10000, 10000, 10000, 20000);
    DWORD decompress = WINHTTP_DECOMPRESSION_FLAG_ALL;
    WinHttpSetOption(s, WINHTTP_OPTION_DECOMPRESSION, &decompress, sizeof decompress);
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    bool ok = false;
    if (!r) {
        *why = "couldn't connect";
    } else if (!WinHttpSendRequest(r, extraHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : extraHeaders.c_str(), DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
               !WinHttpReceiveResponse(r, nullptr)) {
        const DWORD e = GetLastError();
        *why = e == ERROR_WINHTTP_TIMEOUT ? "no answer (timed out)" : e == ERROR_WINHTTP_NAME_NOT_RESOLVED ? "no internet connection"
                                                                                                           : "the request failed (" + std::to_string(e) + ")";
    } else {
        DWORD size = sizeof out->status;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &out->status, &size, WINHTTP_NO_HEADER_INDEX);
        for (const char* name : want) {
            const std::wstring wname = widenAscii(name);
            DWORD len = 0;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_CUSTOM, wname.c_str(), WINHTTP_NO_OUTPUT_BUFFER, &len, WINHTTP_NO_HEADER_INDEX);
            if (!len) continue;
            std::wstring v(len / sizeof(wchar_t) + 1, L'\0');
            if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CUSTOM, wname.c_str(), v.data(), &len, WINHTTP_NO_HEADER_INDEX)) {
                v.resize(len / sizeof(wchar_t));
                std::string ascii;  // cookies and ids are ASCII
                for (const wchar_t wc : v) ascii.push_back(wc < 128 ? static_cast<char>(wc) : '?');
                out->headers[name] = ascii;
            }
        }
        ok = true;
        for (;;) {
            DWORD avail = 0, read = 0;
            if (!WinHttpQueryDataAvailable(r, &avail) || !avail) break;
            if (out->body.size() + avail > (size_t(8) << 20)) { ok = false; *why = "answer too large"; break; }
            const size_t at = out->body.size();
            out->body.resize(at + avail);
            if (!WinHttpReadData(r, &out->body[at], avail, &read)) { ok = false; *why = "the answer broke off"; break; }
            out->body.resize(at + read);
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}

class Client {
public:
    enum State : int { Off, Looking, Offline, Connecting, Connected, Failed };
    using Sink = std::function<void(live::Event)>;

    // Runs until stop(): call on a thread of its own. Events go to `sink` (from this thread).
    void run(const std::string& handle, Sink sink) {
        handle_ = normalizeHandle(handle);
        stop_ = false;
        int backoff = 5;
        while (!stop_) {
            if (handle_.empty()) { set(Failed, "no TikTok username set"); return; }
            set(Looking, "");
            HttpResult lookup;
            std::string why;
            RoomLookup room;
            const std::string url = "https://www.tiktok.com/api-live/user/room/?aid=1988&app_name=tiktok_web&device_platform=web_pc"
                                    "&app_language=en&browser_language=en-US&sourceType=54&uniqueId=" + urlEncode(handle_);
            if (!httpsGet(url, L"Accept: application/json\r\n", {}, &lookup, &why) || lookup.status != 200 || !readRoomLookup(lookup.body, &room, &why)) {
                if (why.empty()) why = "TikTok answered " + std::to_string(lookup.status);
                set(Failed, why);
                sleep(backoff);
                backoff = std::min(backoff * 2, 120);
                continue;
            }
            if (!room.live() || room.roomId.empty()) {
                set(Offline, "");
                sleep(30);
                continue;
            }
            const DWORD started = GetTickCount();
            const bool connected = connect(room.roomId, sink, &why);
            if (stop_) break;
            set(Failed, why);
            // A connection that lived a while gets a quick retry; one that failed straight away backs off.
            backoff = connected && GetTickCount() - started > 60000 ? 5 : std::min(backoff * 2, 120);
            sleep(why.find("rate") != std::string::npos ? std::max(backoff, 120) : backoff);
        }
        set(Off, "");
    }
    // Any thread, never blocks: run() ends within about 10 s (the server answers every heartbeat, and the receive
    // loop checks the flag after each frame).
    void stop() { stop_ = true; }
    int state() const { return state_; }
    std::string detail() const { std::lock_guard<std::mutex> lock(mu_); return detail_; }
    std::string handle() const { return handle_; }
    long long events() const { return events_; }

private:
    std::atomic<int> state_{Off};
    std::atomic<bool> stop_{false};
    std::atomic<long long> events_{0};
    mutable std::mutex mu_;
    std::string detail_, handle_;
    std::mutex wsMu_;  // guards ws_ and sends
    HINTERNET ws_ = nullptr;

    void set(State s, const std::string& d) {
        std::lock_guard<std::mutex> lock(mu_);
        detail_ = d;
        state_ = s;
    }
    void sleep(int seconds) {
        for (int i = 0; i < seconds * 10 && !stop_; ++i) Sleep(100);
    }
    bool send(const std::string& frame) {
        std::lock_guard<std::mutex> lock(wsMu_);
        if (!ws_) return false;
        return WinHttpWebSocketSend(ws_, WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE, const_cast<char*>(frame.data()), DWORD(frame.size())) == NO_ERROR;
    }

    // One connection to the room; returns when it ends. true if it got as far as the WebSocket.
    bool connect(const std::string& roomId, const Sink& sink, std::string* why) {
        set(Connecting, "");
        HttpResult signedFetch;
        const std::string url = "https://api.eulerstream.com/webcast/rooms/" + urlEncode(roomId) + "/connect?client=workshopvi-trainer"
                                "&client_enter=true&platform=web&user_agent=" + urlEncode(kUserAgent);
        if (!httpsGet(url, L"Accept: application/protobuf,application/json\r\n", {"x-set-tt-cookie", "x-room-id"}, &signedFetch, why)) return false;
        if (signedFetch.status == 429) { *why = "the signing service's rate limit was reached; waiting"; return false; }
        if (signedFetch.status != 200) {
            *why = "the signing service answered " + std::to_string(signedFetch.status);
            return false;
        }
        FetchResult first;
        if (!readFetchResult(signedFetch.body, &first) || first.cursor.empty() || first.pushServer.empty()) {
            *why = "unexpected answer from the signing service";
            return false;
        }
        std::string room = roomId;
        if (auto it = signedFetch.headers.find("x-room-id"); it != signedFetch.headers.end() && !it->second.empty()) room = it->second;
        std::string cookie;
        if (auto it = signedFetch.headers.find("x-set-tt-cookie"); it != signedFetch.headers.end()) cookie = it->second.substr(0, it->second.find(';'));

        std::mt19937_64 rng{std::random_device{}()};
        std::string query = "version_code=180800&aid=1988&app_language=en-US&app_name=tiktok_web&browser_platform=Win32"
                            "&browser_language=en-US&browser_name=Mozilla&browser_version=" + urlEncode(std::string(kUserAgent).substr(8)) +
                            "&browser_online=true&cookie_enabled=true&tz_name=" + urlEncode("Europe/Moscow") +
                            "&device_platform=web&identity=audience&live_id=12&webcast_language=en&ws_direct=0&sup_ws_ds_opt=1"
                            "&update_version_code=2.0.0&did_rule=3&screen_height=1080&screen_width=1920&heartbeat_duration=0"
                            "&resp_content_type=protobuf&history_comment_count=6&client_enter=1&last_rtt=" + std::to_string(100 + rng() % 100) +
                            "&compress=gzip&room_id=" + urlEncode(room) + "&internal_ext=" + urlEncode(first.internalExt) +
                            "&cursor=" + urlEncode(first.cursor);
        for (const auto& kv : first.routeParams)
            if (!kv.second.empty()) query += "&" + urlEncode(kv.first) + "=" + urlEncode(kv.second);
        query += "&version_code=270000";

        std::string push = first.pushServer;
        if (push.rfind("wss://", 0) == 0) push = "https://" + push.substr(6);
        const std::wstring wurl = widenAscii(push);
        URL_COMPONENTS uc{};
        uc.dwStructSize = sizeof uc;
        wchar_t host[256] = {}, path[1024] = {};
        uc.lpszHostName = host;
        uc.dwHostNameLength = 256;
        uc.lpszUrlPath = path;
        uc.dwUrlPathLength = 1024;
        if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { *why = "bad push server address"; return false; }
        const std::wstring object = std::wstring(path) + L"?" + widenAscii(query);

        HINTERNET s = WinHttpOpen(widenAscii(kUserAgent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!s) s = WinHttpOpen(widenAscii(kUserAgent).c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!s) { *why = "WinHTTP is unavailable"; return false; }
        WinHttpSetTimeouts(s, 10000, 10000, 10000, 35000);  // nothing for 35 s (the server answers every heartbeat): reconnect
        HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
        HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
        bool upgraded = false;
        if (r && WinHttpSetOption(r, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) {
            const std::wstring headers = cookie.empty() ? std::wstring() : L"Cookie: " + widenAscii(cookie) + L"\r\n";
            if (WinHttpSendRequest(r, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(), DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(r, nullptr)) {
                DWORD status = 0, size = sizeof status;
                WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
                if (status == 101) {
                    HINTERNET w = WinHttpWebSocketCompleteUpgrade(r, 0);
                    if (w) {
                        std::lock_guard<std::mutex> lock(wsMu_);
                        ws_ = w;
                        upgraded = true;
                    }
                } else {
                    *why = "TikTok refused the live connection (" + std::to_string(status) + ")";
                }
            } else {
                *why = "couldn't reach TikTok's live server";
            }
        } else {
            *why = "couldn't open the live connection";
        }
        if (r) WinHttpCloseHandle(r);
        if (!upgraded) {
            if (c) WinHttpCloseHandle(c);
            WinHttpCloseHandle(s);
            return false;
        }

        uint64_t roomNum = 0;
        for (char ch : room) if (ch >= '0' && ch <= '9') roomNum = roomNum * 10 + uint64_t(ch - '0');
        send(enterRoom(roomNum, (rng() >> 1) | 1));
        set(Connected, "");
        std::atomic<bool> beating{true};
        std::thread beat([&] {
            uint64_t seq = 1;
            while (beating && !stop_) {
                for (int i = 0; i < 100 && beating && !stop_; ++i) Sleep(100);
                if (beating && !stop_) send(heartbeat(roomNum, seq++));
            }
        });

        std::string message, inflated;
        std::vector<char> buf(64 * 1024);
        *why = "the live connection closed";
        while (!stop_) {
            DWORD read = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
            const DWORD err = WinHttpWebSocketReceive(ws_, buf.data(), DWORD(buf.size()), &read, &type);
            if (err != NO_ERROR) {
                *why = err == ERROR_WINHTTP_TIMEOUT ? "the live connection went quiet" : "the live connection dropped";
                break;
            }
            if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) { *why = "TikTok closed the live connection (the stream may have ended)"; break; }
            message.append(buf.data(), read);
            if (message.size() > (size_t(16) << 20)) { *why = "a message was too large"; break; }
            if (type == WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE || type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE) continue;
            PushFrame frame;
            if (readPushFrame(message, &frame) && frame.payloadEncoding == "pb" && !frame.payload.empty() && frame.payloadType == "msg") {
                std::string_view payload = frame.payload;
                if (isGzip(payload)) {
                    if (!gunzip(payload, &inflated)) { message.clear(); continue; }
                    payload = inflated;
                }
                FetchResult fr;
                if (readFetchResult(payload, &fr)) {
                    if (fr.needAck && frame.logId && !fr.internalExt.empty()) send(ack(frame.logId, fr.internalExt));
                    for (live::Event& e : eventsOf(fr)) {
                        ++events_;
                        sink(std::move(e));
                    }
                }
            }
            message.clear();
        }
        beating = false;
        beat.join();
        {
            std::lock_guard<std::mutex> lock(wsMu_);
            WinHttpCloseHandle(ws_);
            ws_ = nullptr;
        }
        WinHttpCloseHandle(c);
        WinHttpCloseHandle(s);
        return true;
    }
};

}  // namespace workshop::tiktok
