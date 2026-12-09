#pragma once
// Arguments of the SC function as declared in the DSP sheet: name and range. tr("Régénérer les variables")
// rewrites the function's signature (|input, a, b|) and its "// @range" lines from this list; the body
// of the function is left untouched. Portable and unit-tested; reading a preset never runs SC code.
#include "MacroRanges.h"
#include <cmath>
#include <locale>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace timox::scfx {
struct Declaration {
    std::string name;
    float min = 0.f, max = 1.f;
    bool operator==(const Declaration& o) const { return name == o.name && min == o.min && max == o.max; }
};

// Location of the outer function's argument list, and the arguments it holds (input first).
struct Signature {
    bool found = false, bars = false;
    size_t start = 0, end = 0;          // [start, end) is the text between "|" and "|", or after "arg" up to ";"
    size_t brace = 0;                   // position just after the opening "{"
    std::vector<std::pair<std::string, std::string>> entries;   // name, default value text (may be empty)
};

inline Signature signature(std::string_view code) {
    Signature sig;
    size_t pos = 0;
    auto skip = [&] {
        while (pos < code.size()) {
            if (std::isspace(static_cast<unsigned char>(code[pos]))) { ++pos; continue; }
            if (code.substr(pos, 2) == "//") { pos = code.find('\n', pos); if (pos == code.npos) pos = code.size(); continue; }
            if (code.substr(pos, 2) == "/*") { auto e = code.find("*/", pos + 2); pos = e == code.npos ? code.size() : e + 2; continue; }
            break;
        }
    };
    skip();
    if (pos >= code.size() || code[pos] != '{') return sig;
    sig.brace = ++pos;
    skip();
    if (pos >= code.size()) return sig;
    sig.bars = code[pos] == '|';
    if (sig.bars) ++pos;
    else if (code.substr(pos, 3) == "arg" && pos + 3 < code.size() && std::isspace(static_cast<unsigned char>(code[pos + 3]))) pos += 3;
    else { sig.found = false; return sig; }
    sig.start = pos;
    const char close = sig.bars ? '|' : ';';
    while (true) {
        skip();
        const auto nameStart = pos;
        if (pos >= code.size() || !std::isalpha(static_cast<unsigned char>(code[pos]))) return Signature{false, false, 0, 0, sig.brace, {}};
        while (pos < code.size() && (std::isalnum(static_cast<unsigned char>(code[pos])) || code[pos] == '_')) ++pos;
        std::string name(code.substr(nameStart, pos - nameStart)), value;
        skip();
        if (pos < code.size() && code[pos] == '=') {
            const auto valueStart = ++pos;
            int depth = 0; char quote = 0;
            for (; pos < code.size(); ++pos) {
                const char ch = code[pos];
                if (quote) { if (ch == '\\' && pos + 1 < code.size()) ++pos; else if (ch == quote) quote = 0; }
                else if (ch == '"' || ch == '\'') quote = ch;
                else if (ch == '(' || ch == '[' || ch == '{') ++depth;
                else if (ch == ')' || ch == ']' || ch == '}') --depth;
                else if (!depth && (ch == ',' || ch == close)) break;
            }
            value = std::string(code.substr(valueStart, pos - valueStart));
            const auto a = value.find_first_not_of(" \t\r\n"), b = value.find_last_not_of(" \t\r\n");
            value = a == std::string::npos ? std::string{} : value.substr(a, b - a + 1);
        }
        sig.entries.emplace_back(name, value);
        if (pos >= code.size()) return Signature{false, false, 0, 0, sig.brace, {}};
        if (code[pos] == close) { sig.end = pos; sig.found = true; return sig; }
        if (code[pos++] != ',') return Signature{false, false, 0, 0, sig.brace, {}};
    }
}

// Arguments after input, with their "// @range" bounds (0..1 when none).
inline std::vector<Declaration> declarations(const std::string& code) {
    std::vector<Declaration> out;
    const auto names = argumentLabels(code);
    MacroRanges ranges{};
    for (auto& r : ranges) r = {0.f, 1.f};
    try { ranges = macroRanges(code, names); } catch (const std::invalid_argument&) {}
    for (size_t i = 0; i < names.size(); ++i)
        if (!names[i].empty()) out.push_back({names[i], ranges[i][0], ranges[i][1]});
    return out;
}

// Empty when the list can be written into the code; otherwise the reason, in French for the editor.
inline std::string validate(const std::vector<Declaration>& list,bool french=true) {
    auto tr=[&](std::string_view value){return uiText(value,french);};
    if (list.size() > kMacroCount) return tr("Trop d'arguments : ") + std::to_string(kMacroCount) + tr(" au maximum.");
    std::set<std::string> seen;
    for (const auto& d : list) {
        if (d.name.empty() || !std::isalpha(static_cast<unsigned char>(d.name[0])) || !std::islower(static_cast<unsigned char>(d.name[0])))
            return tr("Nom invalide : « ") + d.name + tr(" ». Un argument SC commence par une minuscule.");
        for (char c : d.name)
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return tr("Nom invalide : « ") + d.name + " ».";
        if (d.name == "input") return tr("« input » est réservé au signal d'entrée.");
        if (!seen.insert(d.name).second) return tr("Nom en double : « ") + d.name + " ».";
        if (!std::isfinite(d.min) || !std::isfinite(d.max) || !(d.min < d.max))
            return tr("Bornes invalides pour « ") + d.name + tr(" » : le minimum doit être inférieur au maximum.");
    }
    return {};
}

inline std::string number(float v) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(7);
    out << v;
    return out.str();
}

// New code: "// @range" lines first, then the original text without its old range lines, with the
// signature replaced. Defaults already written for a kept argument are preserved.
inline std::string regenerate(const std::string& code, const std::vector<Declaration>& list) {
    // Drop the old range lines.
    std::string body;
    std::istringstream lines(code);
    std::string line;
    bool first = true;
    while (std::getline(lines, line)) {
        const auto s = line.find_first_not_of(" \t\r");
        if (s != std::string::npos && line.compare(s, 2, "//") == 0) {
            std::istringstream fields(line.substr(s + 2));
            std::string tag;
            fields >> tag;
            if (tag == "@range") continue;
        }
        body += (first ? "" : "\n") + line;
        first = false;
    }
    if (!code.empty() && code.back() == '\n') body += '\n';
    // Replace or insert the signature.
    const auto sig = signature(body);
    std::string args = sig.found && !sig.entries.empty() ? sig.entries[0].first : "input";
    if (sig.found && !sig.entries.empty() && !sig.entries[0].second.empty()) args += " = " + sig.entries[0].second;
    for (const auto& d : list) {
        args += ", " + d.name;
        if (sig.found)
            for (size_t i = 1; i < sig.entries.size(); ++i)
                if (sig.entries[i].first == d.name && !sig.entries[i].second.empty()) args += " = " + sig.entries[i].second;
    }
    std::string rewritten;
    if (sig.found) rewritten = body.substr(0, sig.start) + (sig.bars ? args : " " + args) + body.substr(sig.end);
    else if (sig.brace) rewritten = body.substr(0, sig.brace) + " |" + args + "|" + body.substr(sig.brace);
    else rewritten = "{ |" + args + "| " + body + " }";
    std::string header;
    for (const auto& d : list) header += "// @range " + d.name + " " + number(d.min) + " " + number(d.max) + "\n";
    return header + rewritten;
}
}
