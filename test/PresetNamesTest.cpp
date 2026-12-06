#include "../vst3/PresetNames.h"
#include <cstdio>
using namespace timox::scfx;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
int main() {
    const std::vector<std::string> names{"Délai stéréo", "basse", "Delay court", "Chorus"};
    CHECK((filterNames(names, "") == std::vector<std::string>{"basse", "Chorus", "Delay court", "Délai stéréo"}));
    CHECK((filterNames(names, "DEL") == std::vector<std::string>{"Delay court"}));
    CHECK((filterNames(names, "é") == std::vector<std::string>{"Délai stéréo"}));
    CHECK(filterNames(names, "zzz").empty());
    CHECK(copyName("basse", names) == "basse copie");
    CHECK(copyName("basse", {"basse", "basse copie", "basse copie 2"}) == "basse copie 3");
    CHECK(copyName("Basse", {"basse COPIE"}) == "Basse copie 2");
    CHECK(copyName(u8"Café", {}) == u8"Café copie");
    CHECK(copyName(std::string(73,'a') + u8"éz", {}) == std::string(73,'a') + " copie");
    const auto longName = std::string(78, 'a') + "é";
    const auto copy = copyName(longName, {});
    CHECK(copy.size() <= 80 && copy.size() == 74 + 6 && copy.compare(copy.size() - 6, 6, " copie") == 0);
    if (!failures) std::puts("preset names: all checks passed");
    return failures ? 1 : 0;
}
