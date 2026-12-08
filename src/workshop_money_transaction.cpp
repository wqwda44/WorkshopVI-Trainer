// worldsmith by worldsmithh and the worldsmith contributors (GPL-3.0-or-later).
// Cash transaction: core/src/spawn.rs::give_cash; bank operation: garage.rs::create_stack.
// Adapted for WorkshopVI's ViceHook script fibers, with build/signature checks and receipts.
// Source: WorldSmithTrainerVI commit 71842047586d8cefcdbc9472be070a5c6d844227.
// Preserve licenses/WorldSmith-NOTICE.md and visible in-game credits.
#include "kerosene.h"
#include "workshop_money_transaction.hpp"
#include "workshop_money_receipt.hpp"
#include <array>

namespace moneytx {
#ifdef WORKSHOP_MONEY_TEST
bool testRead(uint64_t,void*,size_t);
uintptr_t testFunction(uint32_t);
#endif
namespace {
constexpr uint32_t Cash=0x7C407083, Reason=0xBC9403C8, BankSlot=0x9E5F7B71;
constexpr uint64_t Local=0xAB56E38, Resolve=0x50AB0D0, CashAdd=0x11FC930, None=0xAB3CD80;
constexpr uint64_t Begin=0x2EC2410, Init=0x2EBA520, AddOp=0x15A4F20, DropOp=0xBFE920, Submit=0xDAABA0;
constexpr uint64_t CashGetter=0xB7C9E0;
uint64_t base=0;
int checked=0;
bool fault=false;
struct Sig { uint32_t rva; uint8_t bytes[12]; };
const Sig sigs[]={
    {Resolve,{0x48,0x83,0xEC,0x28,0xE8,0x17,0,0,0,0x48,0x85,0xC0}},
    {CashAdd,{0x4D,0x85,0xC9,0x0F,0x8F,0xA7,0x7E,0xCC,0x01,0x8B,0x05,0x41}},
    {Begin,{0x48,0x83,0xEC,0x28,0x89,0xD0,0x48,0x8D,0x54,0x24,0x27,0x44}},
    {Init,{0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x81,0xEC,0x48}},
    {AddOp,{0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x18,0x02,0,0}},
    {DropOp,{0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48}},
    {Submit,{0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x89,0xD6,0x49,0x8B}},
    {CashGetter,{0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0x4D,0xA4,0xFD,0x09,0x48}},
};
bool copy(uint64_t at,void* out,size_t size) {
#ifdef WORKSHOP_MONEY_TEST
    return testRead(at,out,size);
#else
    SIZE_T got=0;
    return at>=0x10000 && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,size,&got) && got==size;
#endif
}
uintptr_t function(uint32_t rva) {
#ifdef WORKSHOP_MONEY_TEST
    return testFunction(rva);
#else
    return base+rva;
#endif
}
template<class T> bool read(uint64_t at,T& value) { return copy(at,&value,sizeof value); }
uint32_t itemHash(uint64_t item) {
    uint64_t def=0;uint32_t hash=0;
    return read(item+0x38,def) && def && read(def+8,hash) ? hash : 0;
}
bool inventory(uint64_t& inv) {
    uint64_t local=0;uint32_t handle=0;
    if(!read(base+Local,local) || !local || !read(local+0x9C,handle) || !handle)return false;
    __try { inv=reinterpret_cast<uint64_t(*)(uint32_t)>(function(Resolve))(handle); }
    __except(EXCEPTION_EXECUTE_HANDLER) { fault=true;return false; }
    return inv>=0x10000;
}
struct Item { uint64_t ptr,parent;uint32_t hash,slot; };
std::vector<Item> items(uint64_t inv) {
    uint64_t storage=0,groups=0;uint32_t count=0;
    if(!read(inv+0x10,storage) || !storage || !read(storage+0x60,count) || count>1024 ||
       !read(storage+0x68,groups) || !groups)return {};
    std::vector<Item> result;
    for(uint32_t i=0;i<count;++i) {
        std::array<uint8_t,400> group{};
        if(!copy(groups+uint64_t(i)*400,group.data(),group.size()))return {};
        for(unsigned k=0;k<16;++k) {
            if(group[k]>=0x80)continue;
            Item item{};memcpy(&item.ptr,group.data()+32+k*24,8);
            if(!item.ptr || !read(item.ptr+0x30,item.parent) || !read(item.ptr+0x40,item.slot))continue;
            item.hash=itemHash(item.ptr);if(item.hash)result.push_back(item);
            if(result.size()>8192)return {};
        }
    }
    return result;
}
uint64_t account(const std::vector<Item>& all) {
    for(const auto& item:all) {
        if(item.hash!=0x00FC0216)continue;
        for(const auto& parent:all) if(parent.ptr==item.parent && parent.hash==0x33D93B8C)return item.ptr;
    }
    return 0;
}
bool cashBalance(int64_t& value) {
    __try { value=reinterpret_cast<int64_t(*)()>(function(CashGetter))();return value>=0; }
    __except(EXCEPTION_EXECUTE_HANDLER) { fault=true;return false; }
}
bool balance(uint64_t inv,uint64_t acct,bool bank,int64_t& value) {
    if(!bank)return cashBalance(value);
    if(itemHash(acct)!=0x00FC0216)return false;
    const auto all=items(inv);
    if(std::none_of(all.begin(),all.end(),[acct](const Item& item){return item.ptr==acct && item.hash==0x00FC0216;}))return false;
    value=0;
    for(const auto& item:all) {
        if(item.parent!=acct || item.hash!=Cash || item.slot!=BankSlot)continue;
        int64_t n=0;if(!read(item.ptr+0x18,n) || n<0 || n>1000000000000LL)return false;
        value+=n;
    }
    return value<=1000000000000LL;
}
int cashSubmit(uint64_t inv,int64_t amount,uint32_t& transaction) {
    uint64_t query=0;uint32_t none=0;
    if(!read(inv+0x198,query) || query<0x10000 || !read(base+None,none))return 0;
    transaction=none;const uint8_t flag=0;
    __try {
        reinterpret_cast<void(*)(uint64_t,uint32_t*,uint32_t,int64_t,uint32_t,const uint8_t*)>(function(CashAdd))
            (query,&transaction,Cash,amount,Reason,&flag);
    } __except(EXCEPTION_EXECUTE_HANDLER) { fault=true;return -1; }
    return transaction!=none ? 1 : 0;
}
int bankSubmit(uint64_t inv,uint64_t acct,int64_t amount,uint32_t& transaction) {
    alignas(16) std::array<uint8_t,0x240> op{};
    alignas(16) uint64_t guid[2]={},zero[2]={};
    if(!copy(acct+0x20,guid,sizeof guid))return 0;
    uint64_t txn=0;uint8_t accepted=0;
    __try {
        txn=reinterpret_cast<uint64_t(*)(uint64_t,uint32_t,uint8_t,uint64_t)>(function(Begin))(inv,Reason,0,0);
        if(!txn)return 0;
        reinterpret_cast<void(*)(void*,uint32_t,int64_t,const uint64_t*,uint32_t,uint8_t,uint32_t,const uint64_t*,uint64_t,uint8_t)>(function(Init))
            (op.data(),Cash,amount,guid,BankSlot,0,Reason,zero,0,1);
        accepted=reinterpret_cast<uint8_t(*)(uint64_t,void*,uint8_t)>(function(AddOp))(txn,op.data(),0);
        reinterpret_cast<void(*)(void*)>(function(DropOp))(op.data());
        reinterpret_cast<void(*)(uint64_t,uint32_t*,uint64_t*)>(function(Submit))(inv,&transaction,&txn);
    } __except(EXCEPTION_EXECUTE_HANDLER) { fault=true;return -1; }
    return accepted ? 1 : 0;
}
bool pending=false;
uint64_t pendingInv=0,pendingAccount=0;
int64_t pendingAmount=0;
Receipt outstanding;
}
bool supported() {
    if(fault)return false;
    if(checked)return checked>0;
    checked=-1;base=reinterpret_cast<uint64_t>(getGameBase());
    if(!base || getGameVersion()!=KEROSENE_GAME_BUILD)return false;
    for(const auto& sig:sigs) {
        uint8_t bytes[12]={};
        if(!copy(base+sig.rva,bytes,sizeof bytes) || memcmp(bytes,sig.bytes,sizeof bytes)) {
            util::log("money transaction: unsupported bytes at %08X",sig.rva);return false;
        }
    }
    checked=1;return true;
}
bool bankBalance(int64_t& value) {
    uint64_t inv=0;if(!supported() || !inventory(inv))return false;
    const auto acct=account(items(inv));return acct && balance(inv,acct,true,value);
}
Result credit(bool bank,int64_t amount,Receipt& receipt) {
    if(!supported())return fault ? Result::Faulted : Result::Unsupported;
    if(amount<=0 || amount>1000000)return Result::Invalid;
    if(pending) {
        receipt=outstanding;
        uint64_t current=0;
        if(inventory(current) && current==pendingInv && balance(pendingInv,pendingAccount,outstanding.bank,receipt.after) &&
           observe(receipt.before,receipt.after,pendingAmount)==Observation::Increased) {
            pending=false;return Result::Applied; // report the previous receipt, never submit it twice
        }
        return fault ? Result::Faulted : Result::Pending;
    }
    uint64_t inv=0;if(!inventory(inv))return Result::NoInventory;
    const auto acct=bank ? account(items(inv)) : 0;
    if(bank && !acct)return Result::NoAccount;
    receipt={};receipt.bank=bank;
    if(!balance(inv,acct,bank,receipt.before))return Result::NoInventory;
    receipt.after=receipt.before;
    const int submitted=bank ? bankSubmit(inv,acct,amount,receipt.transaction) : cashSubmit(inv,amount,receipt.transaction);
    if(submitted<0)return Result::Faulted;
    if(!submitted)return Result::Rejected;
    pending=true;pendingInv=inv;pendingAccount=acct;pendingAmount=amount;outstanding=receipt;
    util::log("money transaction: %s submit %lld, ID %08X, before %lld",bank ? "bank" : "cash",amount,receipt.transaction,receipt.before);
    const auto deadline=util::now()+3;
    for(int frame=0;frame<180 && util::now()<deadline;++frame) {
        WAIT(0);
        uint64_t current=0;
        if(!inventory(current) || current!=inv)break;
        if(!balance(inv,acct,bank,receipt.after))break;
        const auto result=observe(receipt.before,receipt.after,amount);
        if(result==Observation::Increased) {
            pending=false;
            util::log("money transaction: %s applied ID %08X, %lld -> %lld",bank ? "bank" : "cash",receipt.transaction,receipt.before,receipt.after);
            return Result::Applied;
        }
        if(result==Observation::Invalid)break;
    }
    util::log("money transaction: ID %08X accepted but balance unconfirmed; automatic resubmission blocked",receipt.transaction);
    return fault ? Result::Faulted : Result::Pending;
}
const char* text(Result r) {
    switch(r) {
        case Result::Applied:return "Transaction applied to inventory; verify a purchase";
        case Result::Pending:return "Transaction pending or unconfirmed; do not retry";
        case Result::Unsupported:return "Money transactions unavailable on this build";
        case Result::NoInventory:return "Player inventory is not ready";
        case Result::NoAccount:return "No bank account found";
        case Result::Invalid:return "Invalid credit amount";
        case Result::Rejected:return "Game refused the transaction or the wallet is full";
        case Result::Faulted:return "Money transaction faulted; disabled until restart";
    }
    return "Unknown transaction status";
}
}
