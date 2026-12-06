#pragma once
// Round-trip latency of a TimoxVasio insert, measured at the plug-in's own input and output:
// one impulse leaves on the track's send, the first sample above the threshold on the return dates
// it. The value is what the host must compensate. Runs on the audio thread, no allocation.
#include <atomic>
#include <cmath>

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
        if (!canMeasure || !sampleRate) { state_.store(State::Unavailable); return; }
        running_ = true; injected_ = false; elapsed_ = 0; timeout_ = sampleRate;   // one second
        state_.store(State::Running);
    }
    bool running() const noexcept { return running_; }

    // Audio thread, per chunk of interleaved stereo frames in host order, before the send is written:
    // while running, the send carries silence and one impulse.
    void prepare(float* send, int frames) noexcept {
        if (!running_) return;
        for (int i = 0; i < frames; ++i) send[2 * i] = send[2 * i + 1] = 0.f;
        if (!injected_ && frames > 0) { send[0] = send[1] = kImpulse; injected_ = true; }
    }
    // Then with what returned for the same frames (`returned` false when nothing came back).
    void scan(const float* back, bool returned, int frames) noexcept {
        if (!running_) return;
        if (returned) {
            for (int i = 0; i < frames; ++i) {
                if (std::fabs(back[2 * i]) > kThreshold || std::fabs(back[2 * i + 1]) > kThreshold) {
                    measured_.store(static_cast<long>(elapsed_ + i));
                    running_ = false;
                    state_.store(State::Done);
                    return;
                }
            }
        }
        elapsed_ += frames;
        if (elapsed_ > timeout_) { running_ = false; state_.store(State::TimedOut); }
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
    bool running_ = false, injected_ = false;
    long long elapsed_ = 0, timeout_ = 0;
};
}
