#include "workshop_scene.hpp"
#include <iostream>

#define CHECK(x) do { if (!(x)) { std::cerr << "Failed at " << __LINE__ << ": " #x "\n"; return 1; } } while (0)

int main() {
    using namespace workshop::scene;
    CHECK(validName(u8"\u041c\u043e\u0441\u0442 2"));
    CHECK(!validName("") && !validName("   ") && !validName("a/b") && !validName("a:b"));
    CHECK(label("box") == "box" && label("prop_am_ramp") == "ramp");
    std::vector<std::string> row{"box", "1.25", "-2", "0", "90", "0", "-1.2e2", "1"};
    std::array<float, 6> v{};
    CHECK(parseRow(row, v) && v[0] == 1.25f && v[1] == -2 && v[5] == -120);
    row[7] = "2";
    CHECK(!parseRow(row, v));
    row[7] = "0";
    for (auto bad : {"", "12xx", "NaN", "inf", "1e90", " "}) {
        row[1] = bad;
        CHECK(!parseRow(row, v));
    }
    row[1] = "0";
    CHECK(parseRow(row, v));
    row.pop_back();
    CHECK(!parseRow(row, v));
    return 0;
}
