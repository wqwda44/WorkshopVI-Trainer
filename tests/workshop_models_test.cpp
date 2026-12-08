// Runs the production model catalogue against deterministic file/game adapters.
#include "kerosene.h"
#include <chrono>
#include <iostream>
#include <sstream>

namespace {
std::vector<std::string> cars = {"Cars|alpha|0x100", "Cars|alpha|0x100", "Police|alpha|0x100|preset=1",
                                "Cars|boat|0x200", "Cars|bad|0x300"};
int gameReads = 0;
}
namespace util {
std::wstring dataDir() { return L"fixture/"; }
std::vector<std::string> readLines(const std::wstring& path) {
    if (path == L"fixture/vehicles.txt") return cars;
    if (path == L"fixture/peds.txt") return {"Peds|citizen|0x400", "Other|citizen|0x400"};
    return {};
}
std::string trim(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? "" : value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}
std::vector<std::string> split(const std::string& text, char delimiter) {
    std::istringstream input(text);
    std::vector<std::string> fields;
    for (std::string value; std::getline(input, value, delimiter);) fields.push_back(value);
    return fields;
}
std::string toUtf8(const std::wstring&) { return "fixture"; }
uint64_t modelKey(const std::string&) { return 1; }  // every fixture uses an explicit key
void log(const char*, ...) {}
}
namespace game {
Ped me() { ++gameReads; Ped p; p.a = 1; return p; }
bool modelIsVehicle(uint64_t key) { ++gameReads; return key != 0x300; }
bool modelIsPed(uint64_t) { ++gameReads; return true; }
bool modelIsBoat(uint64_t key) { ++gameReads; return key == 0x200; }
}
int main() {
    models::load();
    if (models::list(models::VEHICLES).size() != 4) return 1;
    for (int i = 0; i < 10 && !models::validationDone(); ++i) models::validateSome(2);
    if (!models::validationDone()) return 2;
    int boats = 0;
    for (const auto& m : models::list(models::VEHICLES)) {
        if (m.key == 0x100 && m.state != 1) return 3;
        if (m.key == 0x300 && m.state != -1) return 4;
        if (m.key == 0x200 && m.category == "Boats") ++boats;
    }
    if (boats != 1) return 5;
    for (const auto& m : models::list(models::PEDS)) if (m.state != 1) return 6;
    const int reads = gameReads;
    models::validateSome(40);
    if (gameReads != reads) return 7;  // completed validation must do no game reads
    cars = {"Cars|replacement|0x999"};
    models::load();
    if (models::find(models::VEHICLES, 0x100) || !models::find(models::VEHICLES, 0x999)) return 8;

    // Same lookups and checksum for both paths; reports CPU-side catalogue cost, not game FPS.
    cars.clear();
    for (int i = 0; i < 2500; ++i) {
        std::ostringstream line;
        line << "Cars|model_" << i << "|0x" << std::hex << i + 0x1000;
        cars.push_back(line.str());
    }
    models::load();
    const auto& all = models::list(models::VEHICLES);
    volatile uint64_t linearSum = 0, indexedSum = 0;
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    for (int i = 0; i < 20000; ++i) {
        const uint64_t key = 0x1000 + (i * 97 % 2500);
        for (const auto& m : all) if (m.key == key) { linearSum += m.key; break; }
    }
    const auto middle = Clock::now();
    for (int i = 0; i < 20000; ++i) {
        const auto* model = models::find(models::VEHICLES, 0x1000 + (i * 97 % 2500));
        if (!model) return 9;
        indexedSum += model->key;
    }
    const auto end = Clock::now();
    if (linearSum != indexedSum) return 10;
    std::cout << "2500 models, 20000 lookups: linear="
              << std::chrono::duration<double, std::milli>(middle - start).count() << " ms; indexed="
              << std::chrono::duration<double, std::milli>(end - middle).count() << " ms\n";
    return 0;
}
