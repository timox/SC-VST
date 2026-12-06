// TimoxVasio SC FX only: interpretation of GET /api/v1/state for the engine presence check.
#include "../session/EngineCheck.h"
#include <cstdio>

using namespace timox::scfx;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main() {
    CHECK(compareVersions("1.3.2", "1.3.2") == 0 && compareVersions("1.3.10", "1.3.2") > 0);
    CHECK(compareVersions("1.3.1", "1.3.2") < 0 && compareVersions("2.0", "1.9.9") > 0);
    CHECK(compareVersions("1.3", "1.3.0") == 0 && compareVersions("1.3.2-test", "1.3.2") == 0);

    CHECK(checkEngine(false, "").result == EngineCheck::Result::Unreachable);
    auto c = checkEngine(true, R"({"apiVersion":"1.1","engine":{"version":"1.3.3-alpha.1","state":"running"}})");
    CHECK(c.result == EngineCheck::Result::Ready && c.version == "1.3.3-alpha.1");
    c = checkEngine(true, R"({"engine":{"version":"1.3.2"}})");
    CHECK(c.result == EngineCheck::Result::TooOld && describe(c).find("1.3.2") != std::string::npos);
    CHECK(checkEngine(true, R"({"engine":{"state":"running"}})").result == EngineCheck::Result::Unknown);
    CHECK(checkEngine(true, "not json").result == EngineCheck::Result::Unreachable);
    CHECK(checkEngine(true, R"({"engine":{"version":"1.4.0-rc1"}})").result == EngineCheck::Result::Ready);

    CHECK(checkEngine(true, "{}").result == EngineCheck::Result::Unreachable);
    CHECK(compareVersions("1.999999999999999999999999.0", "1.3.2") > 0);
    if (!failures) std::puts("engine check: all checks passed");
    return failures ? 1 : 0;
}
