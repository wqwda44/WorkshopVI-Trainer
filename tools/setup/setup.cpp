// WorkshopVI-Setup.exe - one-click installer (and uninstaller) for the release archive.
//
// Finds the runners' mods folders, lets you pick one (or any other folder), refuses while the game runs, and installs
// with the bundled Install.ps1 (which keeps backups, verifies every copy and rolls back on failure). A different
// ViceHook.dll is only replaced after asking; the same version already installed is only reinstalled after asking.
// Uninstall moves the plugin into WorkshopTrainer-backups next to mods (so it can be put back), and ViceHook.dll and
// the settings folder only when you say so. Russian or English, from the Windows UI language.
//
// Check for Updates asks GitHub for the latest release; when it's newer, it downloads the ZIP, checks its SHA256
// against the release's SHA256SUMS, unpacks it to %TEMP%\WorkshopVI-update\<version> and starts that version's
// installer. Install.ps1 leaves a copy of this program in <mods>\WorkshopTrainer, which starts in that update-only
// mode (there's no Install.ps1 next to it). /update-test downloads the latest release even when it isn't newer.
//
// Previews (1.2.0): the menu's vehicle and weapon pictures are made on this PC from the player's own game files (none
// are shipped): after an install, or with "Make previews", the bundled tools\previews\vicerpf.exe (vicerpf, MIT, with
// WorkshopVI's `thumbs` command) draws every vehicle and decodes every weapon icon into <mods>\WorkshopTrainer\previews.
// The game folder comes from the runners' own settings (CNF's game-dir.txt, AmericasLauncher's config.json), the folder
// above mods, or the player picks it.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>

#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../../src/version.h"
#include "update_download.hpp"

#define SETUP_WIDEN2(x) L##x
#define SETUP_WIDEN(x) SETUP_WIDEN2(x)
#define KEROSENE_VERSION_STRING_W SETUP_WIDEN(KEROSENE_VERSION_STRING)

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

bool g_ru = false;
bool g_updateTest = false;  // /update-test: download the latest release even if it isn't newer
const wchar_t* T(const wchar_t* ru, const wchar_t* en) { return g_ru ? ru : en; }

std::wstring exeDir() {
    wchar_t buf[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    std::wstring s(buf);
    return s.substr(0, s.find_last_of(L"\\/"));
}
bool exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
std::wstring env(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 2] = {};
    const DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH * 2);
    return n ? std::wstring(buf, n) : std::wstring();
}

bool sameFile(const std::wstring& a, const std::wstring& b) {
    HANDLE fa = CreateFileW(a.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (fa == INVALID_HANDLE_VALUE) return false;
    HANDLE fb = CreateFileW(b.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (fb == INVALID_HANDLE_VALUE) { CloseHandle(fa); return false; }
    LARGE_INTEGER sa{}, sb{};
    bool same = GetFileSizeEx(fa, &sa) && GetFileSizeEx(fb, &sb) && sa.QuadPart == sb.QuadPart;
    std::vector<char> ba(1 << 16), bb(1 << 16);
    while (same) {
        DWORD na = 0, nb = 0;
        if (!ReadFile(fa, ba.data(), DWORD(ba.size()), &na, nullptr) || !ReadFile(fb, bb.data(), DWORD(bb.size()), &nb, nullptr) || na != nb) { same = false; break; }
        if (!na) break;
        same = memcmp(ba.data(), bb.data(), na) == 0;
    }
    CloseHandle(fa);
    CloseHandle(fb);
    return same;
}

std::wstring stamp() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t buf[64];
    swprintf_s(buf, L"%04u%02u%02u-%02u%02u%02u-uninstall", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return buf;
}

std::wstring installedEntry(const std::wstring& mods) {
    for (const wchar_t* n : {L"\\WorkshopTrainer.dll", L"\\WorkshopTrainer.asi"})
        if (exists(mods + n)) return mods + n;
    return L"";
}

// The game (or a runner holding it) is running: copying over a loaded plugin would fail or half-apply.
std::wstring runningGame() {
    const wchar_t* names[] = {L"larp.exe", L"game_scarlett_master.exe", L"darner.exe", L"victory.exe", L"revictory.exe", L"vodka.exe"};
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return L"";
    PROCESSENTRY32W pe{sizeof pe};
    std::wstring found;
    for (BOOL ok = Process32FirstW(snap, &pe); ok && found.empty(); ok = Process32NextW(snap, &pe))
        for (const wchar_t* n : names)
            if (!_wcsicmp(pe.szExeFile, n)) found = n;
    CloseHandle(snap);
    return found;
}

struct Target { std::wstring label, mods; };

std::vector<Target> detect() {
    const std::wstring local = env(L"LOCALAPPDATA");
    struct Runner { const wchar_t* folder; const wchar_t* name; };
    const Runner runners[] = {{L"CNF-Larp-Community", L"CNF-Larp Community"}, {L"larp", L"Larp"}, {L"darner", L"Darner"},
                              {L"victory", L"VIctory"}, {L"revictory", L"ReVIctory"},
                              {L"AmericasLauncher\\sources\\vodka\\target\\release", L"Vodka (AmericasLauncher)"}};
    std::vector<Target> out;
    for (const Runner& r : runners) {
        const std::wstring root = local + L"\\" + r.folder;
        if (!exists(root)) continue;
        const std::wstring mods = root + L"\\mods";
        std::wstring label = r.name;
        if (exists(mods + L"\\WorkshopTrainer.dll") || exists(mods + L"\\WorkshopTrainer.asi")) label += T(L"  (трейнер уже стоит — обновить)", L"  (trainer installed — update)");
        out.push_back({label + L"\n" + mods, mods});
    }
    return out;
}

std::wstring pickFolder(HWND owner) {
    std::wstring result;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return result;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(T(L"Папка mods вашего раннера", L"Your runner's mods folder"));
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) { result = path; CoTaskMemFree(path); }
            item->Release();
        }
    }
    dlg->Release();
    return result;
}

// Runs Install.ps1 hidden and returns its exit code; its output (stdout and stderr) goes to *out.
DWORD runInstall(const std::wstring& dir, const std::wstring& mods, bool replaceHook, std::wstring* out) {
    std::wstring cmd = L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + dir + L"\\Install.ps1\" -ModsDirectory \"" +
                       mods + L"\" -InstallViceHook";
    if (replaceHook) cmd += L" -ReplaceViceHook";
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return 1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> line(cmd.begin(), cmd.end());
    line.push_back(0);
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi)) {
        CloseHandle(rd); CloseHandle(wr);
        *out = T(L"Не удалось запустить PowerShell.", L"Couldn't start PowerShell.");
        return 1;
    }
    CloseHandle(wr);
    std::string bytes;
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(rd, buf, sizeof buf, &n, nullptr) && n) bytes.append(buf, n);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    const UINT cp = GetConsoleOutputCP() ? GetConsoleOutputCP() : CP_OEMCP;
    const int len = MultiByteToWideChar(cp, 0, bytes.data(), int(bytes.size()), nullptr, 0);
    out->assign(size_t(len), L'\0');
    MultiByteToWideChar(cp, 0, bytes.data(), int(bytes.size()), out->data(), len);
    return code;
}

int message(const wchar_t* title, const wchar_t* main, const std::wstring& content, PCWSTR icon,
            TASKDIALOG_COMMON_BUTTON_FLAGS buttons = TDCBF_OK_BUTTON) {
    TASKDIALOGCONFIG c{sizeof c};
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    c.pszWindowTitle = title;
    c.pszMainIcon = icon;
    c.pszMainInstruction = main;
    c.pszContent = content.c_str();
    c.dwCommonButtons = buttons;
    int pressed = 0;
    TaskDialogIndirect(&c, &pressed, nullptr, nullptr);
    return pressed;
}

int askYesNo(const wchar_t* title, const wchar_t* main, const std::wstring& content) {
    return message(title, main, content, TD_WARNING_ICON, TDCBF_YES_BUTTON | TDCBF_NO_BUTTON);
}

int uninstall(const wchar_t* title, const std::wstring& mods) {
    const std::wstring entry = installedEntry(mods);
    if (entry.empty()) {
        message(title, T(L"Трейнер не найден", L"No trainer found"),
                std::wstring(T(L"В этой папке нет WorkshopTrainer.dll или WorkshopTrainer.asi:\n", L"There's no WorkshopTrainer.dll or WorkshopTrainer.asi in:\n")) + mods,
                TD_INFORMATION_ICON);
        return 1;
    }
    const std::wstring parent = mods.substr(0, mods.find_last_of(L"\\/"));
    const std::wstring backupRoot = parent + L"\\WorkshopTrainer-backups";
    const std::wstring backup = backupRoot + L"\\" + stamp();
    CreateDirectoryW(backupRoot.c_str(), nullptr);
    if (!CreateDirectoryW(backup.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        message(title, T(L"Не удалось создать резервную папку", L"Couldn't create the backup folder"), backup, TD_ERROR_ICON);
        return 1;
    }
    auto moveIn = [&](const std::wstring& from) {
        const std::wstring name = from.substr(from.find_last_of(L"\\/") + 1);
        return MoveFileExW(from.c_str(), (backup + L"\\" + name).c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH) != 0;
    };
    if (!moveIn(entry)) {
        message(title, T(L"Не удалось удалить трейнер", L"Couldn't remove the trainer"),
                T(L"Файл занят. Закройте игру и раннер и попробуйте снова.", L"The file is in use. Close the game and the runner and try again."), TD_ERROR_ICON);
        return 1;
    }
    std::wstring removed = entry.substr(entry.find_last_of(L"\\/") + 1);
    const std::wstring hook = mods + L"\\ViceHook.dll";
    if (exists(hook) && askYesNo(title, T(L"Удалить и ViceHook.dll?", L"Remove ViceHook.dll too?"),
                                 T(L"Его могут использовать другие моды. Если сомневаетесь — нажмите «Нет».",
                                   L"Other mods may use it. If unsure, press No.")) == IDYES && moveIn(hook))
        removed += L", ViceHook.dll";
    const std::wstring data = mods + L"\\WorkshopTrainer";
    if (exists(data) && askYesNo(title, T(L"Удалить и настройки?", L"Remove the settings too?"),
                                 T(L"Папка WorkshopTrainer: настройки, избранное, закладки, маршруты, пресеты. «Нет» — оставить их на случай повторной установки.",
                                   L"The WorkshopTrainer folder: settings, favorites, bookmarks, routes, presets. No keeps them for a later reinstall.")) == IDYES &&
        moveIn(data))
        removed += T(L", настройки", L", settings");
    const TASKDIALOG_BUTTON done[] = {{1001, T(L"Открыть резервную копию", L"Open the backup")}, {IDOK, T(L"Готово", L"Done")}};
    TASKDIALOGCONFIG d{sizeof d};
    d.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    d.pszWindowTitle = title;
    d.pszMainIcon = TD_INFORMATION_ICON;
    d.pszMainInstruction = T(L"Трейнер удалён", L"The trainer is removed");
    const std::wstring body = std::wstring(T(L"Убрано: ", L"Removed: ")) + removed +
                              T(L"\n\nВсё перенесено в резервную копию, вернуть можно оттуда:\n", L"\n\nEverything went into a backup, you can put it back from there:\n") + backup;
    d.pszContent = body.c_str();
    d.cButtons = 2;
    d.pButtons = done;
    d.nDefaultButton = IDOK;
    int pressed = 0;
    TaskDialogIndirect(&d, &pressed, nullptr, nullptr);
    if (pressed == 1001) ShellExecuteW(nullptr, L"open", backup.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return 0;
}

// ---- updates ----
// The version of the plugin installed in `mods` (see setupdl::pluginVersion).
workshop::update::Version installedVersion(const std::wstring& mods) {
    const std::wstring entry = installedEntry(mods);
    return entry.empty() ? workshop::update::Version{} : setupdl::pluginVersion(entry);
}

struct Job {
    std::atomic<bool> done{false}, cancel{false}, ok{false};
    std::atomic<uint64_t> got{0}, total{0};
    bool items = false;  // got / total count pictures, not bytes
    std::string why;  // written by the worker before done
};

struct ProgressCtx {
    std::shared_ptr<Job> job;
    std::wstring text;
    bool bar = false, finished = false;
};

HRESULT CALLBACK progressProc(HWND hwnd, UINT msg, WPARAM, LPARAM, LONG_PTR data) {
    ProgressCtx* c = reinterpret_cast<ProgressCtx*>(data);
    if (msg == TDN_CREATED) SendMessageW(hwnd, TDM_SET_PROGRESS_BAR_MARQUEE, TRUE, 30);
    if (msg != TDN_TIMER) return S_OK;
    const uint64_t got = c->job->got, total = c->job->total;
    if (total && !c->bar) {
        c->bar = true;
        SendMessageW(hwnd, TDM_SET_MARQUEE_PROGRESS_BAR, FALSE, 0);
        SendMessageW(hwnd, TDM_SET_PROGRESS_BAR_RANGE, 0, MAKELPARAM(0, 1000));
    }
    if (c->bar) {
        SendMessageW(hwnd, TDM_SET_PROGRESS_BAR_POS, WPARAM(total ? got * 1000 / total : 0), 0);
        wchar_t buf[96];
        if (c->job->items) swprintf_s(buf, L"%llu / %llu", (unsigned long long)got, (unsigned long long)total);
        else swprintf_s(buf, L"%.1f / %.1f %s", double(got) / 1048576.0, double(total) / 1048576.0, T(L"МБ", L"MB"));
        c->text = buf;
        SendMessageW(hwnd, TDM_SET_ELEMENT_TEXT, TDE_CONTENT, LPARAM(c->text.c_str()));
    }
    if (c->job->done) {
        c->finished = true;
        SendMessageW(hwnd, TDM_CLICK_BUTTON, IDCANCEL, 0);
    }
    return S_OK;
}

// Runs `work` on another thread behind a dialog with a progress bar. false: the user cancelled (the worker is told
// through job->cancel and left to finish on its own).
bool runWithProgress(const wchar_t* title, const wchar_t* main, const std::shared_ptr<Job>& job, std::function<void(Job&)> work) {
    std::thread worker([job, work] {
        work(*job);
        job->done = true;
    });
    ProgressCtx ctx{job};
    TASKDIALOGCONFIG c{sizeof c};
    c.dwFlags = TDF_SHOW_MARQUEE_PROGRESS_BAR | TDF_CALLBACK_TIMER | TDF_ALLOW_DIALOG_CANCELLATION;
    c.pszWindowTitle = title;
    c.pszMainIcon = TD_INFORMATION_ICON;
    c.pszMainInstruction = main;
    c.pszContent = L" ";
    c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    c.pfCallback = progressProc;
    c.lpCallbackData = reinterpret_cast<LONG_PTR>(&ctx);
    TaskDialogIndirect(&c, nullptr, nullptr, nullptr);
    if (!ctx.finished && !job->done) {
        job->cancel = true;
        worker.detach();
        return false;
    }
    worker.join();
    return true;
}

std::wstring mb(double bytes) {
    wchar_t buf[32];
    swprintf_s(buf, L"%.1f", bytes / 1048576.0);
    return buf;
}

// ---- previews ----
bool isGameDir(const std::wstring& d) { return !d.empty() && exists(d + L"\\game_scarlett_master.exe") && exists(d + L"\\levels.rpf"); }

std::wstring readUtf8(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return L"";
    std::stringstream ss;
    ss << f.rdbuf();
    std::string b = ss.str();
    if (b.size() >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) b.erase(0, 3);
    return setupdl::widen(b);
}

std::wstring trim(std::wstring s) {
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && iswspace(s[i])) ++i;
    return s.substr(i);
}

// "GameFolder": "C:\\...\\Game" in AmericasLauncher's config.json (JSON-escaped backslashes).
std::wstring jsonString(const std::wstring& text, const wchar_t* key) {
    const size_t k = text.find(std::wstring(L"\"") + key + L"\"");
    if (k == std::wstring::npos) return L"";
    const size_t q = text.find(L'"', text.find(L':', k) + 1);
    if (q == std::wstring::npos) return L"";
    std::wstring out;
    for (size_t i = q + 1; i < text.size() && text[i] != L'"'; ++i) {
        if (text[i] == L'\\' && i + 1 < text.size()) ++i;
        out.push_back(text[i]);
    }
    return out;
}

// The game folder: from the runners' own settings, else the folder above mods (some runners keep mods in it).
std::wstring findGame(const std::wstring& mods) {
    const std::wstring local = env(L"LOCALAPPDATA");
    std::vector<std::wstring> cands;
    for (const wchar_t* r : {L"CNF-Larp-Community", L"larp", L"darner", L"victory", L"revictory"})
        cands.push_back(trim(readUtf8(local + L"\\" + r + L"\\game-dir.txt")));
    const std::wstring cfg = readUtf8(local + L"\\AmericasLauncher\\config.json");
    cands.push_back(jsonString(cfg, L"GameFolder"));
    const std::wstring up = mods.substr(0, mods.find_last_of(L"\\/"));
    cands.push_back(up);
    cands.push_back(up + L"\\Game");
    for (const std::wstring& c : cands)
        if (isGameDir(c)) return c;
    return L"";
}

int countFiles(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.png").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do ++n; while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

int previewCount(const std::wstring& mods) {
    return countFiles(mods + L"\\WorkshopTrainer\\previews\\vehicles") + countFiles(mods + L"\\WorkshopTrainer\\previews\\weapons") +
           countFiles(mods + L"\\WorkshopTrainer\\previews\\peds");
}

// Runs the bundled vicerpf thumbs into <mods>\WorkshopTrainer\previews, with a progress bar. Returns a line for the
// final message (empty when it was skipped).
std::wstring makePreviews(const wchar_t* title, const std::wstring& dir, const std::wstring& mods, bool force) {
    const std::wstring tool = dir + L"\\tools\\previews";
    if (!exists(tool + L"\\vicerpf.exe")) return L"";
    std::wstring game = findGame(mods);
    if (game.empty()) {
        const int r = message(title, T(L"Где игра?", L"Where is the game?"),
                              T(L"Для картинок машин и оружия в меню нужна папка игры (в ней game_scarlett_master.exe и levels.rpf). Картинки "
                                L"рисуются из ваших файлов игры на этом ПК. Указать папку?",
                                L"The menu's vehicle and weapon pictures are drawn from your game files on this PC: they need the game "
                                L"folder (with game_scarlett_master.exe and levels.rpf). Pick it?"),
                              TD_INFORMATION_ICON, TDCBF_YES_BUTTON | TDCBF_NO_BUTTON);
        if (r != IDYES) return T(L"Картинки меню пропущены.", L"Menu pictures skipped.");
        game = pickFolder(nullptr);
        if (!isGameDir(game)) return T(L"Картинки меню пропущены: это не папка игры.", L"Menu pictures skipped: that isn't the game folder.");
    }
    const std::wstring out = mods + L"\\WorkshopTrainer\\previews";
    CreateDirectoryW((mods + L"\\WorkshopTrainer").c_str(), nullptr);
    std::wstring cmd = L"\"" + tool + L"\\vicerpf.exe\" thumbs --game \"" + game + L"\" --vehicles \"" + tool + L"\\vehicles.txt\" --weapons \"" + tool +
                       L"\\weapons.txt\" --out \"" + out + L"\"";
    if (exists(tool + L"\\peds.txt")) cmd += L" --peds \"" + tool + L"\\peds.txt\"";
    if (force) cmd += L" --force";
    auto job = std::make_shared<Job>();
    job->items = true;
    auto made = std::make_shared<std::string>();
    const bool finished = runWithProgress(title, T(L"Рисую картинки машин, оружия и персонажей из файлов игры (несколько минут)…", L"Drawing vehicle, weapon and character pictures from the game files (a few minutes)…"),
                                          job, [cmd, tool, made](Job& j) {
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE rd = nullptr, wr = nullptr;
        if (!CreatePipe(&rd, &wr, &sa, 0)) { j.why = "pipe"; return; }
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
        STARTUPINFOW si{sizeof si};
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = wr;
        si.hStdError = nul;
        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> line(cmd.begin(), cmd.end());
        line.push_back(0);
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, tool.c_str(), &si, &pi)) {
            CloseHandle(rd); CloseHandle(wr); CloseHandle(nul);
            j.why = "start";
            return;
        }
        CloseHandle(wr);
        CloseHandle(nul);
        std::string pending;
        char buf[4096];
        DWORD n = 0;
        while (ReadFile(rd, buf, sizeof buf, &n, nullptr) && n) {
            if (j.cancel) { TerminateProcess(pi.hProcess, 1); break; }
            pending.append(buf, n);
            size_t nl;
            while ((nl = pending.find('\n')) != std::string::npos) {
                const std::string l = pending.substr(0, nl);
                pending.erase(0, nl + 1);
                unsigned long long a = 0, b = 0;
                if (sscanf_s(l.c_str(), "progress %llu %llu", &a, &b) == 2) { j.total = b; j.got = a; }
                else if (l.rfind("done ", 0) == 0) *made = l;
            }
        }
        CloseHandle(rd);
        WaitForSingleObject(pi.hProcess, 60000);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        j.ok = code == 0;
    });
    if (!finished) return T(L"Картинки меню: остановлено, нарисованные остались.", L"Menu pictures: stopped; the ones drawn are kept.");
    const int have = previewCount(mods);
    if (!job->ok && have == 0) return T(L"Картинки меню не получились (файлы игры не прочитались).", L"Menu pictures failed (the game files couldn't be read).");
    wchar_t text[160];
    swprintf_s(text, T(L"Картинки меню готовы: %d (машины, оружие и персонажи, из ваших файлов игры).", L"Menu pictures ready: %d (vehicles, weapons and characters, from your game files)."), have);
    return text;
}

// Asks GitHub for the latest release; when it's newer, downloads, checks, unpacks and starts its installer.
// Returns the exit code for wWinMain.
// `mods`: where the plugin is installed (the copy in <mods>\WorkshopTrainer): it's compared with that plugin's
// version. Empty (the release folder): with this package's version.
int checkForUpdates(const wchar_t* title, const std::wstring& mods = {}) {
    namespace up = workshop::update;
    const std::string agent = "WorkshopVI-Setup/" KEROSENE_VERSION_STRING;
    auto rel = std::make_shared<up::Release>();
    auto job = std::make_shared<Job>();
    if (!runWithProgress(title, T(L"Проверяю GitHub…", L"Checking GitHub…"), job, [rel, agent](Job& j) {
            std::string body;
            j.ok = up::httpGet(up::latestApiUrl(), agent, &body, 2u << 20, &j.why) && up::readRelease(body, rel.get(), &j.why);
        }))
        return 1;
    const std::wstring page = setupdl::widen(rel->page.empty() ? up::releasesPage() : rel->page);
    if (!job->ok) {
        message(title, T(L"Не удалось проверить обновления", L"Couldn't check for updates"),
                setupdl::widen(job->why) + T(L"\n\nМожно скачать вручную: ", L"\n\nYou can download it by hand: ") + setupdl::widen(up::releasesPage()),
                TD_WARNING_ICON);
        return 1;
    }
    up::Version mine = up::parseVersion(KEROSENE_VERSION_STRING);
    std::wstring mineText = setupdl::widen(mine.text());
    if (!mods.empty()) {
        mine = installedVersion(mods);
        mineText = mine.ok ? setupdl::widen(mine.text()) : std::wstring(T(L"старая (до 1.0.2)", L"an old one (before 1.0.2)"));
        if (!mine.ok) mine = up::Version{0, 0, 0, true};
    }
    const std::wstring latest = setupdl::widen(rel->version.text());
    if (!g_updateTest && !up::newer(rel->version, mine)) {
        message(title, T(L"Обновлений нет", L"No update"),
                std::wstring(T(L"Последняя версия на GitHub — ", L"The latest version on GitHub is ")) + latest +
                    T(L". У вас стоит ", L". You have ") + mineText + L".",
                TD_INFORMATION_ICON);
        return 0;
    }
    if (rel->zipUrl.empty() || rel->sumsUrl.empty()) {
        message(title, T(L"В релизе нет архива для установки", L"The release has no archive to install"),
                std::wstring(T(L"Скачайте его вручную: ", L"Download it by hand: ")) + page, TD_WARNING_ICON);
        return 1;
    }
    for (;;) {
        const TASKDIALOG_BUTTON buttons[] = {{1, T(L"Скачать и установить", L"Download and install")},
                                             {2, T(L"Что нового (GitHub)", L"What's new (GitHub)")}};
        TASKDIALOGCONFIG c{sizeof c};
        c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
        c.pszWindowTitle = title;
        c.pszMainIcon = TD_INFORMATION_ICON;
        const std::wstring head = std::wstring(T(L"Вышла версия ", L"Version ")) + latest + T(L"", L" is out");
        c.pszMainInstruction = head.c_str();
        const std::wstring body = std::wstring(T(L"Скачать ", L"Download ")) + setupdl::widen(rel->zipName) +
                                  (rel->zipSize > 0 ? L" (" + mb(rel->zipSize) + T(L" МБ)", L" MB)") : std::wstring()) +
                                  T(L" с GitHub, сверить его SHA256 с файлом SHA256SUMS релиза и запустить установщик новой версии?\n\n"
                                    L"Закройте игру до установки. Настройки, избранное и маршруты сохранятся.",
                                    L" from GitHub, check its SHA256 against the release's SHA256SUMS and start the new version's installer?\n\n"
                                    L"Close the game before installing. Settings, favorites and routes are kept.");
        c.pszContent = body.c_str();
        c.cButtons = 2;
        c.pButtons = buttons;
        c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
        int pressed = 0;
        TaskDialogIndirect(&c, &pressed, nullptr, nullptr);
        if (pressed == 2) { ShellExecuteW(nullptr, L"open", page.c_str(), nullptr, nullptr, SW_SHOWNORMAL); continue; }
        if (pressed != 1) return 1;
        break;
    }
    wchar_t tmp[MAX_PATH + 1] = {};
    GetTempPathW(MAX_PATH + 1, tmp);
    const std::wstring root = std::wstring(tmp) + L"WorkshopVI-update";
    const std::wstring dir = root + L"\\" + latest;
    CreateDirectoryW(root.c_str(), nullptr);
    auto zipPath = std::make_shared<std::wstring>();
    auto dl = std::make_shared<Job>();
    if (!runWithProgress(title, (std::wstring(T(L"Скачиваю ", L"Downloading ")) + latest + L"…").c_str(), dl, [rel, agent, root, zipPath](Job& j) {
            j.ok = setupdl::downloadRelease(*rel, root, agent, &j.cancel, [&j](uint64_t got, uint64_t total) { j.got = got; j.total = total; },
                                            zipPath.get(), &j.why);
        }))
        return 1;
    if (!dl->ok) {
        message(title, T(L"Не удалось скачать обновление", L"Couldn't download the update"),
                setupdl::widen(dl->why) + T(L"\n\nНичего не установлено. Можно скачать вручную: ", L"\n\nNothing was installed. You can download it by hand: ") + page,
                TD_ERROR_ICON);
        return 1;
    }
    auto unpack = std::make_shared<Job>();
    const std::wstring zip = *zipPath;
    if (!runWithProgress(title, T(L"Распаковываю…", L"Unpacking…"), unpack, [zip, dir](Job& j) { j.ok = setupdl::expandZip(zip, dir, &j.why); }))
        return 1;
    const std::wstring next = dir + L"\\WorkshopVI-Setup.exe";
    if (!unpack->ok || !exists(next) || !exists(dir + L"\\Install.ps1")) {
        message(title, T(L"Не удалось распаковать обновление", L"Couldn't unpack the update"),
                (unpack->ok ? std::wstring(T(L"В архиве нет установщика.", L"The archive has no installer.")) : setupdl::widen(unpack->why)) +
                    T(L"\n\nАрхив: ", L"\n\nArchive: ") + zip,
                TD_ERROR_ICON);
        return 1;
    }
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", next.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL)) <= 32) {
        message(title, T(L"Не удалось запустить установщик", L"Couldn't start the installer"), next, TD_ERROR_ICON);
        return 1;
    }
    return 0;  // the new version's installer takes it from here
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const LANGID lang = PRIMARYLANGID(GetUserDefaultUILanguage());
    g_ru = lang == LANG_RUSSIAN || lang == LANG_UKRAINIAN || lang == LANG_BELARUSIAN || lang == LANG_KAZAK;
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    for (int i = 1; i < __argc; ++i)
        if (!_wcsicmp(__wargv[i], L"/update-test")) g_updateTest = true;
    const std::wstring titleText = L"WorkshopVI Trainer " KEROSENE_VERSION_STRING_W;
    const wchar_t* title = titleText.c_str();
    const std::wstring dir = exeDir();

    if (!exists(dir + L"\\Install.ps1") || !exists(dir + L"\\mods\\WorkshopTrainer.asi")) {
        // The copy Install.ps1 leaves in <mods>\WorkshopTrainer (or a lone exe): it can only update.
        const TASKDIALOG_BUTTON buttons[] = {{2001, T(L"Проверить обновления", L"Check for updates")}};
        TASKDIALOGCONFIG c{sizeof c};
        c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
        c.pszWindowTitle = title;
        c.pszMainIcon = TD_INFORMATION_ICON;
        c.pszMainInstruction = T(L"Обновление трейнера", L"Trainer update");
        c.pszContent = T(L"Проверю GitHub и, если вышла новая версия, скачаю её, сверю контрольную сумму и запущу её установщик.",
                         L"I'll check GitHub and, if a new version is out, download it, check its checksum and start its installer.");
        c.pszFooterIcon = TD_INFORMATION_ICON;
        c.pszFooter = T(L"Установить без интернета: распакуйте ZIP релиза и запустите WorkshopVI-Setup.exe оттуда.",
                        L"To install without internet: extract the release ZIP and run WorkshopVI-Setup.exe from there.");
        c.cButtons = 1;
        c.pButtons = buttons;
        c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
        int pressed = 0;
        TaskDialogIndirect(&c, &pressed, nullptr, nullptr);
        const std::wstring here = dir.substr(0, dir.find_last_of(L"\\/"));  // <mods>\WorkshopTrainer -> <mods>
        const int r = pressed == 2001 ? checkForUpdates(title, installedEntry(here).empty() ? std::wstring() : here) : 1;
        CoUninitialize();
        return r;
    }
    for (;;) {
        const std::wstring game = runningGame();
        if (game.empty()) break;
        const int r = message(title, T(L"Закройте игру", L"Close the game"),
                              std::wstring(T(L"Сейчас запущен ", L"Running now: ")) + game +
                                  T(L". Закройте игру и раннер, затем нажмите «Повтор».", L". Close the game and the runner, then press Retry."),
                              TD_WARNING_ICON, TDCBF_RETRY_BUTTON | TDCBF_CANCEL_BUTTON);
        if (r != IDRETRY) return 1;
    }

    const std::vector<Target> found = detect();
    std::vector<TASKDIALOG_BUTTON> radios;
    for (size_t i = 0; i < found.size(); ++i) radios.push_back({int(100 + i), found[i].label.c_str()});
    radios.push_back({99, T(L"Другая папка…", L"Another folder…")});
    const TASKDIALOG_BUTTON buttons[] = {{IDOK, T(L"Установить / обновить", L"Install / update")}, {2000, T(L"Удалить", L"Uninstall")},
                                         {2001, T(L"Проверить обновления", L"Check for updates")},
                                         {2002, T(L"Создать картинки меню", L"Make menu pictures")}};

    TASKDIALOGCONFIG c{sizeof c};
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    c.pszWindowTitle = title;
    c.pszMainIcon = TD_INFORMATION_ICON;
    c.pszMainInstruction = T(L"Куда поставить трейнер?", L"Where should the trainer go?");
    c.pszContent = found.empty()
        ? T(L"Раннер не найден в стандартных папках. Выберите папку mods вашего раннера (не папку с архивами игры).",
            L"No runner found in the usual folders. Pick your runner's mods folder (not the game's archive folder).")
        : T(L"Выберите папку mods вашего раннера. Настройки, избранное и маршруты сохранятся, заменяемые файлы уйдут в резервную копию.",
            L"Pick your runner's mods folder. Settings, favorites and routes are kept; replaced files are backed up.");
    c.cRadioButtons = UINT(radios.size());
    c.pRadioButtons = radios.data();
    c.nDefaultRadioButton = radios.front().nButtonID;
    c.cButtons = 4;
    c.pButtons = buttons;
    c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    c.pszFooterIcon = TD_INFORMATION_ICON;
    c.pszFooter = T(L"Игра 1.0.2.1 · сюжетный режим · t.me/WorkshopVI", L"Game 1.0.2.1 · story mode · t.me/WorkshopVI");
    int pressed = 0, radio = 0;
    if (FAILED(TaskDialogIndirect(&c, &pressed, &radio, nullptr)) || (pressed != IDOK && pressed != 2000 && pressed != 2001 && pressed != 2002)) return 1;
    if (pressed == 2001) {
        const int r = checkForUpdates(title);
        CoUninitialize();
        return r;
    }

    std::wstring mods = radio >= 100 ? found[size_t(radio - 100)].mods : pickFolder(nullptr);
    if (mods.empty()) return 1;
    if (pressed == 2000) {
        const int r = uninstall(title, mods);
        CoUninitialize();
        return r;
    }
    if (pressed == 2002) {
        const std::wstring result = makePreviews(title, dir, mods, true);
        message(title, T(L"Картинки меню", L"Menu pictures"), result.empty() ? std::wstring(T(L"В этом архиве нет генератора картинок.", L"This package has no picture maker.")) : result,
                TD_INFORMATION_ICON);
        CoUninitialize();
        return 0;
    }
    const std::wstring current = installedEntry(mods);
    if (!current.empty() && sameFile(current, dir + L"\\mods\\WorkshopTrainer.asi") &&
        askYesNo(title, T(L"Эта версия уже установлена", L"This version is already installed"),
                 T(L"Переустановить её? Настройки и избранное сохранятся.", L"Reinstall it? Settings and favorites are kept.")) != IDYES)
        return 0;

    std::wstring out;
    DWORD code = runInstall(dir, mods, false, &out);
    if (code != 0 && out.find(L"A different ViceHook.dll exists") != std::wstring::npos) {
        const int r = message(title, T(L"Там уже другой ViceHook.dll", L"A different ViceHook.dll is there"),
                              T(L"Заменить его версией из комплекта? Старый файл сохранится в резервной копии (WorkshopTrainer-backups рядом с mods).",
                                L"Replace it with the bundled one? The old file is kept in a backup (WorkshopTrainer-backups next to mods)."),
                              TD_WARNING_ICON, TDCBF_YES_BUTTON | TDCBF_NO_BUTTON);
        if (r != IDYES) return 1;
        code = runInstall(dir, mods, true, &out);
    }
    if (code != 0) {
        std::wstring why = out;
        if (out.find(L"Both WorkshopTrainer.dll and WorkshopTrainer.asi exist") != std::wstring::npos)
            why = T(L"В папке лежат сразу WorkshopTrainer.dll и WorkshopTrainer.asi. Удалите один из них и запустите установку снова.",
                    L"Both WorkshopTrainer.dll and WorkshopTrainer.asi are in the folder. Delete one of them and run the installer again.");
        message(title, T(L"Установка не удалась", L"Installation failed"), why + T(L"\n\nНичего не изменено: файлы возвращены как были.", L"\n\nNothing was changed: files were put back as they were."),
                TD_ERROR_ICON);
        return 1;
    }

    const std::wstring pictures = previewCount(mods) >= 2500 ? std::wstring() : makePreviews(title, dir, mods, false);
    const TASKDIALOG_BUTTON done[] = {{1002, T(L"Подписаться на канал в Telegram", L"Join the Telegram channel")},
                                      {1000, T(L"Открыть папку mods", L"Open the mods folder")}, {IDOK, T(L"Готово", L"Done")}};
    TASKDIALOGCONFIG d{sizeof d};
    d.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    d.pszWindowTitle = title;
    d.pszMainIcon = TD_INFORMATION_ICON;
    d.pszMainInstruction = T(L"Трейнер установлен", L"The trainer is installed");
    const std::wstring body = std::wstring(T(L"Запустите игру как обычно, загрузите сюжетный режим и нажмите F3 (или RB + ← на геймпаде).\n\nПапка: ",
                                             L"Start the game as usual, load story mode and press F3 (or RB + ← on a controller).\n\nFolder: ")) + mods +
                              (pictures.empty() ? std::wstring() : L"\n\n" + pictures);
    d.pszContent = body.c_str();
    d.cButtons = 3;
    d.pButtons = done;
    d.nDefaultButton = 1002;
    d.pszFooterIcon = TD_INFORMATION_ICON;
    d.pszFooter = T(L"В канале WorkshopVI первыми выходят новые версии и бета-сборки, там же помощь и голосования за новые функции.",
                    L"New versions and betas come out first in the WorkshopVI channel, along with help and votes on new features.");
    pressed = 0;
    TaskDialogIndirect(&d, &pressed, nullptr, nullptr);
    if (pressed == 1000) ShellExecuteW(nullptr, L"open", mods.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (pressed == 1002) ShellExecuteW(nullptr, L"open", L"https://t.me/WorkshopVI", nullptr, nullptr, SW_SHOWNORMAL);
    CoUninitialize();
    return 0;
}
