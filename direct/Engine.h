#pragma once
#include "MacroRanges.h"
#include <filesystem>
#include <memory>

struct World;

namespace timox::scfx {
class Engine {
public:
    static constexpr int latency = 64;
    Engine(double rate, const std::filesystem::path& definition, const std::filesystem::path& plugins,const MacroRanges& bounds);
    void process(float* const* input, float* const* output, int frames, float wet,const std::array<float,4>& macros) noexcept;

private:
    struct Cleanup { void operator()(World*) const noexcept; };
    std::unique_ptr<World, Cleanup> world;
    std::array<std::array<float, latency>, 2> dry{}, rendered{};
    MacroRanges ranges;
    int position = 0;
};
}
