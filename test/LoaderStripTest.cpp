#include "../loader/Strip.h"
#include <cstdio>
#include <limits>
#include <random>
#define check(v) do { if (!(v)) { std::printf("line %d: %s\n", __LINE__, #v); return 1; } } while (false)
using timox::loader::Strip;
int main() {
    constexpr unsigned frames = 64, latency = 100, blocks = 40;
    std::mt19937 random(1);
    std::uniform_real_distribution<float> noise(-1.f, 1.f);
    std::vector<float> in(frames * blocks * 2), out(in.size());
    for (auto& v : in) v = noise(random);
    std::vector<float> line[2]{std::vector<float>(latency), std::vector<float>(latency)};
    unsigned at = 0;
    // Half gain, `latency` samples late, overwriting its input as some effects do.
    const auto half = [&](float** src, float** dst) {
        for (unsigned f = 0; f < frames; ++f, at = (at + 1) % latency)
            for (int ch = 0; ch < 2; ++ch) { std::swap(src[ch][f], line[ch][at]); dst[ch][f] = src[ch][f] * .5f; }
        return true;
    };
    Strip strip;
    strip.prepare(48000, frames, latency, false);
    for (unsigned b = 0; b < blocks; ++b) strip.process(&in[b * frames * 2], &out[b * frames * 2], frames, b >= 20, half);
    for (unsigned f = latency; f < 20 * frames; ++f) for (int ch = 0; ch < 2; ++ch) check(out[2 * f + ch] == in[2 * (f - latency) + ch] * .5f);
    // The fade lasts 480 samples and stays between both signals, then the input is exact and still aligned.
    for (unsigned f = 20 * frames; f < blocks * frames; ++f) for (int ch = 0; ch < 2; ++ch) {
        const float dry = in[2 * (f - latency) + ch], v = out[2 * f + ch];
        if (f >= 20 * frames + 480) check(v == dry);
        else check(std::fabs(v) >= std::fabs(dry) * .4999f && std::fabs(v) <= std::fabs(dry) * 1.0001f);
    }
    check(!strip.failures() && !strip.nonFinite());
    // A failing effect lets the input through; invalid samples never reach the engine.
    strip.prepare(48000, frames, 0, false);
    strip.process(in.data(), out.data(), frames, false, [](float**, float**) { return false; });
    for (unsigned i = 0; i < frames * 2; ++i) check(out[i] == in[i]);
    check(strip.failures() == 1);
    strip.process(in.data(), out.data(), frames, false, [&](float** src, float** dst) {
        for (int ch = 0; ch < 2; ++ch) for (unsigned f = 0; f < frames; ++f) dst[ch][f] = src[ch][f];
        dst[0][3] = std::numeric_limits<float>::quiet_NaN();
        dst[1][4] = std::numeric_limits<float>::infinity();
        return true;
    });
    check(out[6] == 0.f && out[9] == 0.f && out[8] == in[8] && strip.nonFinite() == 2);
    std::puts("Loader audio path: aligned bypass, fade, failure and invalid samples verified.");
}
