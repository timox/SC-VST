#pragma once
// Round-trip latency of a TimoxVasio insert, measured at the plug-in's own input and output:
// Recognize the transmitted 31-sample polarity sequence, including an inverted return.
#include <atomic>
#include <cstdint>

namespace timox::scfx {
class LatencyProbe {
public:
    enum class State : int { Idle, Running, Done, TimedOut, Unavailable };
    static constexpr float kImpulse = 0.5f;
    static constexpr float kThreshold = 0.05f;

    // Any thread: ask for a measurement at the next audio block.
    void request() noexcept { requested_.store(true); }

    // Audio thread, once per host block before any chunk. Needs both send and return wired.
    void begin(bool canMeasure, unsigned sampleRate) noexcept {
        if (!requested_.exchange(false)) return;
        running_ = false;
        measured_.store(-1);
        if (!canMeasure || !sampleRate) { state_.store(State::Unavailable); return; }
        running_ = true; sent_ = 0; positive_[0] = positive_[1] = negative_[0] = negative_[1] = 0; elapsed_ = 0; timeout_ = sampleRate;   // one second
        state_.store(State::Running);
    }
    bool running() const noexcept { return running_; }

    // Audio thread, per chunk of interleaved stereo frames in host order, before the send is written:
    // while running, the send carries silence and one impulse.
    void prepare(float* send, int frames) noexcept {
        if (!running_) return;
        for (int i = 0; i < frames; ++i) {
            float sample = 0.f;
            if (sent_ < length) {
                sample = ((pattern >> (length - 1 - sent_)) & 1u) ? kImpulse : -kImpulse;
                ++sent_;
            }
            send[2*i] = send[2*i+1] = sample;
        }
    }
    // Then with what returned for the same frames (`returned` false when nothing came back).
    void scan(const float* back, bool returned, int frames) noexcept {
        if (!running_) return;
        for (int i = 0; i < frames && elapsed_ + i < timeout_; ++i) {
            for (int ch = 0; ch < 2; ++ch) {
                const float v = returned ? back[2*i+ch] : 0.f;
                auto& pos = positive_[ch];
                auto& neg = negative_[ch];
                pos = ((pos << 1) | (v > kThreshold)) & mask;
                neg = ((neg << 1) | (v < -kThreshold)) & mask;
                if ((pos == pattern && neg == (mask ^ pattern)) ||
                    (neg == pattern && pos == (mask ^ pattern))) {
                    measured_.store(static_cast<long>(elapsed_ + i + 1 - length));
                    running_ = false;
                    state_.store(State::Done);
                    return;
                }
            }
        }
        elapsed_ += frames;
        if (elapsed_ >= timeout_) { running_ = false; state_.store(State::TimedOut); }
    }

    State state() const noexcept { return state_.load(); }
    long last() const noexcept { return last_.load(); }
    // Any thread: the new measurement in frames, once; -1 when there is none.
    long take() noexcept {
        const long value = measured_.exchange(-1);
        if (value >= 0) last_.store(value);
        return value;
    }

private:
    std::atomic<bool> requested_{false};
    std::atomic<State> state_{State::Idle};
    std::atomic<long> measured_{-1}, last_{-1};
    static constexpr int length = 31;
    static constexpr std::uint32_t pattern = 0x72b43e69u, mask = 0x7fffffffu;
    std::uint32_t positive_[2]{}, negative_[2]{};
    int sent_ = 0;
    bool running_ = false;
    long long elapsed_ = 0, timeout_ = 0;
};
}
