// workshop-tiktok-probe: the stream-mode TikTok reader without the game, for maintainers.
//
//   workshop-tiktok-probe <handle> [seconds]   connects to the creator's LIVE and prints each event, with the effect
//                                              stream mode would pick (tier by coins, or the chat vote)
#include "workshop_tiktok_client.hpp"

#include <cstdio>
#include <cstdlib>
#include <thread>

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: workshop-tiktok-probe <tiktok handle> [seconds]"); return 2; }
    SetConsoleOutputCP(CP_UTF8);
    const int seconds = argc > 2 ? std::atoi(argv[2]) : 60;
    namespace tt = workshop::tiktok;
    namespace lv = workshop::live;
    tt::Client client;
    std::mutex printMu;
    long long gifts = 0, likes = 0, chats = 0, social = 0;
    std::thread t([&] {
        client.run(argv[1], [&](lv::Event e) {
            std::lock_guard<std::mutex> lock(printMu);
            switch (e.kind) {
            case lv::Kind::Gift: ++gifts; std::printf("GIFT  %s: %s x%d = %d coins -> tier %d\n", e.user.c_str(), e.what.c_str(), e.count, e.coins, lv::tierForCoins(e.coins)); break;
            case lv::Kind::Likes: ++likes; std::printf("LIKE  %s: %d\n", e.user.c_str(), e.count); break;
            case lv::Kind::Chat: {
                ++chats;
                const int v = lv::voteOf(e.what);
                std::printf("CHAT  %s: %s%s%s\n", e.user.c_str(), e.what.c_str(), v >= 0 ? "  -> vote " : "", v >= 0 ? lv::kEffects[v].id : "");
                break;
            }
            case lv::Kind::Follow: ++social; std::printf("FOLLOW %s\n", e.user.c_str()); break;
            case lv::Kind::Share: ++social; std::printf("SHARE %s\n", e.user.c_str()); break;
            default: break;
            }
            std::fflush(stdout);
        });
    });
    const char* names[] = {"off", "looking up", "not live", "connecting", "connected", "failed"};
    int last = -1;
    for (int i = 0; i < seconds * 10; ++i) {
        Sleep(100);
        const int s = client.state();
        if (s != last) {
            std::lock_guard<std::mutex> lock(printMu);
            std::printf("[state] %s %s\n", names[s], client.detail().c_str());
            last = s;
        }
    }
    client.stop();
    t.join();
    std::printf("[done] events %lld: gifts %lld, likes %lld, chat %lld, follows/shares %lld\n", client.events(), gifts, likes, chats, social);
    return client.events() > 0 ? 0 : 1;
}
