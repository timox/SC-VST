#pragma once
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"
namespace timox::scfx {
#ifdef SCFX_DIRECT
static DECLARE_UID(ProcessorUid,0x1B7CD006,0x54FA4D42,0x9FE01798,0xB9FD6B20);
static DECLARE_UID(ControllerUid,0x34C62272,0x01A84F6C,0x92364320,0x2F516207);
#define SCFX_PLUGIN_NAME "Timox SC FX Direct"
#else
static DECLARE_UID(ProcessorUid,0x26172619,0xF5E84164,0xA13D8BF2,0xE312411B);
static DECLARE_UID(ControllerUid,0x8AB6B724,0x7B5142ED,0xBCE51219,0x9CC301FE);
#define SCFX_PLUGIN_NAME "TimoxVasio SC FX"
#endif
constexpr Steinberg::Vst::ParamID kWet=0;
}
