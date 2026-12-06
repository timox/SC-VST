#pragma once
#include "../dsp/Preset.h"
#ifdef SCFX_DIRECT
#include "../direct/MacroRanges.h"
#endif
#include "public.sdk/source/vst/vsteditcontroller.h"
#ifndef SCFX_DIRECT
#include "pluginterfaces/vst/ivstchannelcontextinfo.h"
#endif
namespace timox::scfx {
class Controller final : public Steinberg::Vst::EditController
#ifndef SCFX_DIRECT
    , public Steinberg::Vst::ChannelContext::IInfoListener
#endif
{
public:
#ifndef SCFX_DIRECT
    // The host's track name names this instance's ports in TimoxVasio.
    Steinberg::tresult PLUGIN_API setChannelContextInfos(Steinberg::Vst::IAttributeList* list) override;
    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* other) override;
    std::string label;
    void sendLabel();
    OBJ_METHODS(Controller, EditController)
    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::ChannelContext::IInfoListener)
    END_DEFINE_INTERFACES(EditController)
    REFCOUNT_METHODS(EditController)
#endif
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
