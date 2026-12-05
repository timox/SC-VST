#include "Engine.h"
#include "SC_WorldOptions.h"
#include "SC_World.h"
#include "SC_Graph.h"
#include "SC_Prototypes.h"
#include "SC_GraphDef.h"
#include "sc_msg_iter.h"
#include "SC_Lib_Cintf.h"
#include "public.sdk/source/main/moduleinit.h"
#include <algorithm>
#include <mutex>
#include <stdexcept>

namespace timox::scfx {
namespace {
std::mutex worldLifecycle;
const Steinberg::ModuleTerminator unloadUGens([] { deinitialize_library(); });
}

void Engine::Cleanup::operator()(World* value) const noexcept {
    std::lock_guard<std::mutex> lock(worldLifecycle);
    World_Cleanup(value);
}

Engine::Engine(double rate, const std::filesystem::path& definition, const std::filesystem::path& plugins,const MacroRanges& bounds) : ranges(bounds) {
    const auto pluginPath = plugins.u8string();
    WorldOptions options;
    options.mRealTime = false;
    options.mLoadGraphDefs = 0;
    options.mRendezvous = false;
    options.mNumInputBusChannels = options.mNumOutputBusChannels = 2;
    options.mBufLength = latency;
    options.mUGensPluginPath = pluginPath.c_str();
    std::lock_guard<std::mutex> lock(worldLifecycle);
    world.reset(World_New(&options));
    if (!world) throw std::runtime_error("Cannot initialize embedded scsynth.");
    World_SetSampleRate(world.get(), rate);
    auto* def = GraphDef_Load(world.get(), definition, nullptr);
    if (!def) throw std::runtime_error("Cannot load compiled SynthDef.");
    GraphDef_Define(world.get(), def);
    World_Start(world.get());
    for (size_t i=0;i<ranges.size();++i) world->mControlBus[i]=ranges[i][0];
    sc_msg_iter args(0, "");
    Graph* graph = nullptr;
    if (Graph_New(world.get(), def, 1000, &args, &graph))
        throw std::runtime_error("Cannot create effect graph.");
    Group_AddTail(world->mTopGroup, &graph->mNode);
}

void Engine::process(float* const* input, float* const* output, int frames, float wet,const std::array<float,4>& macros) noexcept {
    for (size_t i=0;i<ranges.size();++i) {
        const double t=std::clamp(macros[i],0.f,1.f);
        world->mControlBus[i]=static_cast<float>((1.-t)*ranges[i][0]+t*ranges[i][1]);
    }
    for (int i = 0; i < frames; ++i) {
        for (int ch = 0; ch < 2; ++ch) {
            const float sample = input && input[ch] ? input[ch][i] : 0.f;
            const float delayed = dry[ch][position];
            if (output[ch]) output[ch][i] = delayed + wet * (rendered[ch][position] - delayed);
            dry[ch][position] = sample;
        }
        if (++position < latency) continue;
        position = 0;
        for (int ch = 0; ch < 2; ++ch) {
            std::copy_n(dry[ch].data(), latency, world->mAudioBus + (2 + ch) * latency);
            world->mAudioBusTouched[2 + ch] = world->mBufCounter;
        }
        World_Run(world.get());
        for (int ch = 0; ch < 2; ++ch) {
            if (world->mAudioBusTouched[ch] == world->mBufCounter)
                std::copy_n(world->mAudioBus + ch * latency, latency, rendered[ch].data());
            else rendered[ch].fill(0.f);
        }
        ++world->mBufCounter;
    }
}
}
