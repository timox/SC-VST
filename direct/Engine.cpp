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
#include <iomanip>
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

Engine::Engine(double rate, const std::filesystem::path& definition, const std::filesystem::path& plugins,const MacroRanges& bounds) : sampleRate(rate), ranges(bounds) {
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
    units=graph->mNumUnits;
    Group_AddTail(world->mTopGroup, &graph->mNode);
}

void Engine::process(float* const* input, float* const* output, int frames, float wet,const std::array<float,kMacroCount>& macros, Transport transport, ModExchange& exchange) noexcept {
    const auto start=std::chrono::steady_clock::now();
    exchange.read(revision,settings);
    BusValues external{};
    unsigned seen=0;
    for(auto number:settings.bus) {
        if(number && !(seen&(1u<<number))) {
            inputBus.read(number,external[number]);
            seen|=1u<<number;
        }
    }
    ModValues base{};
    base[0]=wet;
    std::copy(macros.begin(),macros.end(),base.begin()+1);
    for (int i = 0; i < frames; ++i) {
        // Preserve the timestamp of the first sample even across short host calls.
        if (position == 0) transport.write(world->mControlBus + kMacroCount, i, sampleRate);
        const float mix=wetActive ? wetFrom+(wetTo-wetFrom)*(position+1)/latency : wet;
        for (int ch = 0; ch < 2; ++ch) {
            const float sample = input && input[ch] ? input[ch][i] : 0.f;
            const float delayed = dry[ch][position];
            if (output[ch]) output[ch][i] = delayed + mix * (rendered[ch][position] - delayed);
            dry[ch][position] = sample;
        }
        if (++position < latency) continue;
        position = 0;
        for (int ch = 0; ch < 2; ++ch) {
            std::copy_n(dry[ch].data(), latency, world->mAudioBus + (2 + ch) * latency);
            world->mAudioBusTouched[2 + ch] = world->mBufCounter;
        }
        const auto values=modulator.process(settings,dry,sampleRate,world->mControlBus+kMacroCount,base,&external);
        wetFrom=wetActive?wetTo:wet;
        wetTo=values[0];
        wetActive=settings.routes[0].source!=Off;
        for (size_t n=0;n<ranges.size();++n) {
            const double t=values[n+1];
            world->mControlBus[n]=static_cast<float>((1.-t)*ranges[n][0]+t*ranges[n][1]);
        }
        exchange.display(values);
        World_Run(world.get());
        for (int ch = 0; ch < 2; ++ch) {
            if (world->mAudioBusTouched[ch] == world->mBufCounter)
                std::copy_n(world->mAudioBus + ch * latency, latency, rendered[ch].data());
            else rendered[ch].fill(0.f);
        }
        ++world->mBufCounter;
    }
    const auto end=std::chrono::steady_clock::now();
    elapsed+=std::chrono::duration<double>(end-start).count();
    measuredFrames+=static_cast<unsigned>(frames);
    if (measuredFrames>=sampleRate/4) {
        cpu.store(static_cast<float>(100.*elapsed*sampleRate/measuredFrames),std::memory_order_relaxed);
        lastReportMs.store(std::chrono::duration_cast<std::chrono::milliseconds>(end.time_since_epoch()).count());
        measuredFrames=0;
        elapsed=0.;
    }
}
std::string Engine::meter() const {
    const auto now=std::chrono::steady_clock::now().time_since_epoch();
    const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(now).count()-lastReportMs.load();
    std::ostringstream line;
    line<<"CPU DSP  ";
    if (age<1500 && cpu.load()>=0) line<<std::fixed<<std::setprecision(2)<<cpu.load()<<" %";
    else line<<"—";
    line<<"     /     "<<units<<" UGens";
    return line.str();
}
}
