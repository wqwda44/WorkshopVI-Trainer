// Input gate adapted from worldsmith by worldsmithh (GPL-3.0-or-later).
// See licenses/WorldSmith-NOTICE.md; extended to the right stick and release handling.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace inputgate {
enum class Kind { Button, Trigger, Stick };
struct Site { uint32_t call, target; Kind kind; };
inline constexpr Site sites[] = {
    {0x7A4339,0x439EEB0,Kind::Button}, {0x7A4350,0x439EEB0,Kind::Button},
    {0x7A4364,0x439EEB0,Kind::Button}, {0x7A4378,0x439EEB0,Kind::Button},
    {0x7A438C,0x439EEB0,Kind::Button}, {0x7A43A0,0x439EEB0,Kind::Button},
    {0x7A43B4,0x439EEB0,Kind::Button}, {0x7A43CB,0x439EEB0,Kind::Button},
    {0x7A43E2,0x439EEB0,Kind::Button}, {0x7A43F6,0x439EEB0,Kind::Button},
    {0x7A440A,0x439EEB0,Kind::Button}, {0x7A4421,0x439EEB0,Kind::Button},
    {0x7A4438,0x439EEB0,Kind::Button}, {0x7A444E,0x439EEB0,Kind::Button},
    {0x7A4494,0x439EEF0,Kind::Trigger}, {0x7A44DD,0x439EEF0,Kind::Trigger},
    {0x7A4671,0x1FEC90,Kind::Stick}, {0x7A4689,0x20CD2B0,Kind::Stick},
};
inline constexpr size_t first=4096, stride=64;
// No call into the plugin from generated code: safe even after plugin unloading.
// clock and deadline are aligned 64-bit values, in 100 ns units.
inline std::vector<uint8_t> stub(Kind kind,uint64_t at,uint64_t deadline,uint64_t target,uint64_t clock) {
    std::vector<uint8_t> out{0x48,0xA1}; // mov rax,[clock]
    auto append=[&](auto n) { const auto* p=reinterpret_cast<const uint8_t*>(&n);out.insert(out.end(),p,p+sizeof n); };
    append(clock);
    out.insert(out.end(),{0x48,0x3B,0x05}); // cmp rax,[rip+deadline]
    append(int32_t(deadline-(at+out.size()+4)));
    if(kind==Kind::Button)out.insert(out.end(),{0x73,0x03,0x45,0x31,0xC0}); // jae skip; xor r8d,r8d
    else if(kind==Kind::Trigger)out.insert(out.end(),{0x73,0x04,0xC5,0xE8,0x57,0xD2}); // vxorps xmm2
    else out.insert(out.end(),{0x73,0x08,0xC5,0xF0,0x57,0xC9,0xC5,0xE8,0x57,0xD2}); // xmm1,xmm2
    out.insert(out.end(),{0xFF,0x25,0,0,0,0}); // tail jump, preserving stack arguments
    append(target);
    return out;
}
// Keep blocking after close while any physical button/axis or menu key is held.
class Release {
    bool armed=false;
public:
    bool update(bool menu,bool held) { armed=menu || (armed && held);return armed; }
};
bool tick(bool block); // refresh a 500 ms lease; false on unsupported/conflicting code
void shutdown();      // expire lease and restore only call sites still owned by us
}
