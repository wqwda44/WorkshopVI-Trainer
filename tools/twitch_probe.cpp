// workshop-twitch-probe: the stream-mode Twitch chat reader without the game, for maintainers.
//
//   workshop-twitch-probe <channel> [seconds]   joins the channel's chat as a guest and prints each event, with the
//                                               tier stream mode would use (bits, subs, raids) or the chat vote
#include "workshop_twitch.hpp"

#include <cstdio>
#include <cstdlib>
#include <thread>

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: workshop-twitch-probe <twitch channel> [seconds]"); return 2; }
    SetConsoleOutputCP(CP_UTF8);
    const int seconds = argc > 2 ? std::atoi(argv[2]) : 60;
    namespace tw = workshop::twitch;
    namespace lv = workshop::live;
    tw::Client client;
    std::mutex printMu;
    long long paid = 0, chats = 0, votes = 0;
    std::thread t([&] {
        client.run(argv[1], [&](lv::Event e) {
            std::lock_guard<std::mutex> lock(printMu);
            if (e.kind == lv::Kind::Gift) {
                ++paid;
                std::printf("PAID  %s: %s x%d = %d -> tier %d\n", e.user.c_str(), e.what.c_str(), e.count, e.coins, lv::tierForCoins(e.coins));
            } else if (e.kind == lv::Kind::Chat) {
                ++chats;
                const int v = lv::voteOf(e.what);
                if (v >= 0) ++votes;
                if (chats <= 15 || v >= 0) std::printf("CHAT  %s: %.80s%s%s\n", e.user.c_str(), e.what.c_str(), v >= 0 ? "  -> vote " : "", v >= 0 ? lv::kEffects[v].id : "");
            }
        });
    });
    int last = -1;
    for (int i = 0; i < seconds * 10; ++i) {
        Sleep(100);
        if (client.state() != last) {
            last = client.state();
            std::lock_guard<std::mutex> lock(printMu);
            std::printf("[state %d] %s\n", last, client.detail().c_str());
        }
    }
    client.stop();
    t.join();
    std::printf("done: %lld events (%lld chat, %lld votes, %lld bits/subs/raids)\n", client.events(), chats, votes, paid);
    return 0;
}
