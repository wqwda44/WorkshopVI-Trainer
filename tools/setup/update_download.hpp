// WorkshopVI-Setup.exe - downloading a release: the ZIP and its SHA256SUMS from GitHub, the ZIP's SHA256 checked as it
// arrives, then unpacked with PowerShell's Expand-Archive. Shared with tools/update_probe.cpp.
#pragma once
#include "../../src/workshop_update.hpp"

#include <bcrypt.h>

#include <atomic>
#include <vector>
#include <cstdio>
#include <string>

namespace setupdl {

inline std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

class Sha256 {
public:
    Sha256() {
        if (BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) BCryptCreateHash(alg_, &hash_, nullptr, 0, nullptr, 0, 0);
    }
    ~Sha256() {
        if (hash_) BCryptDestroyHash(hash_);
        if (alg_) BCryptCloseAlgorithmProvider(alg_, 0);
    }
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    bool ok() const { return hash_ != nullptr; }
    void add(const char* p, size_t n) { BCryptHashData(hash_, reinterpret_cast<PUCHAR>(const_cast<char*>(p)), ULONG(n), 0); }
    std::string hex() {
        unsigned char d[32] = {};
        if (BCryptFinishHash(hash_, d, sizeof d, 0) != 0) return {};
        static const char* digits = "0123456789abcdef";
        std::string out;
        for (unsigned char c : d) { out.push_back(digits[c >> 4]); out.push_back(digits[c & 15]); }
        return out;
    }

private:
    BCRYPT_ALG_HANDLE alg_ = nullptr;
    BCRYPT_HASH_HANDLE hash_ = nullptr;
};

inline std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// The SHA256 of a file on disk ("" if it can't be read).
inline std::string fileSha256(const std::wstring& path) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return {};
    Sha256 h;
    char buf[1 << 16];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) h.add(buf, n);
    fclose(f);
    return h.ok() ? h.hex() : std::string();
}

// Downloads `r`'s ZIP into `dir` (created if needed) and checks it against the release's SHA256SUMS. On success
// *zipPath is the file. `cancel` stops it between pieces; `progress` gets bytes so far and the total.
inline bool downloadRelease(const workshop::update::Release& r, const std::wstring& dir, const std::string& agent,
                            const std::atomic<bool>* cancel, const std::function<void(uint64_t, uint64_t)>& progress,
                            std::wstring* zipPath, std::string* why) {
    namespace up = workshop::update;
    if (r.zipUrl.empty() || r.sumsUrl.empty()) { *why = "the release has no Windows archive or no SHA256SUMS"; return false; }
    std::string sums;
    if (!up::httpGet(r.sumsUrl, agent, &sums, 64 * 1024, why)) { *why = "SHA256SUMS: " + *why; return false; }
    const std::string expected = up::sumFor(sums, r.zipName);
    if (expected.empty()) { *why = "the release's SHA256SUMS doesn't list " + r.zipName; return false; }

    CreateDirectoryW(dir.c_str(), nullptr);
    *zipPath = dir + L"\\" + widen(r.zipName);
    HANDLE file = CreateFileW(zipPath->c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { *why = "can't write to the download folder"; return false; }
    Sha256 hash;
    bool writeFailed = false;
    const bool ok = hash.ok() && up::httpGet(r.zipUrl, agent, nullptr, uint64_t(256) << 20, why,
        [&](const char* p, size_t n) {
            if (cancel && cancel->load()) return false;
            DWORD wrote = 0;
            if (!WriteFile(file, p, DWORD(n), &wrote, nullptr) || wrote != n) { writeFailed = true; return false; }
            hash.add(p, n);
            return true;
        }, progress);
    CloseHandle(file);
    if (writeFailed) *why = "the disk is full or the file can't be written";
    if (!ok || writeFailed) { DeleteFileW(zipPath->c_str()); return false; }
    const std::string got = hash.hex();
    if (got != expected) {
        DeleteFileW(zipPath->c_str());
        *why = "the download doesn't match its SHA256 (got " + got.substr(0, 16) + "..., expected " + expected.substr(0, 16) +
               "...); nothing was installed";
        return false;
    }
    return true;
}

// Unpacks `zip` into `dest` with PowerShell's Expand-Archive (hidden window). false with the reason in *why.
inline bool expandZip(const std::wstring& zip, const std::wstring& dest, std::string* why) {
    auto quoted = [](const std::wstring& s) {  // a PowerShell single-quoted string
        std::wstring out = L"'";
        for (wchar_t c : s) { out += c; if (c == L'\'') out += L'\''; }
        return out + L"'";
    };
    std::wstring cmd = L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"Expand-Archive -LiteralPath " +
                       quoted(zip) + L" -DestinationPath " + quoted(dest) + L" -Force\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring line = cmd;
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        *why = "couldn't start PowerShell to unpack the archive";
        return false;
    }
    WaitForSingleObject(pi.hProcess, 5 * 60 * 1000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (code != 0) { *why = "unpacking the archive failed"; return false; }
    return true;
}

// The version of a WorkshopTrainer plugin file: its version resource (1.0.3 and later), else the
// "WorkshopVI-Trainer/x.y.z" the update check carries (1.0.2), else not ok (older, or no plugin).
inline workshop::update::Version pluginVersion(const std::wstring& entry) {
    namespace up = workshop::update;
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(entry.c_str(), &ignored);
    if (size) {
        std::vector<char> info(size);
        VS_FIXEDFILEINFO* fixed = nullptr;
        UINT len = 0;
        if (GetFileVersionInfoW(entry.c_str(), 0, size, info.data()) &&
            VerQueryValueW(info.data(), L"\\", reinterpret_cast<void**>(&fixed), &len) && fixed && len) {
            up::Version v;
            v.major = int(HIWORD(fixed->dwFileVersionMS));
            v.minor = int(LOWORD(fixed->dwFileVersionMS));
            v.patch = int(HIWORD(fixed->dwFileVersionLS));
            v.ok = true;
            return v;
        }
    }
    FILE* f = nullptr;
    if (_wfopen_s(&f, entry.c_str(), L"rb") != 0 || !f) return {};
    std::string bytes;
    char buf[1 << 16];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0 && bytes.size() < (64u << 20)) bytes.append(buf, n);
    fclose(f);
    const std::string marker = "WorkshopVI-Trainer/";
    const size_t at = bytes.find(marker);
    return at == std::string::npos ? up::Version{} : up::parseVersion(std::string_view(bytes).substr(at + marker.size(), 16));
}

}  // namespace setupdl
