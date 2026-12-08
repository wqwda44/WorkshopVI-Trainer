#pragma once
#include <string>
#include <vector>

namespace navigation {
inline std::string normalize(std::string text) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        auto c = static_cast<unsigned char>(text[i]);
        if (c >= 'A' && c <= 'Z') text[i] = char(c + 32);
        else if (c == 0xD0 && i + 1 < text.size()) {
            auto next = static_cast<unsigned char>(text[i + 1]);
            if (next >= 0x90 && next <= 0x9F) text[i + 1] = char(next + 32);
            else if (next >= 0xA0 && next <= 0xAF) { text[i] = '\xD1'; text[i + 1] = char(next - 32); }
            else if (next == 0x81) { text[i] = '\xD1'; text[i + 1] = '\x91'; }
            ++i;
        }
    }
    return text;
}
inline bool matches(const std::string& query, const std::string& source) {
    const auto text = normalize(source), q = normalize(query);
    bool any = false;
    for (std::size_t start = 0; start < q.size();) {
        const auto end = q.find(' ', start);
        const auto token = q.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!token.empty()) { any = true; if (text.find(token) == std::string::npos) return false; }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return any;
}
int buildMenu();
void toggleFavorite(int menu, const std::string& label);
bool isFavorite(int menu, const std::string& label);
}  // namespace navigation
