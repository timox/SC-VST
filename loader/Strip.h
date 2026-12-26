#pragma once
// Audio path of the loader around one stereo effect: deinterleave, compensated bypass, protection
// against non-finite samples. No Windows or VST3 dependency, so it is unit-tested on any platform.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace timox::loader {
class Strip {
public:
    // Call while the audio is stopped. `latency` is the delay declared by the effect.
    void prepare(unsigned rate, unsigned frames, unsigned latency, bool bypassed) {
        for (int ch = 0; ch < 2; ++ch) {
            input_[ch].assign(frames, 0.f);
            wet_[ch].assign(frames, 0.f);
            history_[ch].assign(latency, 0.f);
        }
        failures_ = nonFinite_ = 0;
        position_ = 0;
        mix_ = bypassed ? 1.f : 0.f;
        step_ = 1.f / std::max(1.f, 0.01f * static_cast<float>(rate));   // 10 ms fade
    }
    // `effect(float** in, float** out)` returns false when it could not process the block: the
    // aligned input is heard instead. It keeps running while bypassed, so its state stays current.
    template <class Effect>
    void process(const float* in, float* out, unsigned frames, bool bypassed, Effect&& effect) {
        frames = std::min<unsigned>(frames, static_cast<unsigned>(input_[0].size()));
        for (unsigned f = 0; f < frames; ++f) {
            input_[0][f] = in[2 * f];
            input_[1][f] = in[2 * f + 1];
        }
        float* source[2] = {input_[0].data(), input_[1].data()};
        float* target[2] = {wet_[0].data(), wet_[1].data()};
        const bool processed = effect(source, target);
        if (!processed) failures_.fetch_add(1, std::memory_order_relaxed);
        const float goal = bypassed ? 1.f : 0.f;
        const auto size = static_cast<unsigned>(history_[0].size());
        for (unsigned f = 0; f < frames; ++f) {
            mix_ += std::clamp(goal - mix_, -step_, step_);
            for (int ch = 0; ch < 2; ++ch) {
                float dry = in[2 * f + ch];          // the effect may have changed its input buffers
                if (size) std::swap(dry, history_[ch][position_]);
                float wet = processed ? wet_[ch][f] : dry;
                if (!std::isfinite(wet)) {
                    wet = 0.f;
                    nonFinite_.fetch_add(1, std::memory_order_relaxed);
                }
                out[2 * f + ch] = mix_ == 0.f ? wet : mix_ == 1.f ? dry : wet + (dry - wet) * mix_;
            }
            if (size && ++position_ == size) position_ = 0;
        }
    }
    std::uint64_t failures() const { return failures_.load(std::memory_order_relaxed); }
    std::uint64_t nonFinite() const { return nonFinite_.load(std::memory_order_relaxed); }

private:
    std::vector<float> input_[2], wet_[2], history_[2];
    unsigned position_ = 0;
    float mix_ = 0.f, step_ = 1.f;
    std::atomic<std::uint64_t> failures_{0}, nonFinite_{0};
};
}
