#pragma once

#include <memory>
#include <string>

namespace timox::scfx {
class Runtime final {
public:
    Runtime();
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    void start(double sampleRate, const std::string& code);
    void startChain(double rate,const std::string& code);
    void startRouting(double sampleRate);
    void selectRoutes(const std::string& selection);
    std::string ports() const;
    void stop();
    void evaluate(const std::string& code);
    std::string status() const;
#ifndef SCFX_DIRECT
    // Name under which this instance presents its ports in TimoxVasio (host and track name).
    void setLabel(const std::string& label);
    // Round trip through whatever is wired to the track's send and return, in frames.
    void measureLatency();
    long takeLatency();   // new measurement once, or -1
#endif
#ifdef SCFX_DIRECT
    void setMacro(unsigned index,float value) noexcept;
    float macro(unsigned index) const noexcept;
#endif
    void setMix(float normalized) noexcept;
    void process(float* const* input, float* const* output, int frames) noexcept;

private:
    void launch(double rate,const std::string& code,bool router,bool chain=false);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
