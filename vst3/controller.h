#pragma once
#include "../dsp/Preset.h"
#ifdef SCFX_DIRECT
#include "../direct/MacroRanges.h"
#endif
#include "public.sdk/source/vst/vsteditcontroller.h"
namespace timox::scfx {
class Controller final : public Steinberg::Vst::EditController {
public:
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage*) override;
    Preset preset;
    std::string status;
#ifdef SCFX_DIRECT
    MacroNames macroNames{};
    void updateMacroNames();
    std::string macroTitle(unsigned i) const {
        return macroNames[i].empty()?"Macro "+std::to_string(i+1):macroNames[i];
    }
#else
    std::string portList, routeKeys[2]{"-","-"};
    void applyRoutes();
#endif
    static Steinberg::FUnknown* create(void*) {return static_cast<Steinberg::Vst::IEditController*>(new Controller);}
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream*) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString) override;
    Steinberg::tresult receiveText(const Steinberg::char8* text) override {status=text; return Steinberg::kResultOk;}
    void command(const char*);
};
}
