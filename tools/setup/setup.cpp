// WorkshopVI-Setup.exe - one-click installer (and uninstaller) for the release archive.
//
// Finds the runners' mods folders, lets you pick one (or any other folder), refuses while the game runs, and installs
// with the bundled Install.ps1 (which keeps backups, verifies every copy and rolls back on failure). A different
// ViceHook.dll is only replaced after asking; the same version already installed is only reinstalled after asking.
// Uninstall moves the plugin into WorkshopTrainer-backups next to mods (so it can be put back), and ViceHook.dll and
// the settings folder only when you say so. Russian or English, from the Windows UI language.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>

#include <string>
#include <vector>

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

bool g_ru = false;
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
    const wchar_t* names[] = {L"larp.exe", L"game_scarlett_master.exe", L"darner.exe", L"victory.exe", L"revictory.exe"};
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
                              {L"victory", L"VIctory"}, {L"revictory", L"ReVIctory"}};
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

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const LANGID lang = PRIMARYLANGID(GetUserDefaultUILanguage());
    g_ru = lang == LANG_RUSSIAN || lang == LANG_UKRAINIAN || lang == LANG_BELARUSIAN || lang == LANG_KAZAK;
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const wchar_t* title = L"WorkshopVI Trainer";
    const std::wstring dir = exeDir();

    if (!exists(dir + L"\\Install.ps1") || !exists(dir + L"\\mods\\WorkshopTrainer.asi")) {
        message(title, T(L"Сначала распакуйте архив", L"Extract the archive first"),
                T(L"Запустите WorkshopVI-Setup.exe из распакованной папки релиза: рядом с ним должны лежать Install.ps1 и папка mods.",
                  L"Run WorkshopVI-Setup.exe from the extracted release folder: Install.ps1 and the mods folder must sit next to it."),
                TD_ERROR_ICON);
        return 1;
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
    const TASKDIALOG_BUTTON buttons[] = {{IDOK, T(L"Установить / обновить", L"Install / update")}, {2000, T(L"Удалить", L"Uninstall")}};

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
    c.cButtons = 2;
    c.pButtons = buttons;
    c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    c.pszFooterIcon = TD_INFORMATION_ICON;
    c.pszFooter = T(L"Игра 1.0.2.1 · сюжетный режим · t.me/WorkshopVI", L"Game 1.0.2.1 · story mode · t.me/WorkshopVI");
    int pressed = 0, radio = 0;
    if (FAILED(TaskDialogIndirect(&c, &pressed, &radio, nullptr)) || (pressed != IDOK && pressed != 2000)) return 1;

    std::wstring mods = radio >= 100 ? found[size_t(radio - 100)].mods : pickFolder(nullptr);
    if (mods.empty()) return 1;
    if (pressed == 2000) {
        const int r = uninstall(title, mods);
        CoUninitialize();
        return r;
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

    const TASKDIALOG_BUTTON done[] = {{1000, T(L"Открыть папку mods", L"Open the mods folder")}, {IDOK, T(L"Готово", L"Done")}};
    TASKDIALOGCONFIG d{sizeof d};
    d.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    d.pszWindowTitle = title;
    d.pszMainIcon = TD_INFORMATION_ICON;
    d.pszMainInstruction = T(L"Трейнер установлен", L"The trainer is installed");
    const std::wstring body = std::wstring(T(L"Запустите игру как обычно, загрузите сюжетный режим и нажмите F3 (или RB + ← на геймпаде).\n\nПапка: ",
                                             L"Start the game as usual, load story mode and press F3 (or RB + ← on a controller).\n\nFolder: ")) + mods;
    d.pszContent = body.c_str();
    d.cButtons = 2;
    d.pButtons = done;
    d.nDefaultButton = IDOK;
    pressed = 0;
    TaskDialogIndirect(&d, &pressed, nullptr, nullptr);
    if (pressed == 1000) ShellExecuteW(nullptr, L"open", mods.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    CoUninitialize();
    return 0;
}
