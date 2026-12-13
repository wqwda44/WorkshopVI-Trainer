// Workshop Trainer - reading a TikTok LIVE: the protobuf wire format, gzip, and the few messages stream mode uses.
// Header-only and free of Windows and game code, so the tests run it on bytes captured from a real stream.
//
// Field numbers follow tiktok-live-proto 0.2.4 (schema "v3") as used by TikTok-Live-Connector 2.6: WebcastPushFrame,
// ProtoMessageFetchResult, BaseProtoMessage, and the Gift / Like / Chat / Social messages. Unknown fields are skipped,
// so additions on TikTok's side don't break reading; a renumbered field would.
#pragma once
#include "workshop_json.hpp"
#include "workshop_live.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace workshop::tiktok {

// ---- protobuf wire format ----
struct Field {
    uint32_t num = 0;
    int wire = 0;
    uint64_t v = 0;          // varint / fixed value
    std::string_view bytes;  // length-delimited value
};

class Reader {
public:
    explicit Reader(std::string_view b) : b_(b) {}
    bool next(Field* f) {
        if (p_ >= b_.size()) return false;
        uint64_t key = 0;
        if (!varint(&key)) return fail();
        f->num = uint32_t(key >> 3);
        f->wire = int(key & 7);
        f->bytes = {};
        f->v = 0;
        switch (f->wire) {
        case 0: if (!varint(&f->v)) return fail(); break;
        case 1: if (p_ + 8 > b_.size()) return fail(); std::memcpy(&f->v, b_.data() + p_, 8); p_ += 8; break;
        case 2: {
            uint64_t n = 0;
            if (!varint(&n) || n > b_.size() - p_) return fail();
            f->bytes = b_.substr(p_, size_t(n));
            p_ += size_t(n);
            break;
        }
        case 5: { uint32_t x = 0; if (p_ + 4 > b_.size()) return fail(); std::memcpy(&x, b_.data() + p_, 4); f->v = x; p_ += 4; break; }
        default: return fail();
        }
        return true;
    }
    bool ok() const { return ok_; }
private:
    bool varint(uint64_t* out) {
        uint64_t v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (p_ >= b_.size()) return false;
            const uint8_t c = uint8_t(b_[p_++]);
            v |= uint64_t(c & 0x7F) << shift;
            if (!(c & 0x80)) { *out = v; return true; }
        }
        return false;
    }
    bool fail() { ok_ = false; p_ = b_.size(); return false; }
    std::string_view b_;
    size_t p_ = 0;
    bool ok_ = true;
};

class Writer {
public:
    void varint(uint32_t num, uint64_t v) { key(num, 0); raw(v); }
    void bytes(uint32_t num, std::string_view s) { key(num, 2); raw(s.size()); out.append(s.data(), s.size()); }
    std::string out;
private:
    void key(uint32_t num, int wire) { raw((uint64_t(num) << 3) | uint64_t(wire)); }
    void raw(uint64_t v) {
        while (v >= 0x80) { out.push_back(char(uint8_t(v) | 0x80)); v >>= 7; }
        out.push_back(char(uint8_t(v)));
    }
};

// ---- gzip (RFC 1952) around deflate (RFC 1951) ----
class Inflater {
public:
    Inflater(std::string_view in, std::string* out, size_t limit) : in_(in), out_(out), limit_(limit) {}
    bool run() {
        int last = 0;
        do {
            last = bit();
            const int type = bits(2);
            bool ok = false;
            if (type == 0) ok = stored();
            else if (type == 1) ok = fixed();
            else if (type == 2) ok = dynamic();
            if (!ok || err_) return false;
        } while (!last);
        return !err_;
    }
private:
    struct Huffman { uint16_t count[16] = {}; uint16_t symbol[320] = {}; };
    std::string_view in_;
    std::string* out_;
    size_t limit_, pos_ = 0;
    uint32_t buf_ = 0;
    int cnt_ = 0;
    bool err_ = false;

    int bit() {
        if (cnt_ == 0) {
            if (pos_ >= in_.size()) { err_ = true; return 0; }
            buf_ = uint8_t(in_[pos_++]);
            cnt_ = 8;
        }
        const int b = int(buf_ & 1);
        buf_ >>= 1;
        --cnt_;
        return b;
    }
    int bits(int need) {
        int v = 0;
        for (int i = 0; i < need; ++i) v |= bit() << i;
        return v;
    }
    static bool build(Huffman& h, const uint8_t* length, int n) {
        for (int len = 0; len < 16; ++len) h.count[len] = 0;
        for (int s = 0; s < n; ++s) ++h.count[length[s]];
        if (h.count[0] == n) return true;
        int left = 1;
        for (int len = 1; len < 16; ++len) {
            left <<= 1;
            left -= h.count[len];
            if (left < 0) return false;
        }
        uint16_t offs[16] = {};
        for (int len = 1; len < 15; ++len) offs[len + 1] = uint16_t(offs[len] + h.count[len]);
        for (int s = 0; s < n; ++s)
            if (length[s]) h.symbol[offs[length[s]]++] = uint16_t(s);
        return true;
    }
    int decode(const Huffman& h) {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            code |= bit();
            const int count = h.count[len];
            if (code - count < first) return h.symbol[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
            if (err_) return -1;
        }
        return -1;
    }
    bool put(char c) {
        if (out_->size() >= limit_) return false;
        out_->push_back(c);
        return true;
    }
    bool codes(const Huffman& lencode, const Huffman& distcode) {
        static const uint16_t lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const uint8_t lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const uint16_t dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
                                           4097, 6145, 8193, 12289, 16385, 24577};
        static const uint8_t dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;) {
            int sym = decode(lencode);
            if (sym < 0 || err_) return false;
            if (sym < 256) { if (!put(char(sym))) return false; continue; }
            if (sym == 256) return true;
            sym -= 257;
            if (sym >= 29) return false;
            const size_t len = size_t(lbase[sym]) + size_t(bits(lext[sym]));
            const int dsym = decode(distcode);
            if (dsym < 0 || dsym >= 30) return false;
            const size_t dist = size_t(dbase[dsym]) + size_t(bits(dext[dsym]));
            if (err_ || dist > out_->size()) return false;
            for (size_t i = 0; i < len; ++i)
                if (!put((*out_)[out_->size() - dist])) return false;
        }
    }
    bool stored() {
        buf_ = 0;
        cnt_ = 0;
        if (pos_ + 4 > in_.size()) return false;
        const unsigned len = uint8_t(in_[pos_]) | (unsigned(uint8_t(in_[pos_ + 1])) << 8);
        const unsigned nlen = uint8_t(in_[pos_ + 2]) | (unsigned(uint8_t(in_[pos_ + 3])) << 8);
        pos_ += 4;
        if (len != (~nlen & 0xFFFF) || pos_ + len > in_.size()) return false;
        for (unsigned i = 0; i < len; ++i)
            if (!put(in_[pos_ + i])) return false;
        pos_ += len;
        return true;
    }
    bool fixed() {
        static Huffman lencode, distcode;
        static bool made = false;
        if (!made) {
            uint8_t lengths[288];
            int s = 0;
            for (; s < 144; ++s) lengths[s] = 8;
            for (; s < 256; ++s) lengths[s] = 9;
            for (; s < 280; ++s) lengths[s] = 7;
            for (; s < 288; ++s) lengths[s] = 8;
            build(lencode, lengths, 288);
            for (s = 0; s < 30; ++s) lengths[s] = 5;
            build(distcode, lengths, 30);
            made = true;
        }
        return codes(lencode, distcode);
    }
    bool dynamic() {
        static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        uint8_t lengths[320] = {};
        const int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
        if (nlen > 286 || ndist > 30) return false;
        for (int i = 0; i < ncode; ++i) lengths[order[i]] = uint8_t(bits(3));
        Huffman lencode, distcode;
        if (!build(lencode, lengths, 19)) return false;
        int index = 0;
        while (index < nlen + ndist) {
            int sym = decode(lencode);
            if (sym < 0 || err_) return false;
            if (sym < 16) { lengths[index++] = uint8_t(sym); continue; }
            uint8_t len = 0;
            int rep = 0;
            if (sym == 16) {
                if (index == 0) return false;
                len = lengths[index - 1];
                rep = 3 + bits(2);
            } else if (sym == 17) rep = 3 + bits(3);
            else rep = 11 + bits(7);
            if (index + rep > nlen + ndist) return false;
            while (rep--) lengths[index++] = len;
        }
        if (lengths[256] == 0) return false;
        if (!build(lencode, lengths, nlen) || !build(distcode, lengths + nlen, ndist)) return false;
        return codes(lencode, distcode);
    }
};

// gzip data -> its contents; false on anything malformed or past `limit` bytes.
inline bool gunzip(std::string_view in, std::string* out, size_t limit = size_t(16) << 20) {
    out->clear();
    if (in.size() < 18 || uint8_t(in[0]) != 0x1F || uint8_t(in[1]) != 0x8B || in[2] != 8) return false;
    const uint8_t flags = uint8_t(in[3]);
    size_t p = 10;
    if (flags & 4) {
        if (p + 2 > in.size()) return false;
        p += 2 + (uint8_t(in[p]) | (size_t(uint8_t(in[p + 1])) << 8));
    }
    if (flags & 8) { while (p < in.size() && in[p]) ++p; ++p; }
    if (flags & 16) { while (p < in.size() && in[p]) ++p; ++p; }
    if (flags & 2) p += 2;
    if (p >= in.size()) return false;
    return Inflater(in.substr(p), out, limit).run();
}
inline bool isGzip(std::string_view b) { return b.size() > 2 && uint8_t(b[0]) == 0x1F && uint8_t(b[1]) == 0x8B && b[2] == 8; }

// ---- TikTok's containers ----
struct PushFrame {
    uint64_t seqId = 0, logId = 0;
    std::string payloadEncoding, payloadType;
    std::string_view payload;
};
inline bool readPushFrame(std::string_view b, PushFrame* f) {
    Reader r(b);
    Field x;
    while (r.next(&x)) {
        switch (x.num) {
        case 1: f->seqId = x.v; break;
        case 2: f->logId = x.v; break;
        case 6: f->payloadEncoding = std::string(x.bytes); break;
        case 7: f->payloadType = std::string(x.bytes); break;
        case 8: f->payload = x.bytes; break;
        default: break;
        }
    }
    return r.ok();
}

struct FetchResult {
    std::vector<std::pair<std::string, std::string_view>> messages;  // (method, payload)
    std::string cursor, internalExt, pushServer;
    std::vector<std::pair<std::string, std::string>> routeParams;
    bool needAck = false;
};
inline bool readFetchResult(std::string_view b, FetchResult* out) {
    Reader r(b);
    Field x;
    while (r.next(&x)) {
        switch (x.num) {
        case 1: {
            Reader m(x.bytes);
            Field y;
            std::string method;
            std::string_view payload;
            while (m.next(&y)) {
                if (y.num == 1) method = std::string(y.bytes);
                else if (y.num == 2) payload = y.bytes;
            }
            out->messages.emplace_back(method, payload);
            break;
        }
        case 2: out->cursor = std::string(x.bytes); break;
        case 5: out->internalExt = std::string(x.bytes); break;
        case 7: {
            Reader m(x.bytes);
            Field y;
            std::string k, v;
            while (m.next(&y)) {
                if (y.num == 1) k = std::string(y.bytes);
                else if (y.num == 2) v = std::string(y.bytes);
            }
            if (!k.empty()) out->routeParams.emplace_back(k, v);
            break;
        }
        case 9: out->needAck = x.v != 0; break;
        case 10: out->pushServer = std::string(x.bytes); break;
        default: break;
        }
    }
    return r.ok();
}

// Frames we send.
inline std::string pushFrame(std::string_view type, std::string_view payload, uint64_t logId = 0) {
    Writer w;
    if (logId) w.varint(2, logId);
    w.bytes(6, "pb");
    w.bytes(7, type);
    w.bytes(8, payload);
    return w.out;
}
inline std::string heartbeat(uint64_t roomId, uint64_t seq) {
    Writer hb;
    hb.varint(1, roomId);
    hb.varint(2, seq);
    return pushFrame("hb", hb.out);
}
inline std::string enterRoom(uint64_t roomId, uint64_t uniqueId) {
    Writer m;
    m.varint(1, roomId);
    m.varint(4, 12);           // live_id: the same for every stream (TikTok-Live-Connector, from the Android app)
    m.bytes(5, "audience");
    m.varint(8, uniqueId);
    m.bytes(9, "0");
    return pushFrame("im_enter_room", m.out);
}
inline std::string ack(uint64_t logId, std::string_view internalExt) { return pushFrame("ack", internalExt, logId); }

// ---- the messages stream mode turns into events ----
struct UserName { std::string nickname, handle; };
inline UserName readUser(std::string_view b) {
    UserName u;
    Reader r(b);
    Field x;
    while (r.next(&x)) {
        if (x.num == 3) u.nickname = std::string(x.bytes);
        else if (x.num == 38) u.handle = std::string(x.bytes);
    }
    return u;
}
inline std::string shownName(const UserName& u) { return !u.nickname.empty() ? u.nickname : !u.handle.empty() ? u.handle : std::string("?"); }

// A gift. Streakable gifts (type 1) arrive again and again while the combo runs; only the last one (repeatEnd) counts,
// with the whole combo. false: not (yet) an event.
inline bool readGift(std::string_view b, live::Event* e) {
    Reader r(b);
    Field x;
    UserName user;
    int repeat = 1, giftType = 0, diamonds = 0;
    bool repeatEnd = false;
    std::string name;
    while (r.next(&x)) {
        switch (x.num) {
        case 5: repeat = int(x.v); break;
        case 7: user = readUser(x.bytes); break;
        case 9: repeatEnd = x.v != 0; break;
        case 15: {
            Reader g(x.bytes);
            Field y;
            while (g.next(&y)) {
                if (y.num == 11) giftType = int(y.v);
                else if (y.num == 12) diamonds = int(y.v);
                else if (y.num == 16) name = std::string(y.bytes);
            }
            break;
        }
        default: break;
        }
    }
    if (giftType == 1 && !repeatEnd) return false;
    if (repeat < 1) repeat = 1;
    e->kind = live::Kind::Gift;
    e->user = shownName(user);
    e->what = name.empty() ? std::string("Gift") : name;
    e->count = repeat;
    e->coins = std::max(1, diamonds) * repeat;
    return true;
}
inline bool readLike(std::string_view b, live::Event* e) {
    Reader r(b);
    Field x;
    int count = 0;
    UserName user;
    while (r.next(&x)) {
        if (x.num == 2) count = int(x.v);
        else if (x.num == 5) user = readUser(x.bytes);
    }
    if (count <= 0) return false;
    e->kind = live::Kind::Likes;
    e->user = shownName(user);
    e->count = count;
    return true;
}
inline bool readChat(std::string_view b, live::Event* e) {
    Reader r(b);
    Field x;
    UserName user;
    std::string text;
    while (r.next(&x)) {
        if (x.num == 2) user = readUser(x.bytes);
        else if (x.num == 3) text = std::string(x.bytes);
    }
    if (text.empty()) return false;
    e->kind = live::Kind::Chat;
    e->user = shownName(user);
    e->what = text;
    return true;
}
// A follow or a share: told apart by the display text key of the message ("...follow...", "...share...").
inline bool readSocial(std::string_view b, live::Event* e) {
    Reader r(b);
    Field x;
    UserName user;
    std::string key;
    while (r.next(&x)) {
        if (x.num == 2) user = readUser(x.bytes);
        else if (x.num == 1) {
            Reader c(x.bytes);
            Field y;
            while (c.next(&y)) {
                if (y.num != 8) continue;
                Reader t(y.bytes);
                Field z;
                while (t.next(&z))
                    if (z.num == 1) key = std::string(z.bytes);
            }
        }
    }
    if (key.find("follow") != std::string::npos) e->kind = live::Kind::Follow;
    else if (key.find("share") != std::string::npos) e->kind = live::Kind::Share;
    else return false;
    e->user = shownName(user);
    return true;
}

// Every event in a fetch result.
inline std::vector<live::Event> eventsOf(const FetchResult& fr) {
    std::vector<live::Event> out;
    for (const auto& m : fr.messages) {
        live::Event e;
        bool ok = false;
        if (m.first == "WebcastGiftMessage") ok = readGift(m.second, &e);
        else if (m.first == "WebcastLikeMessage") ok = readLike(m.second, &e);
        else if (m.first == "WebcastChatMessage") ok = readChat(m.second, &e);
        else if (m.first == "WebcastSocialMessage") ok = readSocial(m.second, &e);
        if (ok) out.push_back(std::move(e));
    }
    return out;
}

// TikTok's /api-live/user/room answer: the room id and whether the creator is live (liveRoom.status 2).
struct RoomLookup { std::string roomId; int status = 0; bool live() const { return status == 2; } };
inline bool readRoomLookup(std::string_view text, RoomLookup* out, std::string* why) {
    json::Value root;
    if (!json::parse(text, &root, why)) return false;
    const json::Value* data = root.get("data");
    if (!data || !data->isObject()) {
        const std::string msg = root.str("message");
        *why = msg.empty() ? "no such TikTok user" : msg;
        return false;
    }
    if (const json::Value* user = data->get("user")) {
        if (const json::Value* id = user->get("roomId")) {
            if (id->isString()) out->roomId = id->s;
            else if (id->type == json::Value::Type::Number) out->roomId = std::to_string(uint64_t(id->n));
        }
    }
    if (const json::Value* room = data->get("liveRoom"))
        if (const json::Value* st = room->get("status"); st && st->type == json::Value::Type::Number) out->status = int(st->n);
    return true;
}

}  // namespace workshop::tiktok
