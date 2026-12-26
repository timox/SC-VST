#pragma once
#include <cmath>

namespace timox::scfx {
// Control buses 16..18 follow the 16 automation slots. Zero BPM means unavailable.
struct Transport {
    double bpm = 0, beats = 0;
    bool positioned = false;

    void write(float* bus, int offset, double sampleRate) const noexcept {
        const bool valid = std::isfinite(bpm) && bpm >= 1 && bpm <= 1000;
        bus[0] = valid ? static_cast<float>(bpm) : 0.f;
        bus[1] = bus[2] = 0.f;
        if (valid && positioned && std::isfinite(beats)) {
            const double cycles = (beats + offset * bpm / (60 * sampleRate)) / 4;
            bus[1] = static_cast<float>(cycles - std::floor(cycles));
            bus[2] = 1.f;
        }
    }
};
}
