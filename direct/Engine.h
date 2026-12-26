#pragma once
#include "../dsp/AnalyzerBus.h"
#include "../direct/Transport.h"
#include "../dsp/Modulation.h"
#include "MacroRanges.h"
#include <filesystem>
#include <atomic>
#include <chrono>
#include <memory>

struct World;

namespace timox::scfx {
class Engine {
public:
    static constexpr int latency = 64;
    Engine(double rate, const std::filesystem::path& definition, const std::filesystem::path& plugins,const MacroRanges& bounds);
    std::string meter() const;
    void process(float* const* input, float* const* output, int frames, float wet,const std::array<float,kMacroCount>& macros, Transport transport, ModExchange& exchange) noexcept;

private:
    struct Cleanup { void operator()(World*) const noexcept; };
    std::unique_ptr<World, Cleanup> world;
    std::array<std::array<float, latency>, 2> dry{}, rendered{};
    const double sampleRate;
    unsigned units=0;
    double elapsed=0;
    unsigned measuredFrames=0;
    std::atomic<float> cpu{-1.f};
    std::atomic<long long> lastReportMs{0};
    MacroRanges ranges;
    Modulation settings;
    unsigned revision=0;
    Modulator modulator;
    AnalyzerBus inputBus;
    float wetFrom=1.f, wetTo=1.f;
    bool wetActive=false;
    int position = 0;
};
}
