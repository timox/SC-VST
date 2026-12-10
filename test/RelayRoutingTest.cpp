// Expected values follow session.ps1 / router.ps1, which the C++ relay replaces.
#include "../relay/routing.h"
#include <cstdio>

using namespace timox::relay;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static json client(int pid, const char* name, const char* slot, std::vector<int> in, std::vector<int> out) {
    return {{"pid", pid}, {"processName", name}, {"processStart", "133"},
            {"inputChannels", in}, {"outputChannels", out}};
}
static json baseState() {
    return {
        {"configurationRevision", 7},
        {"engine", {{"physicalDriverId", "asio:rme"}, {"sampleRate", 48000}, {"bufferFrames", 256}}},
        {"virtualDrivers", json::array({{{"id", "TimoxVasio"}, {"clients", json::array({
            client(100, "Renoise.exe", "slot1", {1, 2, 3, 4}, {1, 2, 3, 4}),        // owner (DAW)
            client(200, "scfx-relay.exe", "slot9", {1, 2}, {1, 2}),                 // this relay
            client(300, "Bitwig.exe", "slot2", {1, 2, 3}, {1, 2}),
            client(400, "scsynth.exe", "slot9", {1, 2}, {1, 2})})}}})},
        {"physicalDrivers", json::array({
            {{"id", "asio:rme"}, {"name", "RME"},
             {"inputEndpoints", json::array({{{"id", "phys:in:1"}, {"channel", 1}, {"name", "Mic"}}, {{"id", "phys:in:2"}, {"channel", 2}, {"name", "Mic R"}}})},
             {"outputEndpoints", json::array({{{"id", "phys:out:1"}, {"channel", 1}, {"name", "Main"}}, {{"id", "phys:out:2"}, {"channel", 2}, {"name", "Main R"}}, {{"id", "phys:out:3"}, {"channel", 3}, {"name", "Odd"}}})}},
            {{"id", "asio:other"}, {"name", "Other"}, {"inputEndpoints", json::array({{{"id", "x"}, {"channel", 1}}, {{"id", "y"}, {"channel", 2}}})}}})},
        {"wasapiBridges", json::array({
            {{"id", "spotify"}, {"inputEndpoints", json::array({{{"id", "wasapi:spotify:input:1"}, {"channel", 1}, {"name", "L"}}, {{"id", "wasapi:spotify:input:2"}, {"channel", 2}, {"name", "R"}}})}},
            {{"id", "scfx_abc_55_9"}, {"inputEndpoints", json::array({{{"id", "own"}, {"channel", 1}}, {{"id", "own2"}, {"channel", 2}}})}}})},
        {"configuredRoutes", json::array({route("user.a", "phys:in:1", "elsewhere:1")})},
        {"routes", json::array({route("user.a", "phys:in:1", "elsewhere:1")})},
        {"configuredWasapiBridges", json::array({{{"id", "spotify"}, {"processCreationTime", "1"}, {"processImagePath", "s.exe"}}})}};
}
static std::string decode64(const std::string& s) {
    static const std::string t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out; unsigned v = 0; int bits = -8;
    for (char c : s) { if (c == '=') break; v = (v << 6) | t.find(c); bits += 6; if (bits >= 0) { out += char((v >> bits) & 0xFF); bits -= 8; } }
    return out;
}

int main() {
    // Stored endpoints use PID and creation time, independent of executable name.
    const auto s = baseState();
    const json* relay = findClient(s, 200, "scfx-relay.exe");
    const json* sc = findClient(s, 400, "scsynth.exe");
    CHECK(relay && sc && !findClient(s, 200, "powershell.exe"));
    CHECK(endpoint(*relay, "input", 1, true) == "virtual:TimoxVasio:200@133:input:1");
    CHECK(endpoint(*relay, "output", 2, false) == "virtual:TimoxVasio:200:output:2");
    json noSlot = *relay; noSlot["processName"] = "renamed.exe";
    CHECK(endpoint(noSlot, "input", 1, true) == "virtual:TimoxVasio:200@133:input:1");
    json restarted = *relay; restarted["processStart"] = "134";
    CHECK(endpoint(restarted, "input", 1, true) != endpoint(*relay, "input", 1, true));
    json unidentified = *relay; unidentified.erase("processStart");
    bool refused = false;
    try { endpoint(unidentified, "input", 1, true); } catch (const std::runtime_error&) { refused = true; }
    CHECK(refused);
    CHECK(base64("ab") == "YWI=" && base64("abc") == "YWJj" && base64("a") == "YQ==" && decode64(base64("x\ny")) == "x\ny");

    // Ports: owner and relay excluded, only complete odd/even pairs, active physical driver only,
    // this instance's own capture bridges hidden.
    std::vector<AudioApp> apps{{555, "C:\\a.exe", "777", "Lecteur"}, {100, "C:\\r.exe", "1", "Owner"}, {0, "x", "1", "none"}};
    const auto ports = routerPorts(s, 100, 200, apps, "abc");
    std::vector<std::string> labels;
    for (const auto& p : ports) labels.push_back(p.leg + "|" + p.label);
    const std::vector<std::string> expected{
        "receive|Bitwig.exe PID 300 - 1/2", "send|Bitwig.exe PID 300 - 1/2",
        "receive|scsynth.exe PID 400 - 1/2", "send|scsynth.exe PID 400 - 1/2",
        "receive|RME - 1/2 Mic + Mic R", "send|RME - 1/2 Main + Main R",
        "receive|Windows - Lecteur (PID 555) - 1/2",
        "receive|spotify - 1/2 L + R"};
    CHECK(labels == expected);
    for (size_t i = 0; i < labels.size() && i < expected.size(); ++i)
        if (labels[i] != expected[i]) std::fprintf(stderr, "  port %zu: %s\n", i, labels[i].c_str());
    CHECK(decode64(ports[0].key) == "virtual:TimoxVasio:300@133:output:1\nvirtual:TimoxVasio:300@133:output:2");
    CHECK(ports[0].live[1] == "virtual:TimoxVasio:300:output:2");
    const auto& app = ports[6];
    CHECK(decode64(app.key) == "process:555:777" && app.stable[0] == "wasapi:scfx_abc_555_777:input:1");
    CHECK(app.capture["kind"] == "processLoopback" && app.capture["processId"] == 555 && app.capture["processCreationTime"] == "777");
    // Both channel names; the driver name repeated by some drivers is dropped.
    CHECK(pairNames("SSL ASIO Driver 1 · Mon L", "SSL ASIO Driver 1 · Mon R", "SSL ASIO Driver 1") == "Mon L + Mon R");
    CHECK(pairNames("Out", "", "X") == "Out" && pairNames("", "", "X").empty());
    CHECK(portList({ports[0]}) == "receive\t" + ports[0].key + "\tBitwig.exe PID 300 - 1/2");
    // A process started by the instance (here pid 400, a scsynth child of the relay) is never offered.
    const auto own = routerPorts(s, std::set<std::uint32_t>{100, 200, 400}, apps, "abc");
    for (const auto& p : own) CHECK(p.label.find("scsynth.exe") == std::string::npos);
    CHECK(own.size() == ports.size() - 2);

    // Router cables: receive lands on the relay inputs, send leaves its outputs.
    const std::string prefix = "com.timoxvasio.scfx.vst.abc.";
    const auto cables = routerCables(ports, {ports[4].key, ports[5].key}, *relay, prefix);
    CHECK(cables.size() == 4);
    CHECK(cables[0].leg == "receive" && cables[0].stable["id"] == prefix + "receive.0" &&
          cables[0].stable["sourceEndpointId"] == "phys:in:1" &&
          cables[0].stable["destinationEndpointId"] == "virtual:TimoxVasio:200@133:input:1" &&
          cables[0].destination == "virtual:TimoxVasio:200:input:1");
    CHECK(cables[3].leg == "send" && cables[3].stable["sourceEndpointId"] == "virtual:TimoxVasio:200@133:output:2" &&
          cables[3].stable["destinationEndpointId"] == "phys:out:2");
    CHECK(routerCables(ports, {"-", "-"}, *relay, prefix).empty());
    bool threw = false;
    try { routerCables(ports, {"absent", "-"}, *relay, prefix); } catch (const std::runtime_error& e) {
        threw = std::string(e.what()) == "Port absent ou ambigu. Actualisez la selection."; }
    CHECK(threw);
    threw = false;   // a receive key used on the send side is not a match
    try { routerCables(ports, {"-", ports[4].key}, *relay, prefix); } catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);

    // Chain without SC: one "through" cable per side from IN straight to OUT.
    auto chain = chainCables(ports, {ports[4].key, ports[5].key}, *relay, nullptr, prefix);
    CHECK(chain.size() == 2 && chain[0].leg == "patch" && chain[0].stable["id"] == prefix + "through.0" &&
          chain[0].stable["sourceEndpointId"] == "phys:in:1" && chain[0].stable["destinationEndpointId"] == "phys:out:1");
    // Chain without SC and only one end: falls back to router cables.
    CHECK(chainCables(ports, {ports[4].key, "-"}, *relay, nullptr, prefix).size() == 2);
    // Chain with SC: IN -> scsynth inputs, scsynth outputs -> OUT.
    chain = chainCables(ports, {ports[4].key, ports[5].key}, *relay, sc, prefix);
    CHECK(chain.size() == 4 && chain[0].stable["id"] == prefix + "in.0" && chain[1].stable["id"] == prefix + "out.0");
    CHECK(chain[0].stable["destinationEndpointId"] == "virtual:TimoxVasio:400@133:input:1" && chain[0].leg == "patch");
    CHECK(chain[1].stable["sourceEndpointId"] == "virtual:TimoxVasio:400@133:output:1" &&
          chain[1].stable["destinationEndpointId"] == "phys:out:1" && chain[1].capture.is_null());
    // Chain with SC and no IN: the track itself (relay outputs) feeds scsynth, leg tagged "send".
    chain = chainCables(ports, {"-", ports[5].key}, *relay, sc, prefix);
    CHECK(chain[0].leg == "send" && chain[0].stable["sourceEndpointId"] == "virtual:TimoxVasio:200@133:output:1");
    chain = chainCables(ports, {ports[4].key, "-"}, *relay, sc, prefix);
    CHECK(chain[1].leg == "receive" && chain[1].stable["destinationEndpointId"] == "virtual:TimoxVasio:200@133:input:1");

    // Insert cables: relay out 1/2 -> scsynth in 1/2 -> relay in 1/2.
    const auto insert = insertCables(*relay, *sc, prefix);
    CHECK(insert.size() == 4 && insert[0].stable["id"] == prefix + "send.0" && insert[1].stable["id"] == prefix + "return.0");
    CHECK(insert[1].stable["sourceEndpointId"] == "virtual:TimoxVasio:400@133:output:1" &&
          insert[1].stable["destinationEndpointId"] == "virtual:TimoxVasio:200@133:input:1");
    json narrow = *sc; narrow["inputChannels"] = {1};
    threw = false;
    try { insertCables(*relay, narrow, prefix); } catch (const std::runtime_error& e) {
        threw = std::string(e.what()) == "ASIO channel unavailable on send (2 -> 2)."; }
    CHECK(threw);

    // Transactions: add keeps foreign routes and carries the revision and engine format.
    auto add = change(s, insert, false);
    CHECK(add && (*add)["routes"].size() == 5 && (*add)["expectedConfigurationRevision"] == 7 &&
          (*add)["physicalDriverId"] == "asio:rme" && (*add)["sampleRate"] == 48000 && (*add)["bufferFrames"] == 256);
    json applied = s;
    applied["configuredRoutes"] = (*add)["routes"]; applied["routes"] = (*add)["routes"];
    CHECK(!change(applied, insert, false));                       // already configured: nothing to do
    auto removal = change(applied, insert, true);
    CHECK(removal && (*removal)["routes"].size() == 1 && (*removal)["routes"][0]["id"] == "user.a");
    CHECK(!change(s, insert, true));
    json taken = s;
    taken["routes"].push_back(route(prefix + "send.0", "other:1", "other:2"));
    threw = false;
    try { change(taken, insert, false); } catch (const std::runtime_error& e) {
        threw = std::string(e.what()) == "Route ID already used: " + prefix + "send.0"; }
    CHECK(threw);
    json busy = s;
    busy["routes"].push_back(route("user.b", "x", insert[0].stable["destinationEndpointId"]));
    threw = false;
    try { change(busy, insert, false); } catch (const std::runtime_error& e) { threw = std::string(e.what()) == "Input already routed by user.b"; }
    CHECK(threw);
    // A saved route from a closed application does not occupy a live input.
    json dormant = s;
    const auto dormantRoute = route("closed.app", "virtual:TimoxVasio:999@133:output:1",
                                    insert[0].stable["destinationEndpointId"]);
    dormant["configuredRoutes"].push_back(dormantRoute);
    threw = false;
    std::optional<json> dormantChange;
    try { dormantChange = change(dormant, insert, false); } catch (const std::runtime_error&) { threw = true; }
    CHECK(!threw && dormantChange && (*dormantChange)["routes"].size() == 6);
    if (dormantChange) CHECK((*dormantChange)["routes"][1] == dormantRoute);
    // ID collisions remain invalid even for inactive saved routes.
    dormant["configuredRoutes"][1]["id"] = prefix + "send.0";
    threw = false;
    try { change(dormant, insert, false); } catch (const std::runtime_error& e) {
        threw = std::string(e.what()) == "Route ID already used: " + prefix + "send.0";
    }
    CHECK(threw);
    json noRevision = s; noRevision.erase("configurationRevision");
    threw = false;
    try { change(noRevision, insert, false); } catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);

    // Status flags: "<send> <receive>" from routes that are active, unmuted and owned.
    CHECK((routingFlags(applied, cables, 48000) == std::array<int, 2>{0, 0}));
    json live = s;
    for (const auto& c : cables) { live["routes"].push_back(c.stable); live["configuredRoutes"].push_back(c.stable); }
    CHECK((routingFlags(live, cables, 48000) == std::array<int, 2>{1, 1}));
    CHECK((routingFlags(live, cables, 44100) == std::array<int, 2>{0, 0}));
    live["routes"][1]["mute"] = true;
    CHECK((routingFlags(live, cables, 48000) == std::array<int, 2>{1, 0}) && !chainComplete(live, cables, 48000));

    // Bridge flags: any active route on the relay's ports, including one drawn in the patchbay.
    CHECK((bridgeFlags(s, *relay, 48000) == std::array<int, 2>{0, 0}));
    json patched = s;
    patched["routes"].push_back(route("user.patch", "virtual:TimoxVasio:200:output:1", "phys:out:1"));
    CHECK((bridgeFlags(patched, *relay, 48000) == std::array<int, 2>{1, 0}));
    patched["routes"].push_back(route("user.back", "phys:in:2", "virtual:TimoxVasio:200@133:input:2"));
    CHECK((bridgeFlags(patched, *relay, 48000) == std::array<int, 2>{1, 1}));
    CHECK((bridgeFlags(patched, *relay, 44100) == std::array<int, 2>{0, 0}));
    patched["routes"][1]["mute"] = true;
    CHECK((bridgeFlags(patched, *relay, 48000) == std::array<int, 2>{0, 1}));
    CHECK((bridgeFlags(patched, json(), 48000) == std::array<int, 2>{0, 0}));

    // Missing routes: none configured yet, all configured, one deleted elsewhere.
    CHECK(routesMissing(s, cables) && !routesMissing(s, {}));
    json configured = s;
    for (const auto& c : cables) configured["configuredRoutes"].push_back(c.stable);
    CHECK(!routesMissing(configured, cables));
    configured["configuredRoutes"].erase(configured["configuredRoutes"].begin() + 2);
    CHECK(routesMissing(configured, cables));

    // Switch: new selection replaces this instance's cables in one transaction.
    json current = s;
    for (const auto& c : cables) { current["routes"].push_back(c.stable); current["configuredRoutes"].push_back(c.stable); }
    const auto onlySend = routerCables(ports, {"-", ports[5].key}, *relay, prefix);
    auto sw = switchRoutes(current, cables, onlySend);
    CHECK(sw && (*sw)["routes"].size() == 3 && !sw->contains("wasapiBridges"));
    // Same selection: like router.ps1, the plan re-applies the same routes (the caller skips an
    // unchanged request before planning).
    sw = switchRoutes(current, cables, cables);
    CHECK(sw && (*sw)["routes"] == current["configuredRoutes"]);
    sw = switchRoutes(current, cables, {});
    CHECK(sw && (*sw)["routes"].size() == 1);                     // stop: only foreign routes remain

    // Switch to an application capture adds its WASAPI bridge; leaving it drops the bridge.
    const auto capture = routerCables(ports, {app.key, "-"}, *relay, prefix);
    sw = switchRoutes(s, {}, capture);
    CHECK(sw && (*sw)["wasapiBridges"].size() == 2 && (*sw)["wasapiBridges"][1]["id"] == "scfx_abc_555_777");
    json captured = s;
    captured["configuredWasapiBridges"] = (*sw)["wasapiBridges"];
    for (const auto& c : capture) { captured["routes"].push_back(c.stable); captured["configuredRoutes"].push_back(c.stable); }
    sw = switchRoutes(captured, capture, cables);
    CHECK(sw && (*sw)["wasapiBridges"].size() == 1 && (*sw)["wasapiBridges"][0]["id"] == "spotify");
    json clash = s;
    clash["configuredWasapiBridges"].push_back({{"id", "scfx_abc_555_777"}, {"processCreationTime", "1"}, {"processImagePath", "C:\\a.exe"}});
    threw = false;
    try { switchRoutes(clash, {}, capture); } catch (const std::runtime_error& e) { threw = std::string(e.what()) == "Capture ID already in use."; }
    CHECK(threw);

    // Numbers and strings from the API compare alike.
    CHECK(text(json(42)) == "42" && text(json("42")) == "42" && text(json()) == "" && number({{"a", "12"}}, "a") == 12);
    const auto reported = reportedApps({{"windowsAudioApplications", json::array({{{"processId", 9}, {"imagePath", "p"}, {"creationTime", 13}, {"displayName", "d"}}, {{"processId", 0}}})}});
    CHECK(reported.size() == 1 && reported[0].creationTime == "13");

    if (!failures) std::puts("relay routing: all checks passed");
    return failures ? 1 : 0;
}
