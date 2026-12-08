#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace walletlogic {
struct Plan {
    bool valid = false, atLimit = false;
    int64_t target = 0;
    std::array<int64_t, 8> quantities{};
};
inline Plan plan(const int64_t* quantities, unsigned count, int64_t current,
                 int64_t requested, int64_t limit, bool absolute) {
    Plan p;
    if (!count || count > 8 || current < 0 || current > 1000000000000LL || requested < 1 || limit < 1) return p;
    for (unsigned i = 0; i < count; ++i) {
        if (quantities[i] < 0 || quantities[i] > 1000000000000LL) return p;
        p.quantities[i] = quantities[i];
    }
    if (!absolute && current >= limit) { p.atLimit = true; return p; }
    requested = std::min(requested, limit);
    p.target = absolute ? requested : std::min(limit, current + requested);
    const int64_t delta = p.target - current;
    if (delta >= 0) p.quantities[0] += delta;
    else {
        int64_t cut = -delta;
        for (unsigned i = count; i > 0 && cut > 0; --i) {
            const int64_t take = std::min(std::max<int64_t>(0, p.quantities[i - 1] - 1), cut);
            p.quantities[i - 1] -= take; cut -= take;
        }
        if (cut) return p;
    }
    p.valid = p.quantities[0] >= 1;
    return p;
}
} // namespace walletlogic
