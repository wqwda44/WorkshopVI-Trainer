#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace performance {
struct Window {
    std::array<double, 120> values{};
    std::size_t next = 0, count = 0;
    double sum = 0;
    void add(double value) {
        if (!std::isfinite(value) || value < 0) return;
        sum -= values[next];
        values[next] = value;
        sum += value;
        next = (next + 1) % values.size();
        count = std::min(values.size(), count + 1);
    }
    double average() const { return count ? sum / double(count) : 0; }
    double peak() const { return *std::max_element(values.begin(), values.end()); }
};
int buildMenu();
void begin(double now);
void stamp(int group);  // 0 menu, 1 features, 2 overlays
void off();
}  // namespace performance
