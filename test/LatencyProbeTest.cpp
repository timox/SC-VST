// TimoxVasio SC FX only (Direct does not use TimoxVasio): the probe against simulated inserts.
#include "../session/LatencyProbe.h"
#include <algorithm>
#include <cstdio>
#include <deque>
#include <vector>

using timox::scfx::LatencyProbe;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

struct Result { long frames; LatencyProbe::State state; };

// Host blocks processed in chunks of 256 like Runtime::process, through an insert that delays by
// `delay` frames and scales by `gain`. The track carries a steady signal the probe must mute.
static Result run(int block, int delay, float gain, bool canMeasure = true, bool returns = true, int blocks = 400, float existing = 0.f) {
    LatencyProbe probe;
    std::deque<float> line(static_cast<size_t>(delay) * 2, existing);
    probe.request();
    for (int b = 0; b < blocks; ++b) {
        probe.begin(canMeasure, 48000);
        for (int pos = 0; pos < block;) {
            const int n = std::min(block - pos, 256);
            std::vector<float> send(n * 2, 0.3f), back(n * 2, 0.f);
            probe.prepare(send.data(), n);
            for (float v : send) line.push_back(v * gain);
            for (auto& v : back) { v = line.front(); line.pop_front(); }
            probe.scan(back.data(), returns, n);
            pos += n;
        }
        if (probe.state() != LatencyProbe::State::Running && b > 0) break;
    }
    return {probe.take(), probe.state()};
}

int main() {
    for (int block : {64, 256, 512, 1000}) {
        for (int delay : {0, 1, 255, 256, 257, 1536, 4800}) {
            const auto r = run(block, delay, 1.f);
            CHECK(r.state == LatencyProbe::State::Done && r.frames == delay);
            if (r.frames != delay) std::fprintf(stderr, "  block %d delay %d -> %ld\n", block, delay, r.frames);
        }
    }
    // An insert that attenuates by 12 dB is still found; one that kills the impulse times out.
    CHECK(run(512, 1536, 0.25f).frames == 1536);
    CHECK(run(512, 100, 0.05f).state == LatencyProbe::State::TimedOut);
    CHECK(run(7, 42, -0.5f, true, true, 400, 0.3f).frames == 42);
    CHECK(run(64, 80000, 0.f, true, true, 1000, 0.3f).frames == -1);
    // No return within one second: timed out, nothing reported.
    auto r = run(512, 60000, 1.f);
    CHECK(r.state == LatencyProbe::State::TimedOut && r.frames == -1);
    r = run(512, 10, 1.f, true, false);
    CHECK(r.state == LatencyProbe::State::TimedOut);
    // Send or return not wired: refused at once, the track is left alone.
    r = run(512, 10, 1.f, false);
    CHECK(r.state == LatencyProbe::State::Unavailable && r.frames == -1);
    // While idle, the send is untouched; a result is taken once.
    LatencyProbe probe;
    std::vector<float> send(64, 0.3f);
    probe.prepare(send.data(), 4);
    CHECK(send[0] == 0.3f && probe.take() == -1 && probe.last() == -1);
    probe.request(); probe.begin(true, 48000);
    probe.prepare(send.data(), 32);
    CHECK(send[0] == LatencyProbe::kImpulse && send[62] == 0.f);
    probe.scan(send.data(), true, 32);
    CHECK(probe.take() == 0 && probe.take() == -1 && probe.last() == 0);
    if (!failures) std::puts("latency probe: all checks passed");
    return failures ? 1 : 0;
}
