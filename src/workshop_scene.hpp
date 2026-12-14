#pragma once
#include <array>
#include <charconv>
#include <cmath>
#include <string>
#include <vector>

namespace workshop::scene {
inline std::string label(const std::string& model) {
    return model.size() > 8 && model.compare(0, 8, "prop_am_") == 0 ? model.substr(8) : model;
}

inline bool validName(const std::string& name) {
    if (name.empty() || name.front() == ' ' || name.back() == ' ' || name.back() == '.') return false;
    for (unsigned char c : name) if (c < 32) return false;
    return name.find_first_of("\\/:*?\"<>|") == std::string::npos;
}

inline bool parseRow(const std::vector<std::string>& parts, std::array<float, 6>& values) {
    if (parts.size() != 8 || parts[0].empty() || parts[0].find('\0') != std::string::npos ||
        (parts[7] != "0" && parts[7] != "1")) return false;
    for (size_t i = 0; i < values.size(); ++i) {
        const auto& text = parts[i + 1];
        const char* end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, values[i]);
        if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(values[i])) return false;
    }
    return true;
}
}  // namespace workshop::scene
