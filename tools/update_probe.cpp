// workshop-update-probe: the update check without the dialogs, for maintainers.
//
//   workshop-update-probe                       asks GitHub for the latest release and prints what Setup would see
//   workshop-update-probe --download DIR        also downloads its ZIP into DIR and checks the SHA256
//   workshop-update-probe --verify ZIP SUMS DIR checks a local ZIP against a SHA256SUMS file and unpacks it into DIR
#include "setup/update_download.hpp"

#include <cstdio>
#include <string>

int wmain(int argc, wchar_t** argv) {
    namespace up = workshop::update;
    const std::string agent = "WorkshopVI-UpdateProbe/" KEROSENE_PROBE_VERSION;
    if (argc >= 3 && std::wstring(argv[1]) == L"--plugin") {  // the version Setup reads from a plugin file
        const up::Version v = setupdl::pluginVersion(argv[2]);
        std::printf("plugin version: %s\n", v.ok ? v.text().c_str() : "unknown (older than 1.0.2)");
        return 0;
    }
    if (argc >= 5 && std::wstring(argv[1]) == L"--verify") {
        std::string sums, why;
        FILE* f = nullptr;
        if (_wfopen_s(&f, argv[3], L"rb") != 0 || !f) { std::puts("can't read the SUMS file"); return 1; }
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) sums.append(buf, n);
        fclose(f);
        std::wstring zip = argv[2];
        const std::wstring name = zip.substr(zip.find_last_of(L"\\/") + 1);
        const std::string expected = up::sumFor(sums, setupdl::narrow(name));
        const std::string got = setupdl::fileSha256(zip);
        std::printf("expected %s\ngot      %s\n", expected.c_str(), got.c_str());
        if (expected.empty() || got != expected) { std::puts("SHA256: MISMATCH"); return 1; }
        std::puts("SHA256: ok");
        if (!setupdl::expandZip(zip, argv[4], &why)) { std::printf("unpack: %s\n", why.c_str()); return 1; }
        std::puts("unpacked: ok");
        return 0;
    }
    std::string body, why;
    up::Release r;
    if (!up::httpGet(up::latestApiUrl(), agent, &body, 2u << 20, &why) || !up::readRelease(body, &r, &why)) {
        std::printf("check failed: %s\n", why.c_str());
        return 1;
    }
    std::printf("latest %s (tag %s)\npage %s\nzip %s (%.0f bytes)\n    %s\nsums %s\n    %s\n", r.version.text().c_str(), r.tag.c_str(),
                r.page.c_str(), r.zipName.c_str(), r.zipSize, r.zipUrl.c_str(), r.sumsName.c_str(), r.sumsUrl.c_str());
    if (argc >= 3 && std::wstring(argv[1]) == L"--download") {
        std::wstring zip;
        if (!setupdl::downloadRelease(r, argv[2], agent, nullptr, {}, &zip, &why)) { std::printf("download failed: %s\n", why.c_str()); return 1; }
        std::printf("downloaded and SHA256 ok: %ls\n", zip.c_str());
    }
    return 0;
}
