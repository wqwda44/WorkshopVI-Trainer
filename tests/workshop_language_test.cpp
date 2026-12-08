#include "workshop_language.hpp"
#include <iostream>
#include <regex>
#include <vector>

int main() {
    const std::vector<std::pair<std::string, std::string>> phrases = {
#include "workshop_strings.inc"
    };
    // A translated printf format must keep argument order and types intact.
    const std::regex format(R"(%[-+ #0]*[0-9]*(\.[0-9]+)?(ll|l|z)?[diuoxXfFeEgGsc%])");
    auto arguments = [&](const std::string& value) {
        std::vector<std::string> tokens;
        for (auto i = std::sregex_iterator(value.begin(), value.end(), format); i != std::sregex_iterator(); ++i)
            tokens.push_back(i->str());
        return tokens;
    };
    int failures = 0;
    for (const auto& phrase : phrases) {
        if (arguments(phrase.first) != arguments(phrase.second)) {
            std::cerr << "Unsafe translation format: " << phrase.first << '\n';
            ++failures;
        }
        workshop::language = 1;
        if (workshop::russian(phrase.first) != phrase.first) ++failures;
    }
    workshop::language = 0;
    if (workshop::russian("Settings") != "Настройки") ++failures;
    if (workshop::russian("My custom route") != "My custom route") ++failures;
    workshop::language = 1;
    if (workshop::russian("Settings") != "Settings") ++failures;
    return failures ? 1 : 0;
}
