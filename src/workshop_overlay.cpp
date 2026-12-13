// Workshop Trainer - the OBS overlay server (1.2.0): see workshop_overlay.hpp.
#define WORKSHOP_OVERLAY_SERVER
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include "workshop_overlay.hpp"
#include "kerosene.h"

namespace workshop::overlay {
namespace {
Server g_server;
std::atomic<bool> g_running{false};

DWORD WINAPI serverThread(LPVOID module) {
    g_server.serve();
    g_server.finish();
    g_running = false;
    util::log("overlay: stopped");
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}
}  // namespace

bool start() {
    if (g_running) return true;
    g_server.reset();
    if (!g_server.open()) {
        g_server.finish();
        util::log("overlay: no free port in %d-%d", kFirstPort, kLastPort);
        return false;
    }
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&serverThread), &self)) {
        g_server.close();
        g_server.finish();
        return false;
    }
    g_running = true;
    HANDLE t = CreateThread(nullptr, 0, serverThread, self, 0, nullptr);
    if (!t) {
        g_running = false;
        g_server.close();
        g_server.finish();
        FreeLibrary(self);
        return false;
    }
    CloseHandle(t);
    util::log("overlay: http://127.0.0.1:%d/", g_server.port());
    return true;
}

void stop() { if (g_running) g_server.close(); }
bool running() { return g_running; }
int port() { return g_running ? g_server.port() : 0; }
void publish(std::string json) { g_server.set(std::move(json)); }

}  // namespace workshop::overlay
