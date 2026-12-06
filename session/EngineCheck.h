#pragma once
// TimoxVasio SC FX only: is the TimoxVasio engine there, and recent enough? The check reads
// GET /api/v1/state, whose "engine.version" names the running engine. Portable so it is unit-tested.
//
// Known limits (see the pull request): the port is fixed at 52525; an unreachable API means "engine
// stopped or not installed", the two cannot be told apart this way; "engine.version" is the engine's
// own version, which matches the product version in TimoxVasio 1.3.2 but could diverge later.
#include "../third_party/nlohmann/json.hpp"
#include <string>
#include <limits>

namespace timox::scfx {
inline constexpr const char* kMinimumEngine = "1.3.2";   // multi-instance routing API
inline constexpr const char* kMinimumApi = "1.1";        // API of TimoxVasio 1.3.2

// Dotted versions compared numerically; a suffix such as "-test" is ignored ("1.3.2-test" == "1.3.2").
inline int compareVersions(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    while (i < a.size() || j < b.size()) {
        auto part = [](const std::string& s, size_t& k) {
            long v = 0;
            while (k < s.size() && s[k] >= '0' && s[k] <= '9') {
                const int digit = s[k++] - '0';
                const long limit = (std::numeric_limits<long>::max)();
                v = v > (limit - digit) / 10 ? limit : v * 10 + digit;
            }
            while (k < s.size() && s[k] != '.') ++k;   // skip a non-numeric suffix up to the next dot
            if (k < s.size()) ++k;
            return v;
        };
        const long x = part(a, i), y = part(b, j);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

struct EngineCheck {
    enum class Result { Unreachable, Ready, TooOld, Unknown } result = Result::Unreachable;
    std::string version, api;
};

// From the HTTP outcome of GET /api/v1/state: reachable means a 200 response was received.
inline EngineCheck checkEngine(bool reachable, const std::string& body) {
    EngineCheck check;
    if (!reachable) return check;
    const auto state = nlohmann::json::parse(body, nullptr, false);
    if (!state.is_object() || !state.contains("engine") || !state["engine"].is_object()) return check;
    if (state["engine"].contains("version") && state["engine"]["version"].is_string())
        check.version = state["engine"]["version"].get<std::string>();
    if (state.contains("apiVersion") && state["apiVersion"].is_string()) check.api = state["apiVersion"].get<std::string>();
    // The API version decides: development builds of the engine can carry an older engine.version
    // (for instance "1.3.0-alpha.2") while serving the 1.1 API that the relay needs.
    if (!check.api.empty() && compareVersions(check.api, kMinimumApi) >= 0) check.result = EngineCheck::Result::Ready;
    else if (check.version.empty()) check.result = EngineCheck::Result::Unknown;   // older API: let the relay decide
    else check.result = compareVersions(check.version, kMinimumEngine) >= 0 ? EngineCheck::Result::Ready
                                                                              : EngineCheck::Result::TooOld;
    return check;
}

inline std::string describe(const EngineCheck& check) {
    switch (check.result) {
    case EngineCheck::Result::Unreachable:
        return "TimoxVasio injoignable sur 127.0.0.1:52525 : moteur arrete ou non installe. IN et OUT restent sur la piste.";
    case EngineCheck::Result::TooOld:
        return "TimoxVasio " + check.version + (check.api.empty() ? "" : " (API " + check.api + ")") +
            " detecte : la version " + kMinimumEngine + " (API " + kMinimumApi + ") ou plus recente est requise.";
    case EngineCheck::Result::Unknown:
        return "TimoxVasio detecte, version non communiquee par l'API.";
    default:
        return "TimoxVasio " + (check.version.empty() ? std::string("?") : check.version) + (check.api.empty() ? "" : " (API " + check.api + ")") + " detecte.";
    }
}
}
