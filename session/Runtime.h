#pragma once
#include "../direct/Transport.h"
#include "../dsp/Modulation.h"

#include "../vst3/edition.h"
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
    bool matches(double sampleRate) const;   // false when a session runs at another rate
    void evaluate(const std::string& code);
    std::string status(const std::string* selected = nullptr) const;
#if SCFX_EMBEDDED_SC
    void setMacro(unsigned index,float value) noexcept;
    float macro(unsigned index) const noexcept;
#endif
    void setModulation(const Modulation& settings) noexcept;
    ModValues levels() const noexcept;
    void setMix(float normalized) noexcept;
    void process(float* const* input, float* const* output, int frames, Transport transport = {}) noexcept;

private:
    void launch(double rate,const std::string& code,bool router,bool chain=false);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
