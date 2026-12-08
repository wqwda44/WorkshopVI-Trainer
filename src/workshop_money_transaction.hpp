// Transaction methods adapted from worldsmith by worldsmithh.
// GPL-3.0-or-later; preserve licenses/WorldSmith-NOTICE.md and the in-game credit.
#pragma once
#include <cstdint>
namespace moneytx {
enum class Result { Applied, Pending, Unsupported, NoInventory, NoAccount, Invalid, Rejected, Faulted };
struct Receipt { int64_t before=0, after=0; uint32_t transaction=0; bool bank=false; };
bool supported();
bool bankBalance(int64_t& balance);
Result credit(bool bank, int64_t amount, Receipt& receipt); // worker script fiber only; yields while checking
const char* text(Result result);
}
