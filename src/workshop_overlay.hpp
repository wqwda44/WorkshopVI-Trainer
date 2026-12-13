// Workshop Trainer - the stream overlay for OBS (1.2.0): the stream panel as a web page on this PC only
// (http://127.0.0.1:7781/), for an OBS "Browser" source. It works with Game Capture, has a transparent background and
// updates twice a second. Nothing listens beyond 127.0.0.1, and the server only answers GET / and GET /panel.json.
// The page and the JSON are free of Windows code (tests/workshop_overlay_test.cpp); the server is at the bottom.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace workshop::overlay {

inline constexpr int kFirstPort = 7781, kLastPort = 7790;

inline std::string jsonEscape(std::string_view s) {
    std::string out;
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c == '"' || c == '\\') { out.push_back('\\'); out.push_back(ch); }
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out.push_back(ch);
    }
    return out;
}

// Rows of the stream panel (text, RGBA colour) -> {"rows":[{"t":"...","c":"#rrggbb"},...]}
inline std::string panelJson(const std::vector<std::pair<std::string, uint32_t>>& rows) {
    std::string out = "{\"rows\":[";
    for (size_t i = 0; i < rows.size(); ++i) {
        char col[8];
        std::snprintf(col, sizeof col, "#%06x", unsigned(rows[i].second >> 8) & 0xFFFFFFu);
        if (i) out.push_back(',');
        out += "{\"t\":\"" + jsonEscape(rows[i].first) + "\",\"c\":\"" + col + "\"}";
    }
    out += "]}";
    return out;
}

// "GET /panel.json?x=1 HTTP/1.1\r\n..." -> "/panel.json". false for anything but a GET.
inline bool requestPath(std::string_view req, std::string* path) {
    if (req.substr(0, 4) != "GET ") return false;
    req.remove_prefix(4);
    const size_t end = req.find_first_of(" ?\r\n");
    *path = std::string(req.substr(0, end));
    return !path->empty() && (*path)[0] == '/';
}

inline constexpr const char* kPage = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><title>WorkshopVI stream panel</title>
<style>
html,body{margin:0;background:transparent;overflow:hidden}
body{font:600 22px/1.25 "Segoe UI",Arial,sans-serif;color:#fff;padding:12px}
#p{display:inline-flex;flex-direction:column;gap:6px;min-width:320px;max-width:640px}
.r{background:rgba(10,7,19,.78);border-left:4px solid var(--c);border-radius:8px;padding:7px 14px;
   text-shadow:0 1px 2px #000;animation:in .25s ease-out;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.r:first-child{font-size:20px;letter-spacing:.04em}
@keyframes in{from{opacity:0;transform:translateX(-14px)}to{opacity:1;transform:none}}
</style></head><body><div id="p"></div>
<script>
const p=document.getElementById('p');let last='';
function show(rows){
  while(p.children.length>rows.length)p.lastChild.remove();
  rows.forEach((row,i)=>{
    let e=p.children[i];
    if(!e){e=document.createElement('div');e.className='r';p.appendChild(e);}
    if(e.textContent!==row.t)e.textContent=row.t;
    e.style.setProperty('--c',row.c);e.style.color=row.c;
  });
}
async function tick(){
  try{
    const r=await fetch('/panel.json',{cache:'no-store'});const j=await r.text();
    if(j!==last){last=j;show(JSON.parse(j).rows);}
  }catch(e){show([]);last='';}
  setTimeout(tick,500);
}
tick();
</script></body></html>
)HTML";

inline std::string httpResponse(int status, const char* type, const std::string& body) {
    std::string h = "HTTP/1.1 " + std::to_string(status) + (status == 200 ? " OK" : " Not Found") +
                    "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
                    "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
    return h + body;
}

// The answer to one request, given the current panel JSON.
inline std::string answer(std::string_view request, const std::string& json) {
    std::string path;
    if (!requestPath(request, &path)) return httpResponse(404, "text/plain", "not found");
    if (path == "/" || path == "/index.html") return httpResponse(200, "text/html; charset=utf-8", kPage);
    if (path == "/panel.json") return httpResponse(200, "application/json; charset=utf-8", json);
    return httpResponse(404, "text/plain", "not found");
}

// The running server (workshop_overlay.cpp). start() binds and runs it on a thread that holds this DLL until it ends;
// stop() never blocks. publish() hands it the panel to show.
bool start();
void stop();
bool running();
int port();
void publish(std::string json);

}  // namespace workshop::overlay

// The server itself, for workshop_overlay.cpp (which includes winsock2.h before anything else).
#ifdef WORKSHOP_OVERLAY_SERVER
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <mutex>

namespace workshop::overlay {

// A tiny HTTP server on 127.0.0.1. open() binds the first free port of 7781-7790; serve() runs on a thread of its
// own until close() (any thread), which ends the blocking accept at once.
class Server {
public:
    bool open() {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
        started_ = true;
        for (int port = kFirstPort; port <= kLastPort; ++port) {
            SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (s == INVALID_SOCKET) return false;
            BOOL exclusive = TRUE;
            setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof exclusive);
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_port = htons(static_cast<u_short>(port));
            a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && listen(s, 8) == 0) {
                listen_ = s;
                port_ = port;
                return true;
            }
            closesocket(s);
        }
        return false;
    }
    void serve() {
        while (!closing_) {
            SOCKET c = accept(listen_, nullptr, nullptr);
            if (c == INVALID_SOCKET) break;
            DWORD timeout = 2000;
            setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
            char buf[2048];
            const int n = recv(c, buf, sizeof buf - 1, 0);
            if (n > 0) {
                std::string json;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    json = json_;
                }
                const std::string reply = answer(std::string_view(buf, size_t(n)), json);
                send(c, reply.data(), int(reply.size()), 0);
            }
            shutdown(c, SD_BOTH);
            closesocket(c);
        }
    }
    void reset() { closing_ = false; port_ = 0; }
    void close() {
        closing_ = true;
        const SOCKET s = listen_.exchange(INVALID_SOCKET);
        if (s != INVALID_SOCKET) closesocket(s);
    }
    void finish() {  // after serve() returned
        if (started_) WSACleanup();
        started_ = false;
    }
    void set(std::string json) {
        std::lock_guard<std::mutex> lock(mu_);
        json_ = std::move(json);
    }
    int port() const { return port_; }

private:
    std::atomic<SOCKET> listen_{INVALID_SOCKET};
    std::atomic<bool> closing_{false};
    std::atomic<int> port_{0};
    bool started_ = false;
    std::mutex mu_;
    std::string json_ = "{\"rows\":[]}";
};

}  // namespace workshop::overlay
#endif
