#include "workshop_drive.hpp"

#include <iostream>
#include <limits>

namespace {
int failures = 0;
void check(bool good, const char* name) {
    if (good) return;
    std::cerr << "FAIL: " << name << '\n';
    ++failures;
}

drive::Sample at(double x, double time, double speed = 30, std::uint64_t car = 1, double z = 0) {
    return {{x, 0, z}, time, speed, car};
}

bool near(double a, double b) { return std::abs(a - b) < 0.00001; }
}

int main() {
    using namespace drive;
    check(near(crossing({-20, 0, 0}, {20, 0, 0}, {}), 0.175), "crossing between samples");
    check(crossing({-20, 0, 8}, {20, 0, 8}, {}) < 0, "upper level misses checkpoint");
    check(near(crossing({0, 0, 10}, {0, 0, 0}, {}), 0.5), "descending into vertical band");
    check(crossing({-20, 0, 0}, {-14, 0, 0}, {}) < 0, "intersection would be after the sampled segment");
    check(crossing({20, 0, 0}, {30, 0, 0}, {}) < 0, "intersection was before segment");
    check(crossing({0, 14, 0}, {0, 14, 2}, {}) < 0, "stationary outside radius");
    check(!consecutive(at(0, 0), at(999, 0.1)), "teleport detection");
    check(!consecutive(at(0, 0), at(1, 0.1, std::numeric_limits<double>::quiet_NaN())),
          "invalid speed cannot produce a race sample");
    check(!consecutive(at(0, 0), at(1, std::numeric_limits<double>::infinity())),
          "invalid clock cannot produce a race sample");

    const std::vector<Point> route = {{0, 0, 0}, {40, 0, 0}, {80, 0, 0}};
    Race race;
    race.arm();
    race.update(at(0, 0, 0), at(0, 0.1, 0), route);
    check(race.phase == Phase::Ready, "stationary vehicle cannot start");
    race.update(at(-20, 0), at(-10, 0.5), route);
    check(race.phase == Phase::Running && race.next == 1 && near(race.start, 0.35), "timed start");
    race.update(at(20, 1), at(34, 1.5), route);
    check(race.phase == Phase::Running && race.next == 2 && race.splits.size() == 1, "intermediate split");
    race.update(at(60, 2, 30, 1, 9), at(76, 2.5, 30, 1, 9), route);
    check(race.phase == Phase::Running && race.next == 2, "bridge above finish is ignored");
    race.update(at(60, 3), at(76, 3.5), route);
    check(race.phase == Phase::Finished && near(race.total(5), 2.86875), "final split is total time");

    race.arm();
    race.update(at(-20, 0), at(-10, 0.5), route);
    race.update(at(-10, 0.5), at(10, 0.7, 30, 2), route);
    check(race.phase == Phase::Interrupted, "vehicle change invalidates race");
    race.arm();
    race.update(at(-20, 0), at(-10, 0.5), route);
    race.update(at(-10, 0.5), {}, route);
    check(race.phase == Phase::Interrupted, "leaving vehicle invalidates race");

    race.arm();
    race.update(at(-20, 0, 120), at(100, 1, 120), route);
    check(race.phase == Phase::Finished && race.splits.size() == 2 &&
          near(race.total(1), 2.0 / 3), "all crossed checkpoints count during a slow frame");
    race.arm();
    const std::vector<Point> returnRoute = {{40, 0, 0}, {0, 0, 0}};
    race.update(at(-20, 0, 120), at(100, 1, 120), returnRoute);
    check(race.phase == Phase::Running && race.next == 1 && race.splits.empty(),
          "checkpoint passed before the start is not counted retroactively");

    Trip trip;
    trip.active = true;
    trip.update(at(0, 0, 0), at(0, 0.2, 0));
    trip.update(at(0, 0.2, 0), at(5, 1, 15));
    trip.update(at(5, 1, 15), at(25, 2, 30));
    check(near(trip.meters, 25) && near(trip.seconds, 2) && near(trip.peak, 30), "trip counters");
    check(near(trip.zeroToHundred, 1.65185185185), "interpolated 0–100 time");
    trip.update(at(25, 2, 30), at(500, 2.5, 50));
    check(near(trip.meters, 25), "teleport excluded from trip");
    trip.update(at(500, 2.5, 50), at(520, 3.0, 45, 2));
    check(near(trip.peak, 30), "vehicle change does not add a bogus sample");

    trip.update(at(520, 3, 0, 2), at(520, 3.2, 0, 2));
    trip.update(at(520, 3.2, 0, 2), at(525, 4, 15, 2));
    trip.resetAttempt();  // Recording is switched off and back on while accelerating.
    const auto bestBeforePause = trip.zeroToHundred;
    trip.update(at(525, 10, 15, 2), at(545, 11, 30, 2));
    check(near(trip.zeroToHundred, bestBeforePause), "paused acceleration attempt cannot become a record");

    Trip performance;
    performance.active = true;
    performance.update(at(0, 0, 0), at(0, 0.1, 0));
    performance.update(at(0, 0.1, 0), at(12, 1, 30));
    performance.update(at(12, 1, 30), at(55, 2, 60));
    check(performance.zeroToHundred > 0 && near(performance.zeroToTwoHundred, 1.75185185185),
          "0-200 uses the same launch and interpolates its threshold");
    performance.resetAttempt();
    performance.update(at(55, 2, 120.0 / 3.6), at(75, 3, 80.0 / 3.6));
    performance.update(at(75, 3, 80.0 / 3.6), at(95, 4, 0));
    check(near(performance.brakingDistance, 29.75), "100-0 braking interpolates start and stop thresholds");
    const double bestBrake = performance.brakingDistance;
    performance.update(at(95, 4, 120.0 / 3.6), at(115, 5, 80.0 / 3.6));
    performance.update(at(115, 5, 80.0 / 3.6), at(900, 5.2, 0));
    check(near(performance.brakingDistance, bestBrake) && !performance.braking,
          "teleport cancels a braking attempt");
    performance.update(at(900, 6, 120.0 / 3.6), at(920, 7, 80.0 / 3.6));
    performance.update(at(920, 7, 80.0 / 3.6), at(922, 7.1, 80.0 / 3.6 + 0.3));
    performance.update(at(922, 7.1, 80.0 / 3.6 + 0.3), at(924, 7.2, 80.0 / 3.6 + 0.6));
    check(!performance.braking, "gradual reacceleration also cancels a braking attempt");
    return failures == 0 ? 0 : 1;
}
