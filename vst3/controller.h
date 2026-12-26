#pragma once
#include "edition.h"
#include "../dsp/Preset.h"
#if SCFX_EMBEDDED_SC
#include "../direct/MacroRanges.h"
#endif
#include "public.sdk/source/vst/vsteditcontroller.h"
#if SCFX_ROUTING
#include "pluginterfaces/vst/ivstchannelcontextinfo.h"
#endif
namespace timox::scfx {
class Controller final : public Steinberg::Vst::EditController
#if SCFX_ROUTING
    , public Steinberg::Vst::ChannelContext::IInfoListener
#endif
{
public:
#if SCFX_ROUTING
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
    ModValues levels{};
    std::string status;
#if SCFX_EMBEDDED_SC
    MacroNames macroNames{};
    void updateMacroNames();
    std::string macroTitle(unsigned i) const {
        return macroNames[i].empty()?"Macro "+std::to_string(i+1):macroNames[i];
    }
#endif
#if SCFX_ROUTING
    std::string portList, routeKeys[2]{"-","-"};
    std::string bridgeStatus;   // TimoxVasio client state, shown under the IN/OUT selectors
    void applyRoutes();
#endif
    static Steinberg::FUnknown* create(void*) {return static_cast<Steinberg::Vst::IEditController*>(new Controller);}
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream*) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString) override;
#if SCFX_ROUTING
    Steinberg::tresult receiveText(const Steinberg::char8* text) override {bridgeStatus=text; return Steinberg::kResultOk;}
#else
    Steinberg::tresult receiveText(const Steinberg::char8* text) override {status=text; return Steinberg::kResultOk;}
#endif
    void command(const char*);
};
}
