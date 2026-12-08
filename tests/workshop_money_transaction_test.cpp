// worldsmith by worldsmithh: GPL-3.0-or-later transaction-method provenance.
// Production backend with deterministic game memory/function adapters; no game code executes.
#include "kerosene.h"
#include "workshop_money_transaction.hpp"
#include <map>
#include <cstdlib>
namespace {
constexpr uint64_t Base=0x10000000, Inv=0x20000000, Group=0x21000000;
constexpr uint64_t Banks=0x30000000, Account=0x30010000, Savings=0x30020000, Cash=0x30030000, SavedCash=0x30040000;
std::map<uint64_t,uint8_t> memory;
int64_t cash=0,request=0;
int cashCalls=0,bankCalls=0,dropCalls=0;
bool reject=false,apply=true,bankRequest=false;
double clockTime=0;
void require(bool ok) { if(!ok)std::abort(); }
template<class T> void store(uint64_t at,T value) {
    const auto* bytes=reinterpret_cast<const uint8_t*>(&value);
    for(size_t i=0;i<sizeof value;++i)memory[at+i]=bytes[i];
}
template<class T> T load(uint64_t at) {
    T value{};auto* bytes=reinterpret_cast<uint8_t*>(&value);
    for(size_t i=0;i<sizeof value;++i)bytes[i]=memory.at(at+i);
    return value;
}
void addItem(int slot,uint64_t ptr,uint64_t parent,uint32_t hash,uint32_t itemSlot) {
    memory[Group+slot]=0;store<uint64_t>(Group+32+slot*24,ptr);
    store<uint64_t>(ptr+0x30,parent);store<uint32_t>(ptr+0x40,itemSlot);
    store<uint64_t>(ptr+0x38,ptr+0x1000);store<uint32_t>(ptr+0x1008,hash);
}
uint64_t resolve(uint32_t handle) { require(handle==42);return Inv; }
int64_t getter() { return cash; }
void cashAdd(uint64_t query,uint32_t* txn,uint32_t item,int64_t amount,uint32_t reason,const uint8_t* flag) {
    require(query==Inv+0x5000 && item==0x7C407083 && reason==0xBC9403C8 && *flag==0);
    ++cashCalls;
    if(reject)return;
    *txn=100+cashCalls;request=amount;bankRequest=false;
}
uint64_t begin(uint64_t inv,uint32_t reason,uint8_t flag,uint64_t extra) {
    require(inv==Inv && reason==0xBC9403C8 && !flag && !extra);++bankCalls;
    return reject ? 0 : 0x40000000;
}
void init(void* op,uint32_t item,int64_t amount,const uint64_t* guid,uint32_t slot,uint8_t flag,uint32_t reason,const uint64_t* zero,uint64_t extra,uint8_t mode) {
    require(reinterpret_cast<uintptr_t>(op)%16==0 && item==0x7C407083 && guid[0]==123 && guid[1]==456);
    require(slot==0x9E5F7B71 && !flag && reason==0xBC9403C8 && !zero[0] && !zero[1] && !extra && mode==1);
    request=amount;bankRequest=true;
}
uint8_t addOp(uint64_t txn,void*,uint8_t flag) { require(txn==0x40000000 && !flag);return 1; }
void drop(void*) { ++dropCalls; }
void submit(uint64_t inv,uint32_t* id,uint64_t* txn) { require(inv==Inv && *txn==0x40000000);*id=200+bankCalls;*txn=0; }
}
extern "C" void* getGameBase() { return reinterpret_cast<void*>(Base); }
extern "C" uint32_t getGameVersion() { return KEROSENE_GAME_BUILD; }
extern "C" void scriptWait(DWORD) {
    clockTime+=0.05;
    if(!apply || !request)return;
    if(bankRequest)store<int64_t>(Cash+0x18,load<int64_t>(Cash+0x18)+request);
    else cash=std::min<int64_t>(20000,cash+request);
    request=0;
}
namespace util { void log(const char*,...) {} double now() { return clockTime; } }
namespace moneytx {
bool testRead(uint64_t at,void* out,size_t size) {
    auto* bytes=static_cast<uint8_t*>(out);
    for(size_t i=0;i<size;++i) { const auto it=memory.find(at+i);if(it==memory.end())return false;bytes[i]=it->second; }
    return true;
}
uintptr_t testFunction(uint32_t rva) {
    switch(rva) {
        case 0x50AB0D0:return reinterpret_cast<uintptr_t>(&resolve);
        case 0xB7C9E0:return reinterpret_cast<uintptr_t>(&getter);
        case 0x11FC930:return reinterpret_cast<uintptr_t>(&cashAdd);
        case 0x2EC2410:return reinterpret_cast<uintptr_t>(&begin);
        case 0x2EBA520:return reinterpret_cast<uintptr_t>(&init);
        case 0x15A4F20:return reinterpret_cast<uintptr_t>(&addOp);
        case 0xBFE920:return reinterpret_cast<uintptr_t>(&drop);
        case 0xDAABA0:return reinterpret_cast<uintptr_t>(&submit);
    }
    std::abort();
}
}
int main() {
    struct Sig {uint32_t rva;uint8_t bytes[12];};
    const Sig sigs[]={
        {0x50AB0D0,{0x48,0x83,0xEC,0x28,0xE8,0x17,0,0,0,0x48,0x85,0xC0}},
        {0x11FC930,{0x4D,0x85,0xC9,0x0F,0x8F,0xA7,0x7E,0xCC,0x01,0x8B,0x05,0x41}},
        {0x2EC2410,{0x48,0x83,0xEC,0x28,0x89,0xD0,0x48,0x8D,0x54,0x24,0x27,0x44}},
        {0x2EBA520,{0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x81,0xEC,0x48}},
        {0x15A4F20,{0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x18,0x02,0,0}},
        {0xBFE920,{0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48}},
        {0xDAABA0,{0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x89,0xD6,0x49,0x8B}},
        {0xB7C9E0,{0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0x4D,0xA4,0xFD,0x09,0x48}}
    };
    for(const auto& sig:sigs)for(unsigned i=0;i<12;++i)memory[Base+sig.rva+i]=sig.bytes[i];
    store<uint64_t>(Base+0xAB56E38,0x18000000);store<uint32_t>(0x18000000+0x9C,42);
    store<uint64_t>(Inv+0x198,Inv+0x5000);store<uint32_t>(Base+0xAB3CD80,0);
    store<uint64_t>(Inv+0x10,Inv+0x2000);store<uint32_t>(Inv+0x2000+0x60,1);store<uint64_t>(Inv+0x2000+0x68,Group);
    for(unsigned i=0;i<400;++i)memory[Group+i]=i<16 ? 0x80 : 0;
    addItem(0,Banks,0,0x33D93B8C,0);addItem(1,Account,Banks,0x00FC0216,0);addItem(2,Savings,Banks,0x00FC0216,0);
    addItem(3,Cash,Account,0x7C407083,0x9E5F7B71);addItem(4,SavedCash,Savings,0x7C407083,0x9E5F7B71);
    store<int64_t>(Cash+0x18,1000);store<int64_t>(SavedCash+0x18,50000);
    store<uint64_t>(Account+0x20,123);store<uint64_t>(Account+0x28,456);
    using namespace moneytx;
    Receipt r;
    require(supported());
    require(credit(false,1000,r)==Result::Applied && r.before==0 && r.after==1000 && cashCalls==1);
    cash=19950;require(credit(false,1000,r)==Result::Applied && r.after==20000);
    reject=true;require(credit(false,1000,r)==Result::Rejected);reject=false;
    require(credit(true,500,r)==Result::Applied && r.before==1000 && r.after==1500 && bankCalls==1 && dropCalls==1);
    require(load<int64_t>(SavedCash+0x18)==50000); // other account is preserved
    memory[Group+1]=memory[Group+2]=0x80;
    require(credit(true,500,r)==Result::NoAccount);
    memory[Group+1]=memory[Group+2]=0;
    cash=0;apply=false;
    require(credit(false,500,r)==Result::Pending);
    const auto submissions=cashCalls;
    require(credit(false,500,r)==Result::Pending && cashCalls==submissions);
    cash=500;
    require(credit(true,1000,r)==Result::Applied && !r.bank && r.after==500 && cashCalls==submissions && bankCalls==1);
    require(credit(false,0,r)==Result::Invalid && cashCalls==submissions);
    return 0;
}
