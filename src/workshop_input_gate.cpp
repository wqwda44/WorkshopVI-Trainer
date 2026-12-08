// Input gate adapted from worldsmith by worldsmithh (GPL-3.0-or-later).
// core/src/padmenu.rs, commit 71842047586d8cefcdbc9472be070a5c6d844227.
// See licenses/WorldSmith-NOTICE.md. All 18 call targets are checked before patching.
#include "kerosene.h"
#include "workshop_input_gate.hpp"
#include <limits>

namespace inputgate {
namespace {
constexpr uint64_t clockAddress=0x7FFE0008;
uint64_t base=0;
uint8_t* page=nullptr;
bool installed=false,failed=false;
bool read(uint64_t at,void* out,size_t n) {
    SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),out,n,&got) && got==n;
}
bool target(uint64_t at,uint64_t& to) {
    uint8_t code[5];int32_t rel=0;
    if(!read(at,code,5) || code[0]!=0xE8)return false;
    memcpy(&rel,code+1,4);to=at+5+rel;return true;
}
bool redirect(uint64_t at,uint64_t expected,uint64_t to) {
    uint64_t current=0;const auto distance=int64_t(to)-int64_t(at+5);
    if(!target(at,current) || current!=expected || distance<INT32_MIN || distance>INT32_MAX)return false;
    // Every rel32 store here stays inside a cache line. Never replace another mod's patch.
    if(((at+1)&63)>60)return false;
    DWORD old=0;void* dest=reinterpret_cast<void*>(at+1);
    if(!VirtualProtect(dest,4,PAGE_EXECUTE_READWRITE,&old))return false;
    const int32_t rel=int32_t(distance);SIZE_T written=0;
    const bool ok=WriteProcessMemory(GetCurrentProcess(),dest,&rel,4,&written) && written==4;
    DWORD ignored=0;VirtualProtect(dest,4,old,&ignored);
    FlushInstructionCache(GetCurrentProcess(),dest,4);
    return ok;
}
uint8_t* allocNear(uint64_t at) {
    const auto start=at&~0xFFFFull;
    for(uint64_t d=0x10000;d<0x70000000;d+=0x10000) {
        for(const auto candidate:{start+d,start>d ? start-d : 0}) {
            if(candidate<0x10000)continue;
            MEMORY_BASIC_INFORMATION info{};
            if(!VirtualQuery(reinterpret_cast<void*>(candidate),&info,sizeof info) || info.State!=MEM_FREE)continue;
            auto* p=static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(candidate),8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
            if(p)return p;
        }
    }
    return nullptr;
}
void lease(uint64_t value) {
    if(page)InterlockedExchange64(reinterpret_cast<volatile LONG64*>(page),LONG64(value));
}
bool install() {
    if(installed)return true;
    if(failed)return false;
    failed=true;base=reinterpret_cast<uint64_t>(getGameBase());
    if(!base || getGameVersion()!=KEROSENE_GAME_BUILD)return false;
    for(const auto& site:sites) {
        uint64_t to=0;
        if(!target(base+site.call,to) || to!=base+site.target) {
            util::log("input gate: conflicting/unsupported game call at %08X; no patch installed",site.call);return false;
        }
    }
    page=allocNear(base+sites[0].call);
    if(!page)return false;
    // Writable lease and read/execute code occupy separate pages.
    for(size_t i=0;i<std::size(sites);++i) {
        const auto& site=sites[i];auto* at=page+first+i*stride;
        const auto bytes=stub(site.kind,uint64_t(at),uint64_t(page),base+site.target,clockAddress);
        if(bytes.size()>stride)return false;
        memcpy(at,bytes.data(),bytes.size());
    }
    DWORD old=0;
    if(!VirtualProtect(page+first,4096,PAGE_EXECUTE_READ,&old))return false;
    FlushInstructionCache(GetCurrentProcess(),page+first,4096);
    for(size_t i=0;i<std::size(sites);++i) {
        const auto& site=sites[i];
        if(!redirect(base+site.call,base+site.target,uint64_t(page+first+i*stride))) {
            shutdown();return false;
        }
    }
    installed=true;failed=false;
    util::log("input gate: game buttons, triggers and both sticks isolated (worldsmith by worldsmithh)");
    return true;
}
}
bool tick(bool block) {
    if(!block) { lease(0);return !failed; }
    if(!install())return false;
    uint64_t now=0;
    if(!read(clockAddress,&now,8)) { lease(0);return false; }
    lease(now+5000000);return true;
}
void shutdown() {
    lease(0);
    if(!page)return;
    for(size_t i=0;i<std::size(sites);++i)
        redirect(base+sites[i].call,uint64_t(page+first+i*stride),base+sites[i].target);
    installed=false;
    // Keep the tiny allocation alive: a game thread may still be inside a stub.
}
}
