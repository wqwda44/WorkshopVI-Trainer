#pragma once
#include <cstddef>
#include <cstdint>

namespace dualsense {
struct State {
    uint16_t buttons=0;
    uint8_t leftTrigger=0, rightTrigger=0;
    int16_t lx=0, ly=0, rx=0, ry=0;
};
inline int16_t axis(uint8_t v, bool invert=false) {
    int value=v>=128 ? (int(v)-128)*32767/127 : (int(v)-128)*256;
    if (invert) value=value==-32768 ? 32767 : -value;
    return static_cast<int16_t>(value);
}
// USB 0x01, Bluetooth basic 0x01, Bluetooth enhanced 0x31.
// The basic BT packet has its buttons before triggers; enhanced reports have a counter before buttons.
inline bool decode(const uint8_t* data, std::size_t size, State& out) {
    out={};
    if (!data || size<10) return false;
    bool basic=false;
    std::size_t offset=0;
    if (data[0]==0x31) { if(size<12)return false;offset=2; }
    else if(data[0]==0x01) { basic=size==10 || size==78;offset=1;if(!basic && size<64)return false; }
    else return false;
    const auto* p=data+offset;
    const auto face=p[basic?4:7], shoulder=p[basic?5:8];
    static constexpr uint16_t hat[]={1,9,8,10,2,6,4,5,0};
    const auto direction=face&15;
    if(direction>8)return false;
    out.buttons=hat[direction];
    if(face&0x10)out.buttons|=0x4000; // square -> X
    if(face&0x20)out.buttons|=0x1000; // cross -> A
    if(face&0x40)out.buttons|=0x2000; // circle -> B
    if(face&0x80)out.buttons|=0x8000; // triangle -> Y
    if(shoulder&1)out.buttons|=0x0100;
    if(shoulder&2)out.buttons|=0x0200;
    if(shoulder&0x10)out.buttons|=0x0020;
    if(shoulder&0x20)out.buttons|=0x0010;
    if(shoulder&0x40)out.buttons|=0x0040;
    if(shoulder&0x80)out.buttons|=0x0080;
    out.leftTrigger=p[basic?7:4]; out.rightTrigger=p[basic?8:5];
    if(!out.leftTrigger && (shoulder&4))out.leftTrigger=255;
    if(!out.rightTrigger && (shoulder&8))out.rightTrigger=255;
    out.lx=axis(p[0]);out.ly=axis(p[1],true);out.rx=axis(p[2]);out.ry=axis(p[3],true);
    return true;
}
bool poll(State& out);  // shared, read-only, nonblocking HID fallback; no output/feature reports
void shutdown();
}
