#pragma once
// Pure routing logic of the TimoxVasio relay: port discovery, cable plans and configuration
// transactions. Port of session.ps1 / router.ps1; no Windows or network dependency, so it is
// unit-tested on any platform. Every function works on the JSON returned by GET /api/v1/state.
#include "../third_party/nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace timox::relay {
using json = nlohmann::json;

// Values the API may send as strings or numbers (pids, process start stamps) compare as text.
inline std::string text(const json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_number_unsigned()) return std::to_string(value.get<std::uint64_t>());
    if (value.is_number_integer()) return std::to_string(value.get<std::int64_t>());
    if (value.is_null()) return {};
    return value.dump();
}
inline std::string field(const json& object, const char* key) {
    return object.is_object() && object.contains(key) ? text(object[key]) : std::string{};
}
inline const json& items(const json& object, const char* key) {
    static const json empty = json::array();
    return object.is_object() && object.contains(key) && object[key].is_array() ? object[key] : empty;
}
inline long long number(const json& object, const char* key, long long fallback = 0) {
    if (!object.is_object() || !object.contains(key)) return fallback;
    const auto& v = object[key];
    if (v.is_number()) return v.get<long long>();
    if (v.is_string()) try { return std::stoll(v.get<std::string>()); } catch (...) {}
    return fallback;
}
inline std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}
inline bool startsWith(const std::string& value, const std::string& prefix) {
    return value.compare(0, prefix.size(), prefix) == 0;
}
inline std::string base64(const std::string& data) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    for (; i + 2 < data.size(); i += 3) {
        const unsigned v = (unsigned char)data[i] << 16 | (unsigned char)data[i + 1] << 8 | (unsigned char)data[i + 2];
        out += table[v >> 18]; out += table[v >> 12 & 63]; out += table[v >> 6 & 63]; out += table[v & 63];
    }
    if (i + 1 == data.size()) {
        const unsigned v = (unsigned char)data[i] << 16;
        out += table[v >> 18]; out += table[v >> 12 & 63]; out += "==";
    } else if (i + 2 == data.size()) {
        const unsigned v = (unsigned char)data[i] << 16 | (unsigned char)data[i + 1] << 8;
        out += table[v >> 18]; out += table[v >> 12 & 63]; out += table[v >> 6 & 63]; out += '=';
    }
    return out;
}

// --- clients and endpoints ------------------------------------------------------------------

inline const json* findClient(const json& state, std::uint32_t pid, const std::string& processName) {
    for (const auto& driver : items(state, "virtualDrivers")) {
        if (field(driver, "id") != "TimoxVasio") continue;
        for (const auto& client : items(driver, "clients"))
            if (number(client, "pid", -1) == pid && field(client, "processName") == processName) return &client;
    }
    return nullptr;
}
// Stored IDs include process creation time; live IDs name the current process.
inline std::string endpoint(const json& client, const std::string& direction, long long channel, bool stable) {
    std::string owner = field(client, "pid");
    if (stable) {
        const auto start = field(client, "processStart");
        if (start.empty() || start == "0") throw std::runtime_error("Missing TimoxVasio processStart.");
        owner += "@" + start;
    }
    return "virtual:TimoxVasio:" + owner + ":" + direction + ":" + std::to_string(channel);
}

struct Cable {
    std::string leg;
    json capture;                       // WASAPI process-loopback bridge this cable needs, or null
    std::string source, destination;    // live endpoint IDs
    json stable;                        // route object sent to the API
};
inline json route(const std::string& id, const std::string& source, const std::string& destination) {
    return {{"id", id}, {"sourceEndpointId", source}, {"destinationEndpointId", destination}, {"gainDb", 0}, {"mute", false}};
}
inline bool owns(const json& r, const Cable& c) {
    const auto src = field(r, "sourceEndpointId"), dst = field(r, "destinationEndpointId");
    return (src == field(c.stable, "sourceEndpointId") && dst == field(c.stable, "destinationEndpointId")) ||
           (src == c.source && dst == c.destination);
}
inline bool routeActive(const json& state, const Cable& c) {
    for (const auto& r : items(state, "routes"))
        if (field(r, "id") == field(c.stable, "id") && !r.value("mute", false) && owns(r, c)) return true;
    return false;
}

// Insert mode: host -> scsynth -> host, two legs per stereo side.
inline std::vector<Cable> insertCables(const json& host, const json& peer, const std::string& prefix,
                                       long long send = 1, long long returnPair = 1) {
    auto has = [](const json& client, const char* key, long long ch) {
        for (const auto& v : items(client, key)) if (v.is_number() && v.get<long long>() == ch) return true;
        return false;
    };
    std::vector<Cable> cables;
    for (int side = 0; side < 2; ++side) {
        for (const std::string leg : {"send", "return"}) {
            const bool out = leg == "send";
            const json& from = out ? host : peer;
            const json& to = out ? peer : host;
            const long long o = out ? send + side : 1 + side, i = out ? 1 + side : returnPair + side;
            if (!has(from, "outputChannels", o) || !has(to, "inputChannels", i))
                throw std::runtime_error("ASIO channel unavailable on " + leg + " (" + std::to_string(o) + " -> " + std::to_string(i) + ").");
            cables.push_back({leg, nullptr, endpoint(from, "output", o, false), endpoint(to, "input", i, false),
                route(prefix + leg + "." + std::to_string(side), endpoint(from, "output", o, true), endpoint(to, "input", i, true))});
        }
    }
    return cables;
}

// --- router ports ---------------------------------------------------------------------------

struct PortPair {
    std::string leg, label, key;
    std::array<std::string, 2> stable, live;
    json capture;
};
struct AudioApp {
    std::uint32_t processId = 0;
    std::string imagePath, creationTime, displayName;
};
inline PortPair pair(const std::string& leg, std::string label, const std::string& left, const std::string& right,
                     const std::string& liveLeft, const std::string& liveRight) {
    for (auto& c : label) if (c == '\r' || c == '\n' || c == '\t') c = ' ';
    return {leg, label, base64(left + "\n" + right), {left, right}, {liveLeft, liveRight}, nullptr};
}
// "Mon L" + "Mon R" -> "Mon L + Mon R"; the driver name some drivers repeat in each endpoint is dropped.
inline std::string pairNames(std::string left, std::string right, const std::string& driver) {
    for (auto* name : {&left, &right}) {
        if (!driver.empty() && name->compare(0, driver.size(), driver) == 0) name->erase(0, driver.size());
        const auto start = name->find_first_not_of(" -·:\xC2\xB7");
        name->erase(0, start == std::string::npos ? name->size() : start);
    }
    if (left.empty()) return right;
    if (right.empty() || right == left) return left;
    return left + " + " + right;
}
inline void devicePairs(std::vector<PortPair>& out, const json& ports, const std::string& leg, const std::string& label) {
    for (const auto& left : ports) {
        const auto ch = number(left, "channel", 0);
        if (ch % 2 != 1) continue;
        for (const auto& right : ports) {
            if (number(right, "channel", 0) != ch + 1) continue;
            const auto names = pairNames(field(left, "name"), field(right, "name"), label);
            out.push_back(pair(leg, label + " - " + std::to_string(ch) + "/" + std::to_string(ch + 1) + (names.empty() ? "" : " " + names),
                field(left, "id"), field(right, "id"), field(left, "id"), field(right, "id")));
            break;
        }
    }
}
// `excluded`: processes that belong to the instance itself (host, relay and anything the relay started),
// never offered as IN or OUT so the plug-in cannot route into its own engine.
inline std::vector<PortPair> routerPorts(const json& state, const std::set<std::uint32_t>& excluded,
                                         const std::vector<AudioApp>& apps, const std::string& instanceId);
inline std::vector<PortPair> routerPorts(const json& state, std::uint32_t ownerPid, std::uint32_t bridgePid,
                                         const std::vector<AudioApp>& apps, const std::string& instanceId) {
    return routerPorts(state, std::set<std::uint32_t>{ownerPid, bridgePid}, apps, instanceId);
}
inline std::vector<PortPair> routerPorts(const json& state, const std::set<std::uint32_t>& excluded,
                                         const std::vector<AudioApp>& apps, const std::string& instanceId) {
    std::vector<PortPair> out;
    for (const auto& driver : items(state, "virtualDrivers")) {
        if (field(driver, "id") != "TimoxVasio") continue;
        for (const auto& client : items(driver, "clients")) {
            const auto pid = number(client, "pid", -1);
            if (pid >= 0 && excluded.count(static_cast<std::uint32_t>(pid))) continue;
            for (const std::string leg : {"receive", "send"}) {
                const std::string direction = leg == "receive" ? "output" : "input";
                const auto& channels = items(client, (direction + "Channels").c_str());
                auto has = [&](long long ch) {
                    for (const auto& v : channels) if (v.is_number() && v.get<long long>() == ch) return true;
                    return false;
                };
                for (const auto& v : channels) {
                    if (!v.is_number()) continue;
                    const auto ch = v.get<long long>();
                    if (ch % 2 != 1 || !has(ch + 1)) continue;
                    out.push_back(pair(leg, field(client, "processName") + " " + "PID " + field(client, "pid") + " - " +
                        std::to_string(ch) + "/" + std::to_string(ch + 1),
                        endpoint(client, direction, ch, true), endpoint(client, direction, ch + 1, true),
                        endpoint(client, direction, ch, false), endpoint(client, direction, ch + 1, false)));
                }
            }
        }
    }
    const auto physical = field(state.value("engine", json::object()), "physicalDriverId");
    for (const auto& driver : items(state, "physicalDrivers")) {
        if (field(driver, "id") != physical) continue;
        devicePairs(out, items(driver, "inputEndpoints"), "receive", field(driver, "name"));
        devicePairs(out, items(driver, "outputEndpoints"), "send", field(driver, "name"));
    }
    for (const auto& app : apps) {
        if (app.imagePath.empty() || app.creationTime.empty() || !app.processId || excluded.count(app.processId)) continue;
        const auto pid = std::to_string(app.processId);
        const auto id = "scfx_" + instanceId + "_" + pid + "_" + app.creationTime;
        const auto left = "wasapi:" + id + ":input:1", right = "wasapi:" + id + ":input:2";
        auto p = pair("receive", "Windows - " + app.displayName + " (PID " + pid + ") - 1/2", left, right, left, right);
        p.key = base64("process:" + pid + ":" + app.creationTime);
        p.capture = {{"id", id}, {"kind", "processLoopback"}, {"enabled", true}, {"bufferDuration100ns", 0},
            {"processId", app.processId}, {"processCreationTime", app.creationTime}, {"processImagePath", app.imagePath}};
        out.push_back(std::move(p));
    }
    for (const auto& device : items(state, "wasapiBridges")) {
        const auto id = field(device, "id");
        if (startsWith(id, "scfx_" + instanceId + "_")) continue;
        devicePairs(out, items(device, "inputEndpoints"), "receive", id);
        devicePairs(out, items(device, "outputEndpoints"), "send", id);
    }
    return out;
}
// Applications the engine reports as audio sessions; the relay adds windowed processes itself.
inline std::vector<AudioApp> reportedApps(const json& state) {
    std::vector<AudioApp> apps;
    for (const auto& a : items(state, "windowsAudioApplications")) {
        const auto pid = number(a, "processId", 0);
        if (pid <= 0) continue;
        apps.push_back({static_cast<std::uint32_t>(pid), field(a, "imagePath"), field(a, "creationTime"), field(a, "displayName")});
    }
    return apps;
}
inline std::string portList(const std::vector<PortPair>& ports) {
    std::string out;
    for (const auto& p : ports) out += (out.empty() ? "" : "\n") + p.leg + "\t" + p.key + "\t" + p.label;
    return out;
}

// --- cable plans ----------------------------------------------------------------------------

inline std::vector<Cable> routerCables(const std::vector<PortPair>& ports, const std::array<std::string, 2>& selection,
                                       const json& bridge, const std::string& prefix) {
    std::vector<Cable> cables;
    const std::array<std::string, 2> legs{"receive", "send"};
    for (int i = 0; i < 2; ++i) {
        if (selection[i] == "-") continue;
        const PortPair* match = nullptr;
        int count = 0;
        for (const auto& p : ports) if (p.key == selection[i] && p.leg == legs[i]) {match = &p; ++count;}
        if (count != 1) throw std::runtime_error("Port absent ou ambigu. Actualisez la selection.");
        for (int side = 0; side < 2; ++side) {
            const long long ch = side + 1;
            std::string src, liveSrc, dst, liveDst;
            if (legs[i] == "receive") {
                src = match->stable[side]; liveSrc = match->live[side];
                dst = endpoint(bridge, "input", ch, true); liveDst = endpoint(bridge, "input", ch, false);
            } else {
                dst = match->stable[side]; liveDst = match->live[side];
                src = endpoint(bridge, "output", ch, true); liveSrc = endpoint(bridge, "output", ch, false);
            }
            cables.push_back({legs[i], match->capture, liveSrc, liveDst,
                route(prefix + legs[i] + "." + std::to_string(side), src, dst)});
        }
    }
    return cables;
}
// Chain mode: IN -> (scsynth) -> OUT between external ports, the host track keeping its own sound.
inline std::vector<Cable> chainCables(const std::vector<PortPair>& ports, const std::array<std::string, 2>& selection,
                                      const json& bridge, const json* peer, const std::string& prefix) {
    const auto ends = routerCables(ports, selection, bridge, prefix);
    std::vector<Cable> inputs, outputs;
    for (const auto& e : ends) (e.leg == "receive" ? inputs : outputs).push_back(e);
    if (!peer && (inputs.empty() || outputs.empty())) return ends;
    std::vector<Cable> cables;
    for (int side = 0; side < 2; ++side) {
        const long long ch = side + 1;
        Cable first{"", nullptr, endpoint(bridge, "output", ch, false), "",
            {{"sourceEndpointId", endpoint(bridge, "output", ch, true)}}};
        Cable last{"", nullptr, "", endpoint(bridge, "input", ch, false),
            {{"destinationEndpointId", endpoint(bridge, "input", ch, true)}}};
        if (!inputs.empty()) first = inputs[side];
        if (!outputs.empty()) last = outputs[side];
        const std::vector<std::string> legs = peer ? std::vector<std::string>{"in", "out"} : std::vector<std::string>{"through"};
        for (const auto& leg : legs) {
            auto src = first.source, srcId = field(first.stable, "sourceEndpointId");
            auto dst = last.destination, dstId = field(last.stable, "destinationEndpointId");
            json capture = first.capture;
            std::string bridgeLeg = "patch";
            if (leg == "in") {
                dst = endpoint(*peer, "input", ch, false); dstId = endpoint(*peer, "input", ch, true);
                if (inputs.empty()) bridgeLeg = "send";
            } else if (leg == "out") {
                src = endpoint(*peer, "output", ch, false); srcId = endpoint(*peer, "output", ch, true); capture = nullptr;
                if (outputs.empty()) bridgeLeg = "receive";
            }
            cables.push_back({bridgeLeg, capture, src, dst, route(prefix + leg + "." + std::to_string(side), srcId, dstId)});
        }
    }
    return cables;
}

// --- configuration transactions -------------------------------------------------------------

// Payload for configuration.apply, or nothing when the configured routes would not change.
inline std::optional<json> change(const json& state, const std::vector<Cable>& cables, bool remove) {
    const auto& configured = items(state, "configuredRoutes");
    json routes = json::array();
    std::set<std::string> ids;
    for (const auto& r : configured) {
        bool owned = false;
        for (const auto& c : cables) if (field(c.stable, "id") == field(r, "id") && owns(r, c)) owned = true;
        if (!remove || !owned) {routes.push_back(r); ids.insert(field(r, "id"));}
    }
    if (!remove) {
        for (const auto& c : cables) {
            const auto id = field(c.stable, "id");
            for (const char* key : {"configuredRoutes", "routes"}) {
                for (const auto& r : items(state, key)) {
                    if (field(r, "id") == id) {
                        if (!owns(r, c)) throw std::runtime_error("Route ID already used: " + id);
                    } else {
                        const auto dst = field(r, "destinationEndpointId");
                        // Saved routes from closed applications do not occupy a live input.
                        if (std::string(key) == "routes" &&
                            (dst == c.destination || dst == field(c.stable, "destinationEndpointId")))
                            throw std::runtime_error("Input already routed by " + field(r, "id"));
                    }
                }
            }
            if (ids.insert(id).second) routes.push_back(c.stable);
        }
    }
    if (routes.size() == configured.size()) return std::nullopt;
    if (!state.contains("configurationRevision") || state["configurationRevision"].is_null())
        throw std::runtime_error("Configuration revision unavailable.");
    const auto& engine = state.contains("engine") ? state["engine"] : json::object();
    return json{{"routes", routes}, {"expectedConfigurationRevision", state["configurationRevision"]},
        {"physicalDriverId", engine.value("physicalDriverId", json())}, {"sampleRate", engine.value("sampleRate", json())},
        {"bufferFrames", engine.value("bufferFrames", json())}};
}

// Replace this instance's previous cables by the next ones in a single revision-checked transaction,
// including the WASAPI process-loopback bridge a capture source needs.
inline std::optional<json> switchRoutes(const json& state, const std::vector<Cable>& old, const std::vector<Cable>& next) {
    auto keep = [&](const json& r) {
        for (const auto& c : old) if (field(c.stable, "id") == field(r, "id") && owns(r, c)) return false;
        return true;
    };
    json snapshot = json::object();
    snapshot["configuredRoutes"] = json::array();
    snapshot["routes"] = json::array();
    for (const auto& r : items(state, "configuredRoutes")) if (keep(r)) snapshot["configuredRoutes"].push_back(r);
    for (const auto& r : items(state, "routes")) if (keep(r)) snapshot["routes"].push_back(r);
    snapshot["configurationRevision"] = state.value("configurationRevision", json());
    snapshot["engine"] = state.value("engine", json::object());
    auto result = change(snapshot, next, false);
    if (!result && snapshot["configuredRoutes"].size() < items(state, "configuredRoutes").size())
        result = change(state, old, true);
    if (!result) return std::nullopt;

    std::set<std::string> before;
    for (const auto& c : old) if (c.capture.is_object()) before.insert(field(c.capture, "id"));
    json wanted = nullptr;
    for (const auto& c : next) if (c.capture.is_object()) {wanted = c.capture; break;}
    if (!before.empty() || !wanted.is_null()) {
        json bridges = json::array();
        for (const auto& existing : items(state, "configuredWasapiBridges")) {
            const auto id = field(existing, "id");
            if (before.count(id) && (wanted.is_null() || field(wanted, "id") != id)) {
                const auto stem = "wasapi:" + id + ":";
                bool used = false;
                for (const auto& r : (*result)["routes"])
                    if (startsWith(field(r, "sourceEndpointId"), stem) || startsWith(field(r, "destinationEndpointId"), stem)) used = true;
                if (!used) continue;
            }
            bridges.push_back(existing);
        }
        if (!wanted.is_null()) {
            const json* existing = nullptr;
            for (const auto& b : bridges) if (field(b, "id") == field(wanted, "id")) existing = &b;
            if (!existing) bridges.push_back(wanted);
            else if (field(*existing, "processCreationTime") != field(wanted, "processCreationTime") ||
                     field(*existing, "processImagePath") != field(wanted, "processImagePath"))
                throw std::runtime_error("Capture ID already in use.");
        }
        (*result)["wasapiBridges"] = bridges;
    }
    return result;
}

// Router status flags written to the session "routing" file: "<send> <receive>".
inline std::array<int, 2> routingFlags(const json& state, const std::vector<Cable>& cables, long long rate) {
    std::array<int, 2> flags{};
    const bool rateOk = number(state.value("engine", json::object()), "sampleRate", -1) == rate;
    const std::array<std::string, 2> legs{"send", "receive"};
    for (int i = 0; i < 2; ++i) {
        int confirmed = 0;
        for (const auto& c : cables) if (c.leg == legs[i] && routeActive(state, c)) ++confirmed;
        flags[i] = confirmed == 2 && rateOk;
    }
    return flags;
}
// Bridge flags "<send> <receive>": the track counts as connected as soon as an active route touches
// this client's ports, whoever drew it (the plug-in's selectors or the TimoxVasio patchbay).
inline std::array<int, 2> bridgeFlags(const json& state, const json& self, long long rate) {
    std::array<int, 2> flags{};
    if (self.is_null() || number(state.value("engine", json::object()), "sampleRate", -1) != rate) return flags;
    std::set<std::string> outputs, inputs;
    for (long long ch = 1; ch <= 2; ++ch)
        for (bool stable : {true, false}) {
            outputs.insert(endpoint(self, "output", ch, stable));
            inputs.insert(endpoint(self, "input", ch, stable));
        }
    for (const auto& r : items(state, "routes")) {
        if (r.value("mute", false)) continue;
        if (outputs.count(field(r, "sourceEndpointId"))) flags[0] = 1;
        if (inputs.count(field(r, "destinationEndpointId"))) flags[1] = 1;
    }
    return flags;
}
// True when one of this instance's cables is no longer configured (engine restart, route deleted
// elsewhere): the relay then requests it again.
inline bool routesMissing(const json& state, const std::vector<Cable>& cables) {
    for (const auto& c : cables) {
        bool found = false;
        for (const auto& r : items(state, "configuredRoutes"))
            if (field(r, "id") == field(c.stable, "id") && owns(r, c)) { found = true; break; }
        if (!found) return true;
    }
    return false;
}
inline bool chainComplete(const json& state, const std::vector<Cable>& cables, long long rate) {
    for (const auto& c : cables) if (!routeActive(state, c)) return false;
    return number(state.value("engine", json::object()), "sampleRate", -1) == rate;
}
}
