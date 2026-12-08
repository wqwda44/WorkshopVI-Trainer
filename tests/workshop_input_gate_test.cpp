// Tests for the gate adapted from worldsmith by worldsmithh (GPL-3.0-or-later).
// See licenses/WorldSmith-NOTICE.md.
#include "kerosene.h"
#include "workshop_input_gate.hpp"
#include <cstdlib>

namespace {
void require(bool ok) { if(!ok)std::abort(); }
uint8_t* image=nullptr;
void* marker=reinterpret_cast<void*>(0x12345000);
int button(void* p,int id,int down) { require(p==marker && id==7);return down; }
float trigger(void* p,int id,float value,float fourth,float stack) {
    require(p==marker && id==7);return value+fourth+stack;
}
float stick(void* p,float x,float y) { require(p==marker);return x+y; }
uint64_t callTarget(uint8_t* at) {
    int32_t n=0;require(*at==0xE8);memcpy(&n,at+1,4);return uint64_t(at+5)+n;
}
void setCall(uint8_t* at,uint64_t to) {
    *at=0xE8;const auto n=int32_t(to-uint64_t(at+5));memcpy(at+1,&n,4);
}
void executableStubs() {
    auto* p=static_cast<uint8_t*>(VirtualAlloc(nullptr,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));require(p!=nullptr);
    auto* deadline=reinterpret_cast<uint64_t*>(p);auto* clock=reinterpret_cast<uint64_t*>(p+8);
    *clock=100;
    const uint64_t targets[]={uint64_t(&button),uint64_t(&trigger),uint64_t(&stick)};
    for(int i=0;i<3;++i) {
        auto* at=p+inputgate::first+i*inputgate::stride;
        const auto code=inputgate::stub(inputgate::Kind(i),uint64_t(at),uint64_t(deadline),targets[i],uint64_t(clock));
        require(code.size()<=inputgate::stride);memcpy(at,code.data(),code.size());
    }
    DWORD old=0;require(VirtualProtect(p+4096,4096,PAGE_EXECUTE_READ,&old)!=FALSE);
    FlushInstructionCache(GetCurrentProcess(),p+4096,4096);
    auto b=reinterpret_cast<decltype(&button)>(p+inputgate::first);
    auto t=reinterpret_cast<decltype(&trigger)>(p+inputgate::first+inputgate::stride);
    auto s=reinterpret_cast<decltype(&stick)>(p+inputgate::first+2*inputgate::stride);
    for(uint64_t until:{0ull,99ull,100ull,101ull}) {
        *deadline=until;const bool blocked=until>100;
        require(b(marker,7,123)==(blocked ? 0 : 123));
        require(t(marker,7,3,5,7)==(blocked ? 12 : 15)); // original stack/4th arguments survive
        require(s(marker,3,5)==(blocked ? 0 : 8));
    }
    *clock=102;require(b(marker,7,123)==123 && s(marker,3,5)==8); // stalled heartbeat expires
    VirtualFree(p,0,MEM_RELEASE);
}
}
extern "C" void* getGameBase() { return image; }
extern "C" uint32_t getGameVersion() { return KEROSENE_GAME_BUILD; }
namespace util { void log(const char*,...) {} }
int main(int argc,char**) {
    executableStubs();
    inputgate::Release release;
    require(!release.update(false,true));
    require(release.update(true,false));
    require(release.update(false,true)); // closing A/B/chord/trigger/stick held
    require(release.update(false,true));
    require(!release.update(false,false)); // released: game resumes
    require(!release.update(false,true)); // new gameplay press goes through
    image=static_cast<uint8_t*>(VirtualAlloc(nullptr,0x7B0000,MEM_RESERVE,PAGE_NOACCESS));require(image!=nullptr);
    require(VirtualAlloc(image+0x7A4000,4096,MEM_COMMIT,PAGE_EXECUTE_READWRITE)!=nullptr);
    for(const auto& site:inputgate::sites)setCall(image+site.call,uint64_t(image)+site.target);
    if(argc>1) {
        const auto& conflict=inputgate::sites[5];setCall(image+conflict.call,uint64_t(image)+conflict.target+1);
        require(!inputgate::tick(true));
        for(const auto& site:inputgate::sites)
            require(callTarget(image+site.call)==uint64_t(image)+site.target+(&site==&conflict ? 1 : 0));
        inputgate::shutdown();return 0;
    }
    require(inputgate::tick(true));
    const auto gate=callTarget(image+inputgate::sites[0].call)-inputgate::first;
    require(*reinterpret_cast<uint64_t*>(gate)!=0);
    for(size_t i=0;i<std::size(inputgate::sites);++i)
        require(callTarget(image+inputgate::sites[i].call)==gate+inputgate::first+i*inputgate::stride);
    require(inputgate::tick(false));require(*reinterpret_cast<uint64_t*>(gate)==0);
    require(inputgate::tick(true));
    const auto& changed=inputgate::sites[3];setCall(image+changed.call,uint64_t(image)+changed.target+1);
    inputgate::shutdown();require(*reinterpret_cast<uint64_t*>(gate)==0);
    for(const auto& site:inputgate::sites)
        require(callTarget(image+site.call)==uint64_t(image)+site.target+(&site==&changed ? 1 : 0));
    VirtualFree(image,0,MEM_RELEASE);
}
