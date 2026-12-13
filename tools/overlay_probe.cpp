// workshop-overlay-probe: the OBS overlay server without the game, for maintainers: serves a sample stream panel on
// http://127.0.0.1:7781/ for the given number of seconds (default 60), so the page can be checked in a browser or OBS.
#define WORKSHOP_OVERLAY_SERVER
#include <winsock2.h>
#include "workshop_overlay.hpp"

#include <cstdio>
#include <cstdlib>
#include <thread>

int main(int argc, char** argv) {
    const int seconds = argc > 1 ? std::atoi(argv[1]) : 60;
    workshop::overlay::Server server;
    if (!server.open()) { std::puts("no free port in 7781-7790"); return 1; }
    std::printf("serving http://127.0.0.1:%d/ for %d s\n", server.port(), seconds);
    std::fflush(stdout);
    std::thread t([&] { server.serve(); });
    for (int i = 0; i < seconds * 2; ++i) {
        const int left = 30 - (i / 2) % 30;
        char eff[64], vote[96];
        std::snprintf(eff, sizeof eff, "> \xD0\xA3\xD1\x80\xD0\xB0\xD0\xB3\xD0\xB0\xD0\xBD  %d s", left);
        std::snprintf(vote, sizeof vote, "Vote %d s:  !meteors %d  !hurricane %d", left, 3 + i % 5, 2);
        server.set(workshop::overlay::panelJson({{"\xE2\x80\xA2 LIVE  TikTok: Connected", 0xFF3B5CFF},
                                                  {"\xE2\x80\xA2 LIVE  Twitch: Connected", 0xA970FFFF},
                                                  {eff, 0xFFFFFFFF},
                                                  {vote, 0x8FE3FFFF},
                                                  {"Viewer: Rose -> Bouncy Cars", 0xC8C2DDFF}}));
        Sleep(500);
    }
    server.close();
    t.join();
    server.finish();
    return 0;
}
