#include "workshop_performance.hpp"
#include <limits>

int main() {
    performance::Window window;
    if (window.average() != 0 || window.peak() != 0) return 1;
    window.add(100);
    for (int i = 0; i < 119; ++i) window.add(1);
    if (window.count != 120 || window.peak() != 100) return 2;
    window.add(1);  // the spike has now left the rolling window
    if (window.average() != 1 || window.peak() != 1) return 3;
    window.add(std::numeric_limits<double>::quiet_NaN());
    window.add(-1);
    window.add(std::numeric_limits<double>::infinity());
    if (window.average() != 1 || window.count != 120) return 4;
    return 0;
}
