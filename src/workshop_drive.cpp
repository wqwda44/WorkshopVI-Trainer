#include "kerosene.h"
#include "workshop_drive.hpp"
#include "workshop_language.hpp"

#include <array>
#include <cstdlib>
#include <iomanip>
#include <locale>
#include <sstream>

namespace drive {
namespace {
struct Route {
    std::vector<Point> points;
    std::vector<double> best;
};

std::array<Route, 10> routes;
std::array<std::string, 10> routeNames;
int selected = 0;
Race race;
Trip trip;
Sample previous;
Entity previousVehicle;
std::uint64_t vehicleSession = 0;
Point current;
double nextPoll = 0;
double hudUntil = 0;
std::string status;

Route& route() { return routes[static_cast<std::size_t>(selected)]; }
std::wstring path() { return util::dataDir() + L"routes.txt"; }

bool validPoint(Point p) {
    return std::abs(p.x) < 100000 && std::abs(p.y) < 100000 && std::abs(p.z) < 100000;
}

void load() {
    for (const auto& line : util::readLines(util::dataDir() + L"route_names.txt")) {
        const auto sep = line.find('|');
        if (sep == std::string::npos) continue;
        const auto slot = std::strtol(line.substr(0, sep).c_str(), nullptr, 10);
        if (slot >= 1 && slot <= static_cast<long>(routeNames.size()))
            routeNames[static_cast<std::size_t>(slot - 1)] = util::utf8Prefix(line.substr(sep + 1), 32);
    }
    for (const auto& line : util::readLines(path())) {
        std::istringstream input(line);
        input.imbue(std::locale::classic());
        int slot = 0;
        std::size_t count = 0;
        if (!(input >> slot >> count) || slot < 1 || slot > int(routes.size()) || count > maxCheckpoints)
            continue;
        Route saved;
        for (std::size_t i = 0; i < count; ++i) {
            Point p;
            if (!(input >> p.x >> p.y >> p.z) || !validPoint(p)) break;
            if (!saved.points.empty() && distance(p, saved.points.back()) < 2 * checkpointRadius) break;
            saved.points.push_back(p);
        }
        if (saved.points.size() != count) continue;
        double split = 0;
        while (saved.best.size() + 1 < count && input >> split) {
            if (!std::isfinite(split) || split <= 0 || (!saved.best.empty() && split <= saved.best.back())) break;
            saved.best.push_back(split);
        }
        if (saved.best.size() + 1 != count) saved.best.clear();
        routes[static_cast<std::size_t>(slot - 1)] = std::move(saved);
    }
}

bool save() {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << "# Workshop Trainer routes v1\n" << std::setprecision(17);
    for (std::size_t i = 0; i < routes.size(); ++i) {
        output << i + 1 << ' ' << routes[i].points.size();
        for (const auto& p : routes[i].points) output << ' ' << p.x << ' ' << p.y << ' ' << p.z;
        for (double split : routes[i].best) output << ' ' << split;
        output << '\n';
    }
    if (util::writeFile(path(), output.str())) return true;
    util::notify("Could not save routes to disk");
    return false;
}

std::string timeText(double seconds) {
    const int minutes = static_cast<int>(seconds / 60);
    return util::fmt("%d:%05.2f", minutes, seconds - minutes * 60);
}

Vehicle driverVehicle() {
    const auto car = game::vehicle();
    return car.valid() && VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) == game::me() ? car : Vehicle{};
}

Point position(Entity entity) {
    const auto pos = game::coords(entity);
    return {pos.x, pos.y, pos.z};
}

bool editingLocked() {
    if (race.phase != Phase::Ready && race.phase != Phase::Running) return false;
    util::notify("Cancel the race first");
    return true;
}

void addPoint() {
    if (editingLocked()) return;
    auto& r = route();
    if (r.points.size() >= maxCheckpoints) {
        util::notify("This route already has 12 checkpoints");
        return;
    }
    const auto car = driverVehicle();
    if (!car.valid()) {
        util::notify("Take the driver's seat to record a checkpoint");
        return;
    }
    const auto p = position(car);
    if (!validPoint(p)) return;
    if (!r.points.empty() && distance(r.points.back(), p) < 2.5 * checkpointRadius) {
        util::notify("Move at least 33 m from the previous checkpoint");
        return;
    }
    const auto old = r;
    r.points.push_back(p);
    r.best.clear();
    if (!save()) {
        r = old;
        return;
    }
    race = {};
    util::notify("Checkpoint %d saved", static_cast<int>(r.points.size()));
}

void removePoint() {
    if (editingLocked()) return;
    auto& r = route();
    if (r.points.empty()) return;
    const auto old = r;
    r.points.pop_back();
    r.best.clear();
    if (!save()) r = old;
    else race = {};
}

void reverseRoute() {
    if (editingLocked()) return;
    auto& r = route();
    if (r.points.size() < 2) {
        util::notify("Record a start and finish first");
        return;
    }
    const auto old = r;
    std::reverse(r.points.begin(), r.points.end());
    r.best.clear();
    if (!save()) {
        r = old;
        return;
    }
    race = {};
    hudUntil = 0;
    util::notify("Route reversed. Set a new record.");
}

std::string routeLength() {
    const auto& points = route().points;
    double meters = 0;
    for (std::size_t i = 1; i < points.size(); ++i) meters += distance(points[i - 1], points[i]);
    return util::fmt("%.2f km", meters / 1000);
}

void arm() {
    if (route().points.size() < 2) {
        util::notify("Record a start and finish first");
        return;
    }
    if (!driverVehicle().valid()) {
        util::notify("Take the driver's seat to start");
        return;
    }
    race.arm();
    previous = {};
    status.clear();
    ui::close();
    util::notify("Drive through the first checkpoint");
}

std::string raceState() {
    switch (race.phase) {
    case Phase::Ready: return "Ready";
    case Phase::Running: return "Running";
    case Phase::Finished: return timeText(race.total(0));
    case Phase::Interrupted: return "Interrupted";
    default: return "Ready to configure";
    }
}

void finish(double now) {
    auto& r = route();
    const auto time = race.total(now);
    const bool record = r.best.empty() || time < r.best.back();
    status = workshop::russian("Finish  ") + timeText(time);
    if (record) {
        const auto old = r.best;
        r.best = race.splits;
        if (save()) status = workshop::russian("New record  ") + timeText(time);
        else r.best = old;
    }
    hudUntil = now + 8;
    util::notify("%s", status.c_str());
}

std::string tripDistance() { return util::fmt("%.2f km", trip.meters / 1000); }
std::string topSpeed() { return util::fmt("%.0f km/h", trip.peak * 3.6); }
std::string acceleration() {
    return trip.zeroToHundred > 0 ? util::fmt("%.2f s", trip.zeroToHundred) : "—";
}

void renameRoute() {
    if (editingLocked()) return;
    const int slot = selected;
    ui::textInput("Route name (up to 32 characters):", routeNames[slot], [slot](std::string name) {
        if (editingLocked()) return;
        for (auto& ch : name) if (ch == '|' || ch == '\r' || ch == '\n') ch = ' ';
        name = util::utf8Prefix(util::trim(name), 32);
        const auto old = routeNames[slot];
        routeNames[slot] = name;
        std::string output = "# Workshop route names v1\n";
        for (std::size_t i = 0; i < routeNames.size(); ++i)
            if (!routeNames[i].empty()) output += std::to_string(i + 1) + "|" + routeNames[i] + "\n";
        if (!util::writeFile(util::dataDir() + L"route_names.txt", output)) {
            routeNames[slot] = old;
            util::notify("Could not save route names");
        }
    });
}

void returnToStart() {
    if (route().points.empty()) { util::notify("Record a start and finish first"); return; }
    const auto p = route().points.front();
    teleport::Request request;
    request.to = game::vec(float(p.x), float(p.y), float(p.z));
    request.mode = teleport::Mode::Exact;
    request.label = workshop::russian("Route start");
    if (teleport::go(request)) {
        race = {};
        previous = {};
        trip.resetAttempt();
        hudUntil = 0;
        ui::close();
    }
}

void exportResults() {
    std::ostringstream csv;
    csv.imbue(std::locale::classic());
    csv << std::setprecision(10)
        << "route_slot,checkpoint,x_m,y_m,z_m,last_split_s,best_split_s\n";
    for (std::size_t slot = 0; slot < routes.size(); ++slot) {
        const auto& r = routes[slot];
        for (std::size_t i = 0; i < r.points.size(); ++i) {
            const auto p = r.points[i];
            csv << slot + 1 << ',' << i + 1 << ',' << p.x << ',' << p.y << ',' << p.z << ',';
            if (i > 0 && slot == static_cast<std::size_t>(selected) && race.splits.size() >= i) csv << race.splits[i - 1];
            csv << ',';
            if (i > 0 && r.best.size() >= i) csv << r.best[i - 1];
            csv << '\n';
        }
    }
    if (!util::writeFile(util::dataDir() + L"race_results.csv", csv.str())) {
        util::notify("Could not export results");
        return;
    }
    std::ostringstream stats;
    stats.imbue(std::locale::classic());
    stats << std::setprecision(10)
          << "distance_m,driving_s,top_speed_kmh,best_0_100_s,best_0_200_s,best_100_0_m\n"
          << trip.meters << ',' << trip.seconds << ',' << trip.peak * 3.6 << ',';
    if (trip.zeroToHundred > 0) stats << trip.zeroToHundred;
    stats << ',';
    if (trip.zeroToTwoHundred > 0) stats << trip.zeroToTwoHundred;
    stats << ',';
    if (trip.brakingDistance > 0) stats << trip.brakingDistance;
    stats << '\n';
    if (util::writeFile(util::dataDir() + L"trip_stats.csv", stats.str()))
        util::notify("Exported race_results.csv and trip_stats.csv");
    else util::notify("Race results exported, but trip export failed");
}

void drawPanel(const std::string& heading, const std::string& detail, float y) {
    constexpr float x = 0.71f, w = 0.263f, h = 0.061f;
    ui::rect(x, y, w, h, 0x11181EF0);
    ui::rect(x, y, ui::PX(3), h, ui::accent());
    ui::text(heading, x + ui::PX(14), y + h * 0.30f, 0.016f, 0xEEF4F6FF, 0);
    ui::text(detail, x + ui::PX(14), y + h * 0.70f, 0.013f, 0xB4C7CDFF, 0);
}
}  // namespace

int buildMenu() {
    load();
    const int home = ui::create("Time Trials");
    const int edit = ui::create("Route Checkpoints");
    const int stats = ui::create("Trip Statistics");
    const int splits = ui::create("Checkpoint Times");
    ui::get(home)
        .list("Route", &selected, {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10"}, "Each route has its own record.", [] {
            race = {};
            hudUntil = 0;
        })
        .info("Route Name", "", [] { return routeNames[selected].empty() ? "—" : routeNames[selected]; })
        .action("Start Time Trial", "Cross the first checkpoint to start. The last checkpoint is the finish.", arm)
        .action("Return to Start", "Cancels the race and safely teleports you with your current vehicle to the first checkpoint.", returnToStart)
        .link("Route Editor", edit, "Record a start, intermediate checkpoints and finish from the driver's seat.")
        .link("Records & Splits", splits, "Compare your last run with your personal record.")
        .link("Trip Statistics", stats, "Distance, driving time, top speed and 0-100 km/h.")
        .action("Export Results (CSV)", "Writes race_results.csv and trip_stats.csv in mods/WorkshopTrainer. Replaces the previous export.", exportResults)
        .info("Route Length", "Straight lines between checkpoints; the road distance may be longer.", routeLength)
        .info("Race", "", raceState)
        .action("Cancel Time Trial", "", [] { race = {}; hudUntil = 0; });
    ui::get(edit)
        .action("Rename Route", "Give this slot a name. Names survive game restarts.", renameRoute)
        .action("Add Checkpoint Here", "The first checkpoint is the start. Leave at least 33 m between checkpoints.", addPoint)
        .action("Remove Last Checkpoint", "Editing the route clears its record.", removePoint)
        .action("Reverse Route", "Reverses every checkpoint. Finish becomes start and the record is cleared.", reverseRoute)
        .info("Route Length", "Straight lines between checkpoints.", routeLength)
        .info("Recorded Checkpoints", "", [] { return util::fmt("%d / 12", static_cast<int>(route().points.size())); });
    ui::get(splits).rebuild = [](ui::Menu& menu) {
        menu.items.clear();
        menu.info("Personal Record", "", [] { return route().best.empty() ? "—" : timeText(route().best.back()); });
        for (std::size_t i = 1; i < route().points.size(); ++i) {
            menu.info(i + 1 == route().points.size() ? "Finish" : util::fmt("Checkpoint %d", static_cast<int>(i + 1)),
                      "Last run / personal record", [i] {
                const auto split = [i](const std::vector<double>& times) {
                    return times.size() >= i ? timeText(times[i - 1]) : std::string("—");
                };
                return split(race.splits) + " / " + split(route().best);
            });
        }
    };
    ui::get(stats)
        .toggle("Record & Show Trip", &trip.active, "A 0-100 attempt is staged after a complete stop.", [] {
            trip.resetAttempt();
        })
        .info("Distance", "", tripDistance)
        .info("Driving Time", "", [] { return timeText(trip.seconds); })
        .info("Top Speed", "", topSpeed)
        .info("Best 0-100", "", acceleration)
        .info("Best 0-200", "Measured from a complete stop, using the same launch as 0-100.", [] {
            return trip.zeroToTwoHundred > 0 ? util::fmt("%.2f s", trip.zeroToTwoHundred) : "—";
        })
        .info("Best Braking 100-0", "Distance from crossing 100 km/h while slowing down to a stop. Teleports and vehicle changes cancel the attempt.", [] {
            return trip.brakingDistance > 0 ? util::fmt("%.1f m", trip.brakingDistance) : "—";
        })
        .action("Reset Trip", "Clears this trip's counters.", [] {
            const bool active = trip.active;
            trip = {};
            trip.active = active;
        });
    return home;
}

void stop() {
    race = {};
    trip.active = false;
    trip.resetAttempt();
    previous = {};
    previousVehicle = {};
    hudUntil = 0;
}

void tick(double now) {
    const bool racing = race.phase == Phase::Ready || race.phase == Phase::Running;
    if (!racing && !trip.active) {
        previous = {};
        previousVehicle = {};
        return;
    }
    if (now < nextPoll) return;
    nextPoll = now + 0.05;
    const auto car = driverVehicle();
    Sample sample;
    if (car.valid()) {
        if (car != previousVehicle) ++vehicleSession;
        sample = {position(car), now, ENTITY::GET_ENTITY_SPEED(car), vehicleSession};
        if (!validPoint(sample.position) || !std::isfinite(sample.speed) || sample.speed < 0) sample = {};
        else current = sample.position;
    }
    if (racing) {
        race.update(previous, sample, route().points);
        if (race.phase == Phase::Finished) finish(now);
        if (race.phase == Phase::Interrupted) {
            status = "Race interrupted";
            hudUntil = now + 6;
            util::notify("Race interrupted: vehicle changed or position was lost.");
        }
    }
    trip.update(previous, sample);
    previousVehicle = car;
    previous = sample;
}

void draw() {
    if (ui::hidden() || ui::isOpen()) return;
    const double now = util::now();
    const bool racing = race.phase == Phase::Running || race.phase == Phase::Ready;
    if (racing && race.next < route().points.size()) {
        const auto p = route().points[race.next];
        const std::string hint = previous.vehicle
            ? util::fmt("Checkpoint %d/%d  ·  %.0f m", static_cast<int>(race.next + 1),
                        static_cast<int>(route().points.size()), distance(current, p))
            : "Take the driver's seat";
        const auto& best = route().best;
        std::string delta;
        if (!race.splits.empty() && best.size() >= race.splits.size())
            delta = util::fmt("  (%+.2f s)", race.splits.back() - best[race.splits.size() - 1]);
        drawPanel(race.phase == Phase::Ready ? "Ready" : timeText(race.total(now)) + delta, hint, 0.105f);
        float sx = 0, sy = 0;
        if (previous.vehicle && distance(current, p) < 400 &&
            game::worldToScreen({float(p.x), float(p.y), float(p.z + 2)}, &sx, &sy)) {
            ui::rect(sx - ui::PX(18), sy - ui::PY(13), ui::PX(36), ui::PY(26), 0x11181EEF);
            ui::text(util::fmt("%d", static_cast<int>(race.next + 1)), sx, sy, 0.019f, ui::accent(), 1);
        }
    } else if (now < hudUntil) {
        drawPanel(status, "Time Trials > Records & Splits", 0.105f);
    }
    if (trip.active && previous.vehicle)
        drawPanel(workshop::russian("Trip  ·  ") + tripDistance(), workshop::russian("Top ") + topSpeed() + "   0–100  " + acceleration(), 0.176f);
}
}  // namespace drive
