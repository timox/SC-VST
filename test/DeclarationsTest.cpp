// DSP sheet declarations: reading arguments and ranges, validating, regenerating the code.
#include "../direct/Declarations.h"
#include <cstdio>

using namespace timox::scfx;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main() {
    const std::string code = "// note libre\n// @range coupure 100 12000\n{ |input, coupure, q = 0.5|\n    BLowPass.ar(input, coupure, q)\n}\n";
    auto list = declarations(code);
    CHECK(list.size() == 2 && list[0].name == "coupure" && list[0].min == 100 && list[0].max == 12000);
    CHECK(list[1].name == "q" && list[1].min == 0 && list[1].max == 1);

    // Add a range, add an argument, drop none: defaults and body are kept, old range lines replaced.
    list[1].min = 0.1f; list[1].max = 4;
    list.push_back({"gain", 0, 2});
    CHECK(validate(list).empty());
    auto out = regenerate(code, list);
    const std::string expected = "// @range coupure 100 12000\n// @range q 0.1 4\n// @range gain 0 2\n"
        "// note libre\n{ |input, coupure, q = 0.5, gain|\n    BLowPass.ar(input, coupure, q)\n}\n";
    CHECK(out == expected);
    if (out != expected) std::fprintf(stderr, "---\n%s---\n", out.c_str());
    CHECK(declarations(out) == list);
    CHECK(regenerate(out, list) == out);          // idempotent

    // Remove an argument: it leaves the signature and its range line.
    list.erase(list.begin());
    out = regenerate(code, list);
    CHECK(out.find("coupure 100") == std::string::npos && out.find("{ |input, q = 0.5, gain|") != std::string::npos);

    // "arg" form, function without signature, no function at all.
    CHECK(regenerate("{ arg input, a; input * a }", {{"b", 0, 1}}) == "// @range b 0 1\n{ arg input, b; input * a }");
    CHECK(regenerate("{ input * 0.5 }", {{"g", 0, 2}}) == "// @range g 0 2\n{ |input, g| input * 0.5 }");
    CHECK(regenerate("{ |input| input }", {}) == "{ |input| input }");

    // Validation messages.
    CHECK(!validate({{"Gain", 0, 1}}).empty() && !validate({{"input", 0, 1}}).empty());
    CHECK(!validate({{"a", 0, 1}, {"a", 0, 1}}).empty() && !validate({{"a", 1, 1}}).empty());
    CHECK(!validate({{"a-b", 0, 1}}).empty());
    std::vector<Declaration> many;
    for (unsigned i = 0; i <= kMacroCount; ++i) many.push_back({"a" + std::to_string(i), 0, 1});
    CHECK(!validate(many).empty());
    CHECK(number(0.004f) == "0.004" && number(12000) == "12000" && number(-1.5f) == "-1.5");

    if (!failures) std::puts("declarations: all checks passed");
    return failures ? 1 : 0;
}
