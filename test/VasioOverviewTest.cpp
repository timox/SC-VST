// Text of the TimoxVasio tab, built from GET /api/v1/state.
#include "../session/VasioOverview.h"
#include <cstdio>

using namespace timox::scfx;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main() {
    auto down = vasioOverview(false, "");
    CHECK(!down.reachable && down.routes.empty() && down.engine.find("injoignable") != std::string::npos);

    const std::string body = R"({"apiVersion":"1.1","engine":{"version":"1.3.3-alpha.1","sampleRate":48000,"bufferFrames":256,
        "physicalDriverId":"ASIO4ALL"},"routes":[
        {"id":"user.a","sourceEndpointId":"phys:in:1","destinationEndpointId":"virtual:TimoxVasio:app:bitwig.exe:input:1","mute":false},
        {"id":"com.timoxvasio.scfx.vst.abc.in.0","sourceEndpointId":"virtual:TimoxVasio:app:renoise.exe:slot2:output:1",
         "destinationEndpointId":"virtual:TimoxVasio:app:scfx-relay.exe:abc:input:1","mute":true}]})";
    auto up = vasioOverview(true, body);
    CHECK(up.reachable && up.routes.size() == 2 && up.instanceRoutes == 1);
    CHECK(up.engine.find("1.3.3-alpha.1") != std::string::npos && up.engine.find("48000 Hz, 256") != std::string::npos);
    CHECK(up.engine.find("API 1.1") != std::string::npos && up.engine.find("ASIO4ALL") != std::string::npos);
    CHECK(up.routes[0] == "phys in 1  ->  bitwig.exe input 1");
    CHECK(up.routes[1] == "renoise.exe slot2 output 1  ->  scfx-relay.exe abc input 1  (muette)  [SC FX]");

    auto old = vasioOverview(true, R"({"engine":{"version":"1.2.0"}})");
    CHECK(old.reachable && old.routes.empty() && old.engine.find("1.3.5 ou plus") != std::string::npos);
    CHECK(!vasioOverview(true, "not json").reachable);

    if (!failures) std::puts("vasio overview: all checks passed");
    return failures ? 1 : 0;
}
