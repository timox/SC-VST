#include "processor.h"
#include "controller.h"
#include "public.sdk/source/main/pluginfactory_constexpr.h"
#ifndef SCFX_VERSION
#define SCFX_VERSION "1.0.0"
#endif
using namespace timox::scfx;
BEGIN_FACTORY_DEF("TimoxVasio","https://github.com/timox/SC-VST","",2)
DEF_CLASS(ProcessorUid,Steinberg::PClassInfo::kManyInstances,kVstAudioEffectClass,
          SCFX_PLUGIN_NAME,0,"Fx|Tools",SCFX_VERSION,kVstVersionString,Processor::create,nullptr)
DEF_CLASS(ControllerUid,Steinberg::PClassInfo::kManyInstances,kVstComponentControllerClass,
          SCFX_PLUGIN_NAME " Controller",0,"",SCFX_VERSION,kVstVersionString,Controller::create,nullptr)
END_FACTORY
