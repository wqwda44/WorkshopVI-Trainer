#include "workshop_wallet.hpp"
#include <limits>
int main() {
    using walletlogic::plan;
    const int64_t split[] = {100, 9900};
    auto p = plan(split, 2, 10000, 50, 20000, true);
    if (!p.valid || p.target != 50 || p.quantities[0] + p.quantities[1] != 50 || p.quantities[1] < 1) return 1;
    const int64_t one[] = {19500};
    p = plan(one, 1, 19500, std::numeric_limits<int64_t>::max(), 20000, false);
    if (!p.valid || p.target != 20000 || p.quantities[0] != 20000) return 2;
    const int64_t full[] = {20000};
    if (!plan(full, 1, 20000, 1000, 20000, false).atLimit) return 3;
    if (plan(split, 0, 10000, 1000, 20000, false).valid) return 4; // empty wallet can't be fabricated
    if (plan(split, 2, 10000, 1, 20000, true).valid) return 5; // don't delete split stacks
    const int64_t bank[] = {100, 1000};
    p = plan(bank, 2, 3000, 500, 999999999, false); // includes 1900 outside stacks
    if (!p.valid || p.quantities[0] != 600 || p.quantities[1] != 1000 || p.target != 3500) return 6;
    if (plan(bank, 2, 3000, 100, 999999999, true).valid) return 7; // cannot remove external funds
    const int64_t invalid[] = {-1};
    if (plan(invalid, 1, 0, 100, 20000, true).valid) return 8;
    const int64_t excessive[] = {44250,18694};
    p=plan(excessive,1,44250,15000,15000,true);
    if(!p.valid || p.target!=15000 || p.quantities[0]!=15000) return 9;
    if(!plan(excessive,1,44250,1000,15000,false).atLimit) return 10;
    return 0;
}
