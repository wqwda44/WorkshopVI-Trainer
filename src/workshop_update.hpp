// Workshop Trainer - what the update check needs, shared by the trainer (Settings > Updates) and WorkshopVI-Setup.exe:
// the GitHub release answer, version comparison, the SHA256SUMS file, and an HTTPS GET over WinHTTP.
//
// The only address contacted is the project's GitHub repository (api.github.com, and github.com for downloads, which
// redirects to GitHub's file host). Nothing about the player or the game is sent: the request carries the program's
// name and version as its User-Agent, which GitHub's API requires.
#pragma once
#include "workshop_json.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace workshop::update {

inline constexpr const char* kRepo = "wqwda44/WorkshopVI-Trainer";
inline std::string latestApiUrl() { return std::string("https://api.github.com/repos/") + kRepo + "/releases/latest"; }
inline std::string releasesPage() { return std::string("https://github.com/") + kRepo + "/releases"; }

struct Version {
    int major = 0, minor = 0, patch = 0;
    bool ok = false;
    std::string text() const { return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch); }
};

// "v1.0.2", "1.0.2" or "1.0" -> 1.0.2 / 1.0.0. Anything after the numbers ("-beta", " (fix)") is ignored.
inline Version parseVersion(std::string_view s) {
    Version v;
    size_t i = 0;
    while (i < s.size() && (s[i] == 'v' || s[i] == 'V' || s[i] == ' ')) ++i;
    int parts[3] = {0, 0, 0}, n = 0;
    while (n < 3) {
        if (i >= s.size() || s[i] < '0' || s[i] > '9') break;
        int x = 0;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && x < 100000) x = x * 10 + (s[i++] - '0');
        parts[n++] = x;
        if (i < s.size() && s[i] == '.') ++i; else break;
    }
    if (n < 2) return v;
    v.major = parts[0]; v.minor = parts[1]; v.patch = parts[2];
    v.ok = true;
    return v;
}

inline bool newer(const Version& a, const Version& b) {  // a is a later version than b
    if (a.major != b.major) return a.major > b.major;
    if (a.minor != b.minor) return a.minor > b.minor;
    return a.patch > b.patch;
}

struct Release {
    Version version;
    std::string tag, page;       // "v1.0.2", the release's page on GitHub
    std::string zipName, zipUrl; // WorkshopVI-Trainer-<version>-windows-x64.zip
    std::string sumsName, sumsUrl;
    double zipSize = 0;
};

// Reads GitHub's /releases/latest answer. Links are only taken from this repository's own release pages.
inline bool readRelease(std::string_view text, Release* out, std::string* why) {
    json::Value root;
    if (!json::parse(text, &root, why)) return false;
    if (!root.isObject()) { *why = "unexpected answer"; return false; }
    if (const std::string msg = root.str("message"); !msg.empty() && !root.get("tag_name")) { *why = "GitHub: " + msg; return false; }
    out->tag = root.str("tag_name");
    out->version = parseVersion(out->tag);
    if (!out->version.ok) { *why = "the latest release has no version number (" + out->tag + ")"; return false; }
    const std::string pagePrefix = std::string("https://github.com/") + kRepo + "/releases/";
    const std::string filePrefix = pagePrefix + "download/";
    out->page = root.str("html_url");
    if (out->page.compare(0, pagePrefix.size(), pagePrefix) != 0) out->page = releasesPage();
    if (const json::Value* assets = root.get("assets"); assets && assets->type == json::Value::Type::Array) {
        for (const json::Value& a : assets->a) {
            const std::string name = a.str("name"), url = a.str("browser_download_url");
            if (url.compare(0, filePrefix.size(), filePrefix) != 0) continue;
            // The name becomes a file name in the download folder: plain characters only, no path.
            if (name.empty() || name.size() > 120 || name.find("..") != std::string::npos ||
                name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") != std::string::npos)
                continue;
            auto ends = [&](std::string_view tail) { return name.size() >= tail.size() && name.compare(name.size() - tail.size(), tail.size(), tail) == 0; };
            if (name.rfind("WorkshopVI-Trainer-", 0) == 0 && ends("-windows-x64.zip")) {
                out->zipName = name;
                out->zipUrl = url;
                if (const json::Value* size = a.get("size"); size && size->type == json::Value::Type::Number) out->zipSize = size->n;
            } else if (ends("SHA256SUMS.txt")) {
                out->sumsName = name;
                out->sumsUrl = url;
            }
        }
    }
    return true;
}

// The SHA256 that a SHA256SUMS file ("<64 hex>  <file name>" per line) lists for `file`, in lower case; "" if none.
inline std::string sumFor(std::string_view sums, std::string_view file) {
    size_t pos = 0;
    while (pos < sums.size()) {
        size_t end = sums.find('\n', pos);
        if (end == std::string_view::npos) end = sums.size();
        std::string_view line = sums.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
        if (line.size() < 66) continue;
        std::string_view hash = line.substr(0, 64), rest = line.substr(64);
        while (!rest.empty() && (rest.front() == ' ' || rest.front() == '*' || rest.front() == '\t')) rest.remove_prefix(1);
        if (rest != file) continue;
        std::string out;
        for (char c : hash) {
            if (c >= 'A' && c <= 'F') c = char(c + 32);
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return {};
            out.push_back(c);
        }
        return out;
    }
    return {};
}

}  // namespace workshop::update

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

namespace workshop::update {

// HTTPS GET of `url` (http:// is refused). The body goes to `sink` in pieces (return false to stop), or into *body when
// there's no sink; at most maxBytes. `progress` gets bytes so far and the total (0 if the server didn't say).
// Redirects (GitHub's download links point at its file host) are followed. false with the reason in *why.
inline bool httpGet(const std::string& url, const std::string& userAgent, std::string* body, uint64_t maxBytes, std::string* why,
                    const std::function<bool(const char*, size_t)>& sink = {},
                    const std::function<void(uint64_t, uint64_t)>& progress = {}) {
    const std::wstring wurl(url.begin(), url.end()), agent(userAgent.begin(), userAgent.end());
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) { *why = "not an https address"; return false; }
    std::wstring object = path;
    if (uc.dwExtraInfoLength && uc.lpszExtraInfo) object += uc.lpszExtraInfo;

    HINTERNET session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { *why = "WinHTTP is unavailable"; return false; }
    WinHttpSetTimeouts(session, 8000, 8000, 8000, 15000);
    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
    protocols |= WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
#endif
    if (!WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols)) {
        protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;  // older Windows 10 builds don't know TLS 1.3
        WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols);
    }
    bool ok = false;
    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                                     WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                                : nullptr;
    if (!request) {
        *why = "couldn't open a connection";
    } else {
        const wchar_t* headers = L"Accept: application/vnd.github+json, application/octet-stream;q=0.9, */*;q=0.5\r\n";
        if (!WinHttpSendRequest(request, headers, DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request, nullptr)) {
            const DWORD e = GetLastError();
            *why = e == ERROR_WINHTTP_TIMEOUT ? "no answer (timed out)"
                 : e == ERROR_WINHTTP_NAME_NOT_RESOLVED ? "no internet connection (the address didn't resolve)"
                 : e == ERROR_WINHTTP_CANNOT_CONNECT ? "couldn't connect"
                 : e == ERROR_WINHTTP_SECURE_FAILURE ? "the secure connection failed"
                 : "the request failed (WinHTTP error " + std::to_string(e) + ")";
        } else {
            DWORD status = 0, size = sizeof status;
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
            uint64_t total = 0;
            wchar_t len[32] = {};
            DWORD lenSize = sizeof len;
            if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, len, &lenSize, WINHTTP_NO_HEADER_INDEX))
                total = _wcstoui64(len, nullptr, 10);
            if (status == 403 || status == 429) {
                *why = "GitHub asks to wait (too many checks from this network); try again in an hour";
            } else if (status != 200) {
                *why = "the server answered " + std::to_string(status);
            } else if (total > maxBytes) {
                *why = "the file is larger than expected";
            } else {
                uint64_t got = 0;
                ok = true;
                for (;;) {
                    DWORD avail = 0;
                    if (!WinHttpQueryDataAvailable(request, &avail)) { ok = false; *why = "the download broke off"; break; }
                    if (!avail) break;
                    std::string chunk(avail, '\0');
                    DWORD read = 0;
                    if (!WinHttpReadData(request, chunk.data(), avail, &read)) { ok = false; *why = "the download broke off"; break; }
                    if (!read) break;
                    got += read;
                    if (got > maxBytes) { ok = false; *why = "the file is larger than expected"; break; }
                    if (sink) {
                        if (!sink(chunk.data(), read)) { ok = false; *why = "stopped"; break; }
                    } else {
                        body->append(chunk.data(), read);
                    }
                    if (progress) progress(got, total);
                }
                if (ok && total && got != total) { ok = false; *why = "the download is incomplete"; }
            }
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

}  // namespace workshop::update
#endif
