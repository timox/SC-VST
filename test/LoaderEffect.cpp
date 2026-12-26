// Test effect for the loader: a gain with a declared delay and no window of its own.
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "base/source/fstreamer.h"
#include <atomic>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;
static const FUID kUid(0x5C10ADE2, 0x7E57EFFE, 0xC7000000, 0x00000001);
class TestEffect final : public SingleComponentEffect {
public:
    static FUnknown* create(void*) { return static_cast<IAudioProcessor*>(new TestEffect); }
    tresult PLUGIN_API initialize(FUnknown* context) override {
        if (const auto r = SingleComponentEffect::initialize(context); r != kResultOk) return r;
        addAudioInput(STR16("In"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Out"), SpeakerArr::kStereo);
        parameters.addParameter(STR16("Niveau"), STR16("%"), 0, 0.5, ParameterInfo::kCanAutomate, 0);
        parameters.addParameter(STR16("Retard long"), nullptr, 1, 0, 0, 1);
        return kResultOk;
    }
    tresult PLUGIN_API setParamNormalized(ParamID id, ParamValue v) override {
        const auto r = SingleComponentEffect::setParamNormalized(id, v);
        if (id == 1 && int(v + .5) != long_.exchange(int(v + .5)) && componentHandler) componentHandler->restartComponent(kLatencyChanged);
        return r;
    }
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* in, int32 ins, SpeakerArrangement* out, int32 outs) override {
        const bool stereo = ins == 1 && outs == 1 && in[0] == SpeakerArr::kStereo && out[0] == SpeakerArr::kStereo;
        return stereo ? SingleComponentEffect::setBusArrangements(in, ins, out, outs) : kResultFalse;
    }
    uint32 PLUGIN_API getLatencySamples() override { return long_ ? 96 : 32; }
    tresult PLUGIN_API setActive(TBool on) override {
        if (on) for (auto& d : delay_) d.assign(getLatencySamples(), 0.f);
        position_ = 0;
        return SingleComponentEffect::setActive(on);
    }
    tresult PLUGIN_API process(ProcessData& data) override {
        if (auto* changes = data.inputParameterChanges)
            for (int32 i = 0; i < changes->getParameterCount(); ++i) {
                auto* q = changes->getParameterData(i);
                int32 at; ParamValue v;
                if (q && q->getPointCount() > 0 && q->getParameterId() == 0 && q->getPoint(q->getPointCount() - 1, at, v) == kResultOk) heard_ = float(v);
            }
        // Hosts may call without audio, only to pass parameters.
        if (data.numInputs < 1 || data.numOutputs < 1 || !data.inputs || !data.outputs || delay_[0].empty()) return kResultOk;
        data.outputs[0].silenceFlags = 0;
        for (int32 f = 0; f < data.numSamples; ++f) {
            for (int ch = 0; ch < 2; ++ch) {
                std::swap(data.inputs[0].channelBuffers32[ch][f], delay_[ch][position_]);
                data.outputs[0].channelBuffers32[ch][f] = heard_ * data.inputs[0].channelBuffers32[ch][f];
            }
            position_ = (position_ + 1) % delay_[0].size();
        }
        return kResultOk;
    }
    // Like an effect whose processor is separate, only what the processing received is saved.
    tresult PLUGIN_API getState(IBStream* s) override { return IBStreamer(s, kLittleEndian).writeFloat(heard_) ? kResultOk : kResultFalse; }
    tresult PLUGIN_API setState(IBStream* s) override {
        float v;
        if (!IBStreamer(s, kLittleEndian).readFloat(v)) return kResultFalse;
        heard_ = v;
        return setParamNormalized(0, v);
    }
private:
    std::atomic<int> long_{0};
    float heard_ = .5f;
    std::vector<float> delay_[2];
    size_t position_ = 0;
};
BEGIN_FACTORY_DEF("Timox", "https://github.com/timox/SC-VST", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(kUid), PClassInfo::kManyInstances, kVstAudioEffectClass, "Loader Test Effect", 0, "Fx", "1.0.0", kVstVersionString, TestEffect::create)
END_FACTORY
