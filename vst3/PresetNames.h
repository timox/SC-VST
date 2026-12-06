#pragma once
// Preset manager of the Presets tab: search and naming rules, portable so they are unit-tested.
// Files themselves are handled by the editor (state.h: library(), presetPath(), loadLocal()).
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace timox::scfx {
// Case-insensitive (ASCII) substring match; an empty query keeps every name. Result sorted.
inline std::vector<std::string> filterNames(std::vector<std::string> names, const std::string& query) {
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    };
    const auto q = lower(query);
    names.erase(std::remove_if(names.begin(), names.end(), [&](const std::string& n) { return !q.empty() && lower(n).find(q) == std::string::npos; }), names.end());
    std::sort(names.begin(), names.end(), [&](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
    return names;
}

// "Nom copie", then "Nom copie 2", "Nom copie 3"... the first one not taken; kept within 80 bytes.
inline std::string copyName(const std::string& name, const std::vector<std::string>& taken) {
    auto free = [&](const std::string& n) { return std::find(taken.begin(), taken.end(), n) == taken.end(); };
    for (unsigned i = 1; i < 1000; ++i) {
        const std::string suffix = i == 1 ? " copie" : " copie " + std::to_string(i);
        auto base = name.substr(0, 80 - suffix.size());
        while (!base.empty() && (static_cast<unsigned char>(base.back()) & 0xC0) == 0x80) base.pop_back();   // whole UTF-8 characters
        if (!base.empty() && (static_cast<unsigned char>(base.back()) & 0x80)) base.pop_back();
        const auto candidate = base + suffix;
        if (free(candidate)) return candidate;
    }
    return {};
}
}
