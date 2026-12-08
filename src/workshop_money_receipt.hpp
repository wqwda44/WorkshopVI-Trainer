// Verification around transaction methods from worldsmith by worldsmithh.
// GPL-3.0-or-later; see licenses/WorldSmith-NOTICE.md.
#pragma once
#include <cstdint>
namespace moneytx {
enum class Observation { Waiting, Increased, Invalid };
inline Observation observe(int64_t before, int64_t after, int64_t requested) {
    if(before<0 || after<0 || requested<=0 || before>1000000000000LL || after>1000000000000LL)
        return Observation::Invalid;
    if(after==before)return Observation::Waiting;
    // The game can clamp at its own cap. Never claim the full requested amount if it credited less.
    if(after>before && after-before<=requested)return Observation::Increased;
    return Observation::Invalid;
}
}
