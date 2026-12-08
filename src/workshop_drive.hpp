#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace drive {

struct Point {
    double x = 0, y = 0, z = 0;
};

inline double distance(Point a, Point b) {
    return std::hypot(std::hypot(b.x - a.x, b.y - a.y), b.z - a.z);
}

constexpr double checkpointRadius = 13;
constexpr double checkpointHeight = 5;
constexpr std::size_t maxCheckpoints = 12;

struct Sample {
    Point position;
    double time = 0;
    double speed = 0;  // m/s
    std::uint64_t vehicle = 0;
};

inline bool consecutive(const Sample& from, const Sample& to) {
    const auto valid = [](const Sample& s) {
        return std::isfinite(s.time) && std::isfinite(s.speed) && s.speed >= 0 &&
            std::isfinite(s.position.x) && std::isfinite(s.position.y) && std::isfinite(s.position.z);
    };
    if (!valid(from) || !valid(to)) return false;
    const double elapsed = to.time - from.time;
    if (!from.vehicle || from.vehicle != to.vehicle || elapsed <= 0 || elapsed > 1)
        return false;
    const double maxDistance = 12 + elapsed * (10 + 1.35 * std::max(from.speed, to.speed));
    return distance(from.position, to.position) <= maxDistance;
}

// First intersection with the horizontal checkpoint circle and its vertical band.
// Returns a fraction of the segment, or -1 if the car missed the checkpoint.
inline double crossing(Point from, Point to, Point checkpoint) {
    const double x = from.x - checkpoint.x, y = from.y - checkpoint.y;
    const double z = from.z - checkpoint.z;
    const double dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
    double enter = 0, leave = 1;
    const double a = dx * dx + dy * dy;
    const double c = x * x + y * y - checkpointRadius * checkpointRadius;
    if (a > 0) {
        const double b = x * dx + y * dy;
        const double determinant = b * b - a * c;
        if (determinant < 0) return -1;
        const double root = std::sqrt(determinant);
        enter = std::max(enter, (-b - root) / a);
        leave = std::min(leave, (-b + root) / a);
    } else if (c > 0) {
        return -1;
    }
    if (dz != 0) {
        const double lower = (-checkpointHeight - z) / dz;
        const double upper = (checkpointHeight - z) / dz;
        enter = std::max(enter, std::min(lower, upper));
        leave = std::min(leave, std::max(lower, upper));
    } else if (std::abs(z) > checkpointHeight) {
        return -1;
    }
    return enter <= leave ? enter : -1;
}

enum class Phase { Idle, Ready, Running, Finished, Interrupted };

struct Race {
    Phase phase = Phase::Idle;
    std::size_t next = 0;
    double start = 0;
    std::vector<double> splits;

    void arm() { *this = Race{}; phase = Phase::Ready; }

    void update(const Sample& from, const Sample& to, const std::vector<Point>& points) {
        if (phase != Phase::Ready && phase != Phase::Running) return;
        if (points.size() < 2 || next >= points.size()) return;
        if (!consecutive(from, to)) {
            if (phase == Phase::Running) phase = Phase::Interrupted;
            return;
        }
        double lastFraction = 0;
        while (next < points.size()) {
            const double fraction = crossing(from.position, to.position, points[next]);
            if (fraction < lastFraction) return;
            const double hit = from.time + (to.time - from.time) * fraction;
            if (phase == Phase::Ready) {
                if (to.speed < 2) return;
                start = hit;
                phase = Phase::Running;
            } else {
                splits.push_back(hit - start);
            }
            lastFraction = fraction;
            if (++next == points.size()) phase = Phase::Finished;
        }
    }

    double total(double now) const {
        if (phase == Phase::Finished) return splits.back();
        return phase == Phase::Running ? std::max(0.0, now - start) : 0;
    }
};

struct Trip {
    bool active = false;
    double meters = 0, seconds = 0, peak = 0, zeroToHundred = 0;
    double zeroToTwoHundred = 0, brakingDistance = 0;
    double launch = -1;
    bool staged = false;
    bool hundredDone = false, braking = false;
    double brakeStart = 0, brakeLow = 0;

    void resetAttempt() {
        launch = -1;
        staged = false;
        hundredDone = braking = false;
    }

    void update(const Sample& from, const Sample& to) {
        if (!active) return;
        if (!consecutive(from, to)) {
            resetAttempt();
            return;
        }
        const double segment = distance(from.position, to.position);
        const double oldMeters = meters;
        meters += segment;
        seconds += to.time - from.time;
        peak = std::max(peak, to.speed);
        constexpr double target = 100.0 / 3.6;
        constexpr double stopped = 1.0 / 3.6;
        if (from.speed >= target && to.speed < target) {
            braking = true;
            brakeStart = oldMeters + segment * (from.speed - target) / (from.speed - to.speed);
            brakeLow = to.speed;
        } else if (braking) {
            if (to.speed > brakeLow + 0.5) braking = false;
            else brakeLow = std::min(brakeLow, to.speed);
        }
        if (braking && to.speed <= stopped && from.speed > stopped) {
            const double fraction = (from.speed - stopped) / (from.speed - to.speed);
            const double result = oldMeters + segment * fraction - brakeStart;
            if (result > 0 && (brakingDistance <= 0 || result < brakingDistance)) brakingDistance = result;
            braking = false;
        }
        if (to.speed <= 1.0 / 3.6) {
            staged = true;
            launch = -1;
            hundredDone = false;
            return;
        }
        if (!staged) return;
        if (launch < 0) launch = from.time;
        if (!hundredDone && to.speed >= target && to.speed > from.speed) {
            const double fraction = (target - from.speed) / (to.speed - from.speed);
            const double elapsed = from.time + fraction * (to.time - from.time) - launch;
            if (elapsed > 0 && (zeroToHundred <= 0 || elapsed < zeroToHundred)) zeroToHundred = elapsed;
            hundredDone = true;
        }
        constexpr double target200 = 200.0 / 3.6;
        if (to.speed >= target200 && to.speed > from.speed) {
            const double fraction = (target200 - from.speed) / (to.speed - from.speed);
            const double elapsed = from.time + fraction * (to.time - from.time) - launch;
            if (elapsed > 0 && (zeroToTwoHundred <= 0 || elapsed < zeroToTwoHundred)) zeroToTwoHundred = elapsed;
            staged = false;
            launch = -1;
        }
    }
};

int buildMenu();
void stop();  // cancel race and pause telemetry; keep routes, records and trip counters
void tick(double now);
void draw();

}  // namespace drive
