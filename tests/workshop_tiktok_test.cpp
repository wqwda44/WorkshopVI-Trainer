// Reading a TikTok LIVE (workshop_tiktok_proto.hpp): protobuf, gzip (dynamic, fixed and stored deflate blocks made
// by Python's gzip), fetch results, gift combos, likes, chat, follows / shares, the room lookup, the frames we send.
#include "workshop_tiktok_proto.hpp"

#include <iostream>

#include "workshop_tiktok_fixtures.h"

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; ++g_failures; } } while (0)

namespace tt = workshop::tiktok;
namespace lv = workshop::live;

static std::string_view bytes(const unsigned char* p, size_t n) { return {reinterpret_cast<const char*>(p), n}; }

static std::string user(const char* nick, const char* handle) {
    tt::Writer u;
    u.bytes(3, nick);
    u.bytes(38, handle);
    return u.out;
}
static std::string gift(int repeat, bool end, int type, int diamonds, const char* name, const char* nick) {
    tt::Writer g;
    g.varint(11, uint64_t(type));
    g.varint(12, uint64_t(diamonds));
    g.bytes(16, name);
    tt::Writer m;
    m.varint(2, 5655);  // gift id: ignored
    m.varint(5, uint64_t(repeat));
    m.bytes(7, user(nick, "h"));
    m.varint(9, end ? 1 : 0);
    m.bytes(15, g.out);
    m.bytes(16, "log-id");  // a field between the ones read: skipped
    return m.out;
}

int main() {
    // gzip: dynamic, fixed and stored blocks
    std::string out;
    CHECK(tt::gunzip(bytes(kGzDyn, sizeof kGzDyn), &out));
    std::string expect;
    for (size_t i = 0; i < kFetchRepeat; ++i) expect.append(bytes(kFetch, sizeof kFetch));
    CHECK(out == expect);
    CHECK(tt::gunzip(bytes(kGzHello, sizeof kGzHello), &out) && out == "hello hello hello");
    CHECK(tt::gunzip(bytes(kGzStored, sizeof kGzStored), &out) && out == std::string(bytes(kRand, sizeof kRand)));
    CHECK(!tt::gunzip(bytes(kGzDyn, 40), &out));            // cut short
    CHECK(!tt::gunzip("not gzip at all, really", &out));
    CHECK(!tt::gunzip(bytes(kGzDyn, sizeof kGzDyn), &out, 100));  // over the limit

    // the fetch result inside it
    tt::FetchResult fr;
    CHECK(tt::readFetchResult(bytes(kFetch, sizeof kFetch), &fr));
    CHECK(fr.cursor == "c1" && fr.internalExt == "ext" && fr.needAck && fr.pushServer == "wss://push.example/ws");
    CHECK(fr.messages.size() == 1 && fr.messages[0].first == "WebcastLikeMessage");
    auto ev = tt::eventsOf(fr);
    CHECK(ev.size() == 1 && ev[0].kind == lv::Kind::Likes && ev[0].count == 7 && ev[0].user == "Ann");

    // gifts: a combo only counts at its end, with the whole combo; a non-combo gift at once
    lv::Event e;
    CHECK(!tt::readGift(gift(3, false, 1, 1, "Rose", "Вася"), &e));
    CHECK(tt::readGift(gift(15, true, 1, 1, "Rose", "Вася"), &e));
    CHECK(e.kind == lv::Kind::Gift && e.user == "Вася" && e.what == "Rose" && e.count == 15 && e.coins == 15);
    CHECK(lv::tierForCoins(e.coins) == 2);
    CHECK(tt::readGift(gift(1, false, 2, 29999, "Universe", "Big"), &e) && e.coins == 29999 && lv::tierForCoins(e.coins) == 4);
    CHECK(tt::readGift(gift(0, true, 1, 0, "", ""), &e) && e.coins == 1 && e.count == 1 && e.what == "Gift" && e.user == "h");

    // chat and its vote
    {
        tt::Writer c;
        c.bytes(2, user("Оля", "olya"));
        c.bytes(3, "!УРАГАН давай");
        CHECK(tt::readChat(c.out, &e) && e.kind == lv::Kind::Chat && e.user == "Оля" && lv::voteOf(e.what) == lv::effectIndex("hurricane"));
    }
    // follow / share by the display text key
    for (const char* key : {"pm_main_follow_message_viewer_2", "pm_mt_guidance_share", "pm_mt_unknown"}) {
        tt::Writer text, common, m;
        text.bytes(1, key);
        common.bytes(8, text.out);
        m.bytes(1, common.out);
        m.bytes(2, user("Max", "max"));
        const bool ok = tt::readSocial(m.out, &e);
        if (std::string_view(key).find("follow") != std::string_view::npos) CHECK(ok && e.kind == lv::Kind::Follow && e.user == "Max");
        else if (std::string_view(key).find("share") != std::string_view::npos) CHECK(ok && e.kind == lv::Kind::Share);
        else CHECK(!ok);
    }

    // push frames: read back what we build
    tt::PushFrame f;
    const std::string hb = tt::heartbeat(7718602394520193806ull, 3);
    CHECK(tt::readPushFrame(hb, &f) && f.payloadType == "hb" && f.payloadEncoding == "pb" && f.logId == 0);
    tt::Reader r(f.payload);
    tt::Field x;
    uint64_t room = 0, seq = 0;
    while (r.next(&x)) { if (x.num == 1) room = x.v; else if (x.num == 2) seq = x.v; }
    CHECK(room == 7718602394520193806ull && seq == 3);
    CHECK(tt::readPushFrame(tt::ack(99, "ext"), &f) && f.payloadType == "ack" && f.logId == 99 && f.payload == "ext");
    CHECK(tt::readPushFrame(tt::enterRoom(5, 9), &f) && f.payloadType == "im_enter_room");
    tt::Reader bad(std::string_view("\x0A\xFF\xFF\xFF\x0F", 5));  // a length past the end
    CHECK(!bad.next(&x) && !bad.ok());

    // TikTok's room lookup
    tt::RoomLookup lk;
    std::string why;
    CHECK(tt::readRoomLookup(R"({"data":{"user":{"roomId":"7716948070423857933","uniqueId":"x"},"liveRoom":{"status":2}},"statusCode":0})", &lk, &why));
    CHECK(lk.roomId == "7716948070423857933" && lk.live());
    CHECK(tt::readRoomLookup(R"({"data":{"user":{"roomId":"1"},"liveRoom":{"status":4}}})", &lk, &why) && !lk.live());
    CHECK(!tt::readRoomLookup(R"({"statusCode":19881007,"message":"user_not_found"})", &lk, &why) && why == "user_not_found");

    if (g_failures) std::cerr << g_failures << " checks failed\n";
    return g_failures ? 1 : 0;
}
