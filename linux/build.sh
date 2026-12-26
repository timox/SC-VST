#!/usr/bin/env bash
# Build from the repository root or another working directory.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
build=${SCFX_BUILD_DIR:-"$repo/build/linux"}
mkdir -p "$build"
cd "$build"
sdk="$PWD/vst3sdk"
sc="$PWD/supercollider"
jobs=${SCFX_JOBS:-4}
if [[ ! -d "$sdk" ]]; then
    git clone --depth 1 --branch v3.8.0_build_66 --recursive --shallow-submodules https://github.com/steinbergmedia/vst3sdk.git "$sdk"
fi
if [[ ! -d "$sc" ]]; then
    git clone --depth 1 --branch Version-3.14.1 https://github.com/supercollider/supercollider.git "$sc"
fi
git -C "$sc" submodule update --init --depth 1 external_libraries/{yaml-cpp,nova-simd,nova-tt,portaudio/portaudio_submodule}
cmake -G Ninja -S "$sc" -B engine -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_BUILD_TYPE=Release \
    -DAUDIOAPI=portaudio -DPA_USE_ALSA=OFF -DPA_USE_JACK=OFF -DSYSTEM_PORTAUDIO=OFF -DNO_LIBSNDFILE=ON -DSC_ABLETON_LINK=OFF \
    -DSC_QT=OFF -DSC_IDE=OFF -DSC_HIDAPI=OFF -DENABLE_TESTSUITE=OFF -DFFT_GREEN=ON \
    -DNOVA_SIMD=OFF -DSUPERNOVA=OFF -DNO_X11=ON -DSC_VIM=OFF -DSC_EL=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.10
mapfile -t units < <(ninja -C engine -t targets | sed -n 's/\.so: phony$//p')
cmake --build engine -j "$jobs" --target libscsynth "${units[@]}"
mkdir -p engine/scfx-plugins
cp engine/server/plugins/*.so engine/scfx-plugins/
cmake -G Ninja -S "$repo" -B plugins -DCMAKE_BUILD_TYPE=Release -DVST3_SDK_ROOT="$sdk" \
    -DSC_SOURCE_ROOT="$sc" -DSC_BUILD_ROOT="$PWD/engine"
cmake --build plugins -j "$jobs"
ctest --test-dir plugins --output-on-failure --timeout 120
echo "$PWD/plugins/VST3/Release/Timox SC FX Direct.vst3"
echo "$PWD/plugins/VST3/Release/Timox SC Analyzer.vst3"
echo "$PWD/plugins/VST3/Release/Timox SC Probe.vst3"
