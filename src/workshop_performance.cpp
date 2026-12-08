#include "core.h"
#include "workshop_performance.hpp"

namespace performance {
namespace {
bool enabled = false, sampling = false;
unsigned frame = 0;
double last = 0, checkpoint = 0;
Window intervals;
std::array<Window, 3> groups;

std::string value(std::size_t group) {
    const auto& w = groups[group];
    return w.count ? util::fmt("%.3f / %.3f ms", w.average() * 1000, w.peak() * 1000) : "—";
}
void clear() {
    intervals = {};
    groups = {};
    last = 0;
    frame = 0;
    sampling = false;
}
}

int buildMenu() {
    const int menu = ui::create("Performance Monitor");
    ui::get(menu)
        .toggle("Measure Trainer Cost", &enabled,
                "Samples one in ten script ticks. Measures elapsed trainer work, not game FPS or GPU time.", [] { clear(); })
        .info("Script Tick Rate", "Game script updates per second; this is not rendered FPS.", [] {
            const auto dt = intervals.average();
            return dt > 0 ? util::fmt("%.1f Hz", 1.0 / dt) : "—";
        })
        .info("Menu: Average / Peak", "Menu input and drawing. Times are sampled; rare spikes may be missed.", [] { return value(0); })
        .info("Features: Average / Peak", "Player, weapons, vehicles, world, NPC and driving tools.", [] { return value(1); })
        .info("Overlays: Average / Peak", "Trainer HUDs and markers.", [] { return value(2); })
        .action("Reset Measurements", "Clears the rolling measurement window.", clear);
    return menu;
}

void begin(double now) {
    sampling = false;
    if (!enabled) return;
    if (last > 0 && now > last && now - last <= 1) intervals.add(now - last);
    last = now;
    sampling = (++frame % 10 == 0);
    if (sampling) checkpoint = util::now();
}

void stamp(int group) {
    if (!sampling || group < 0 || group >= int(groups.size())) return;
    const double now = util::now();
    groups[std::size_t(group)].add(std::max(0.0, now - checkpoint));
    checkpoint = now;
}
void off() { enabled = sampling = false; }
}  // namespace performance
