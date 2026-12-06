#pragma once
// TimoxVasio SC FX only: the track's TimoxVasio client. A relay process (scfx-relay.exe) represents
// the instance in TimoxVasio and applies the IN/OUT routes the plug-in requests; this side carries the
// audio through the shared transport. Direct does not use it.
#include <memory>
#include <string>

namespace timox::scfx {
class Bridge final {
public:
    Bridge();
    ~Bridge();
    Bridge(const Bridge&) = delete;
    Bridge& operator=(const Bridge&) = delete;

    void startRouting(double sampleRate);
    void startChain(double sampleRate);      // older projects: IN feeds OUT, the track is untouched
    void stop();
    // "<revision>\n<IN key>\n<OUT key>"; "-" keeps the track as source or destination.
    void selectRoutes(const std::string& selection);
    void refresh();                            // user asked: list the ports again, or retry after a failure
    std::string ports() const;
    std::string status() const;
    void setLabel(const std::string& label);   // host and track name shown in TimoxVasio
    void measureLatency();                     // round trip OUT -> ... -> IN, in frames
    long takeLatency();                        // new measurement once, or -1

    bool connected() const noexcept;           // relay up, transport acknowledged at the project rate
    // Audio thread. IN or OUT is external when a TimoxVasio port is selected or routed to the client,
    // and only while connected: otherwise both fall back to the track.
    bool inputExternal() const noexcept;
    bool outputExternal() const noexcept;
    void begin(int frames) noexcept;
    void receive(float* const* into, int frames) noexcept;      // IN; silence when nothing arrived
    void send(const float* const* from, int frames) noexcept;   // OUT
    void end() noexcept;

private:
    void launch(double rate, bool chain);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
