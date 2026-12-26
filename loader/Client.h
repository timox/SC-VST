#pragma once
// The loader as a TimoxVasio client: two inputs, two outputs, through the SDK shared memory.
// Nothing polls: the worker sleeps until the engine signals a block, a format change or its arrival.
#include "audio_transport.h"
#include <avrt.h>
#include <xmmintrin.h>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace timox::loader {
struct Format {
    unsigned rate = 0, frames = 0;
    bool operator==(const Format& o) const { return rate == o.rate && frames == o.frames; }
};
enum class State { Stopped, Waiting, Preparing, Running, Refused };

class Client {
public:
    using Prepare = std::function<bool(Format)>;                             // interface thread, audio stopped
    using Process = std::function<void(const float*, float*, unsigned)>;     // audio thread, stereo interleaved
    // `notify` runs on the worker after each change of state; it must only wake the interface thread,
    // which answers by calling service().
    explicit Client(std::function<void()> notify, std::uint32_t driver = 1)
        : notify_(std::move(notify)),
          mapping_(AudioClientMapping::CreateClient(driver, GetCurrentProcessId(), 48000, 256)) {
        if (!mapping_) throw std::runtime_error("TimoxVasio transport unavailable");
        mapping_->PublishClientRequestedFormat(48000, 256);
        mapping_->PublishClientState(AudioClientMapping::ClientState::Initialized);
    }
    ~Client() {
        stop();
        mapping_->PublishClientState(AudioClientMapping::ClientState::Detached);
    }
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    void start(Prepare prepare, Process process) {
        stop();
        prepare_ = std::move(prepare);
        process_ = std::move(process);
        stopping_ = false;
        worker_ = std::thread([this] { run(); });
    }
    // Interface thread. The client keeps its place in TimoxVasio; only its buffers are released.
    void stop() {
        if (!worker_.joinable()) return;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        answered_.notify_all();
        mapping_->SignalClient();
        worker_.join();
        state_ = State::Stopped;
    }
    // Interface thread: prepares the effect when the worker is waiting for it.
    void service() {
        Format wanted;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (request_ != Request::Pending) return;
            wanted = format_;
        }
        const bool ready = prepare_(wanted);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            request_ = ready ? Request::Accepted : Request::Refused;
        }
        answered_.notify_all();
    }

    State state() const { return state_; }
    Format format() const { std::lock_guard<std::mutex> lock(mutex_); return format_; }
    // Increases each time a running engine takes this client: its names must be published again.
    unsigned attachments() const { return attachments_; }
    std::uint64_t processStart() const { return mapping_->ProcessCreationTime(); }
    std::uint64_t blocks() const { return blocks_; }
    // Blocks between a sound entering the loader and the engine taking it back: 1 when on time.
    // The engine keeps one more block each time a block is returned late.
    unsigned delayBlocks() const { return delay_; }
    // Highest share of a block spent processing since the previous call (1 = the whole block).
    double takePeakLoad() {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        const auto f = format();
        const auto ticks = peak_.exchange(0);
        return f.rate && f.frames ? double(ticks) / double(frequency.QuadPart) * f.rate / f.frames : 0.;
    }

private:
    enum class Request { None, Pending, Accepted, Refused };
    std::function<void()> notify_;
    std::unique_ptr<AudioClientMapping> mapping_;
    Prepare prepare_;
    Process process_;
    std::thread worker_;
    mutable std::mutex mutex_;
    std::condition_variable answered_;
    Request request_ = Request::None;
    Format format_;
    std::atomic<bool> stopping_{false};
    std::atomic<State> state_{State::Stopped};
    std::atomic<unsigned> attachments_{0}, delay_{0};
    std::atomic<std::uint64_t> blocks_{0};
    std::atomic<LONGLONG> peak_{0};

    void enter(State s) {
        if (state_.exchange(s) != s) notify_();
    }
    Format engineFormat() const { return {mapping_->SampleRate(), mapping_->BlockFrames()}; }

    void run() {
        DWORD task = 0;
        const HANDLE pro = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task);
        const bool critical = pro && AvSetMmThreadPriority(pro, AVRT_PRIORITY_CRITICAL);
        if (!critical) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        mapping_->ReportWorkerPriority(critical, !critical);
        _mm_setcsr(_mm_getcsr() | 0x8040);           // denormals are zero: silence must stay cheap
        while (!stopping_) {
            if (!mapping_->EngineAttached()) {
                enter(State::Waiting);
                while (!stopping_ && !mapping_->EngineAttached()) mapping_->WaitForClientSignal(INFINITE);
                if (stopping_) break;
            }
            if (state_ == State::Waiting || state_ == State::Stopped) ++attachments_;
            generation();
        }
        if (pro) AvRevertMmThreadCharacteristics(pro);
    }

    bool prepare(Format wanted) {
        std::unique_lock<std::mutex> lock(mutex_);
        format_ = wanted;
        request_ = Request::Pending;
        state_ = State::Preparing;
        lock.unlock();
        notify_();
        lock.lock();
        answered_.wait(lock, [this] { return stopping_ || request_ != Request::Pending; });
        const bool accepted = request_ == Request::Accepted;
        request_ = Request::None;
        return accepted && !stopping_;
    }

    // One set of buffers, from the engine's format to a format change, a stop or the engine leaving.
    void generation() {
        const auto format = engineFormat();
        if (format.rate < 8000 || format.frames < 16 || format.frames > 8192 || !prepare(format)) {
            if (stopping_) return;
            enter(State::Refused);
            while (!stopping_ && mapping_->EngineAttached() && engineFormat() == format)
                mapping_->WaitForClientSignal(INFINITE);
            return;
        }
        AudioClientMapping::ChannelMask stereo{};
        stereo[0] = 3;
        mapping_->PublishClientRequestedFormat(format.rate, format.frames);
        if (!mapping_->SetActiveChannels(stereo, stereo)) {
            enter(State::Refused);
            mapping_->WaitForClientSignal(INFINITE);
            return;
        }
        mapping_->PublishClientState(AudioClientMapping::ClientState::BuffersReady);
        const auto usable = [&] { return !stopping_ && mapping_->EngineAttached() && engineFormat() == format; };
        while (usable() && !mapping_->AudioGenerationAcknowledged()) mapping_->WaitForClientSignal(INFINITE);
        if (usable()) exchange(format, usable);
        mapping_->PublishClientState(AudioClientMapping::ClientState::Stopped);
        mapping_->RetireAudioGeneration();
    }

    template <class Usable>
    void exchange(Format format, Usable&& usable) {
        const auto frames = format.frames;
        std::vector<float> input(frames * 2), output(frames * 2);
        // Blocks queued while the effect was being prepared would only add a permanent delay.
        while (mapping_->ClientInputAvailable() >= frames) mapping_->ReadClientInput(input.data(), frames);
        mapping_->PublishClientState(AudioClientMapping::ClientState::Running);
        enter(State::Running);
        while (usable()) {
            if (!mapping_->WaitForClientSignal(2000)) {
                // The sound stopped: engine paused, closed or crashed, which look the same from here.
                // Its next signal may come from another engine, so start again with new buffers.
                enter(State::Waiting);
                if (!stopping_) mapping_->WaitForClientSignal(INFINITE);
                return;
            }
            while (usable() && mapping_->ClientInputAvailable() >= frames) {
                LARGE_INTEGER begin, end;
                QueryPerformanceCounter(&begin);
                mapping_->ReadClientInput(input.data(), frames);
                process_(input.data(), output.data(), frames);
                const bool written = mapping_->WriteClientOutput(output.data(), frames);
                mapping_->PublishClientExchange(written ? frames : 0);
                QueryPerformanceCounter(&end);
                delay_ = mapping_->ClientOutputAvailable() / frames;
                const auto ticks = end.QuadPart - begin.QuadPart;
                if (ticks > peak_) peak_ = ticks;
                ++blocks_;
            }
        }
    }
};
}
