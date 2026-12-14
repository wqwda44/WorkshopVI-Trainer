// Workshop Trainer - Settings > Updates.
//
// Once a game start, 20 s after the menu is ready, the trainer asks GitHub for the latest release and says once when a
// newer version is out. The request runs on a thread of its own, never on a game fiber, and touches nothing of the game:
// its answer is picked up by tick() on the UI fiber. The thread holds a reference to this DLL until it ends, so a hot
// reload in the middle of a check can't unload code it's still running. Updating itself is WorkshopVI-Setup.exe's job:
// Install.ps1 leaves a copy in WorkshopTrainer\, and it downloads, checks and installs the new version.
#include "kerosene.h"
#include "workshop_language.hpp"
#include "workshop_update.hpp"

#include <shellapi.h>

#include <atomic>
#include <mutex>

namespace updates {
bool enabled = true;

namespace {
enum State : int { NotChecked, Checking, UpToDate, NewVersion, Failed };
std::atomic<int> g_state{NotChecked};
std::mutex g_mu;
std::string g_latest, g_page, g_why;  // under g_mu, written by the check thread
double g_autoAt = 0;
bool g_autoDone = false, g_told = false, g_manual = false;
int g_seen = NotChecked;

DWORD WINAPI checkThread(LPVOID module) {
    namespace up = workshop::update;
    std::string body, why;
    up::Release rel;
    const bool ok = up::httpGet(up::latestApiUrl(), "WorkshopVI-Trainer/" KEROSENE_VERSION_STRING, &body, 2u << 20, &why) &&
                    up::readRelease(body, &rel, &why);
    const bool isNewer = ok && up::newer(rel.version, up::parseVersion(KEROSENE_VERSION_STRING));
    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (ok) {
            g_latest = rel.version.text();
            g_page = rel.page;
        }
        g_why = ok ? std::string() : why;
    }
    g_state = !ok ? Failed : isNewer ? NewVersion : UpToDate;
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}

void startCheck() {
    if (g_state == Checking) return;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&checkThread), &self)) return;
    g_state = Checking;
    HANDLE t = CreateThread(nullptr, 0, checkThread, self, 0, nullptr);
    if (!t) {
        FreeLibrary(self);
        std::lock_guard<std::mutex> lock(g_mu);
        g_why = "couldn't start the check";
        g_state = Failed;
        return;
    }
    CloseHandle(t);
}

std::string latest() { std::lock_guard<std::mutex> lock(g_mu); return g_latest; }
std::string why() { std::lock_guard<std::mutex> lock(g_mu); return g_why; }
std::string page() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_page.empty() ? workshop::update::releasesPage() : g_page;
}
}  // namespace

void tick(double now) {
    if (g_autoAt == 0) g_autoAt = now + 20.0;
    if (!g_autoDone && now >= g_autoAt) {
        g_autoDone = true;
        if (enabled) startCheck();
    }
    const int s = g_state;
    if (s == g_seen) return;
    g_seen = s;
    if (s == NewVersion) {
        util::log("updates: %s is out (this is %s): %s", latest().c_str(), KEROSENE_VERSION_STRING, page().c_str());
        if (!g_told || g_manual) {
            g_told = true;
            util::notify("Version %s is out: close the game and run WorkshopVI-Setup.exe in mods\\WorkshopTrainer (Settings > Updates). What's new: t.me/WorkshopVI",
                         latest().c_str());
        }
    } else if (s == UpToDate) {
        util::log("updates: %s is the latest release", latest().c_str());
        if (g_manual) util::notify("You have the latest version (%s)", KEROSENE_VERSION_STRING);
    } else if (s == Failed) {
        util::log("updates: couldn't check: %s", why().c_str());
        if (g_manual) util::notify("Couldn't check for updates: %s", workshop::russian(why()).c_str());
    }
    if (s != Checking) g_manual = false;
}

int buildMenu() {
    const int id = ui::create("Updates");
    ui::get(id)
        .toggle("Check for Updates", &enabled, "Once per game start, 20 seconds after the menu is ready, the trainer asks GitHub "
                "(api.github.com) for the latest release and tells you when a newer one is out. Nothing about you or the game is sent.",
                [] { settingsm::save(); })
        .info("Installed Version", "The version running now.", [] { return std::string(KEROSENE_VERSION_STRING); })
        .info("Latest Version", "The newest release on GitHub, as of the last check.", [] {
            switch (g_state.load()) {
            case Checking: return workshop::russian("Checking...");
            case UpToDate: return latest() + workshop::russian(" (you have it)");
            case NewVersion: return latest() + workshop::russian(" (new)");
            case Failed: return workshop::russian("Couldn't check");
            default: return workshop::russian("Not checked yet");
            }
        })
        .action("Check Now", "Asks GitHub for the latest release now.", [] {
            if (g_state == Checking) return util::notify("Already checking...");
            g_manual = true;
            g_seen = -1;
            startCheck();
        })
        .action("How to Update", "Close the game, then run WorkshopVI-Setup.exe in mods\\WorkshopTrainer and pick Check for Updates: it "
                "downloads the new version from GitHub, checks its SHA256 and installs it. Settings, favorites and routes are kept.", [] {
            util::notify("Close the game and run WorkshopVI-Setup.exe in mods\\WorkshopTrainer");
        })
        .action("Open Trainer Folder", "Opens mods\\WorkshopTrainer in Explorer (WorkshopVI-Setup.exe is there).", [] {
            ShellExecuteW(nullptr, L"open", util::dataDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        })
        .action("Open Download Page", "Opens the release page on GitHub in your browser.", [] {
            const std::string url = page();
            ShellExecuteW(nullptr, L"open", util::toWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        });
    return id;
}

}  // namespace updates
