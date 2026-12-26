#!/usr/bin/env bash
# Package exactly the modules exercised by linux/build.sh. Release baseline is Debian 12.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
build=${SCFX_BUILD_DIR:-"$repo/build/linux"}
out=${1:-"$build/debs"}
version=${SCFX_DEB_VERSION:?set a unique Debian version for this build}
dpkg --validate-version "$version"
mkdir -p "$out"
out=$(realpath "$out")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for entry in 'probe:Probe' 'analyzer:Analyzer' 'fx-direct:FX Direct'; do
    pkg=timox-sc-${entry%:*}
    name="Timox SC ${entry#*:}"
    root="$tmp/$pkg"
    doc="$root/usr/share/doc/$pkg"
    mkdir -p "$root/DEBIAN" "$root/usr/lib/vst3" "$doc"
    cp -a "$build/plugins/VST3/Release/$name.vst3" "$root/usr/lib/vst3/"
    cp "$repo/LICENSE" "$doc/copyright"
    cp "$build/vst3sdk/LICENSE.txt" "$doc/Steinberg-SDK.txt"
    cp "$repo"/docs/{analyzer,probe,modulation}.md "$doc/"
    if [[ $pkg == timox-sc-fx-direct ]]; then
        cp "$repo"/docs/{linux,acid}.md "$repo/linux/Boost.txt" "$doc/"
        sc="$build/supercollider"
        cp "$sc/COPYING" "$doc/SuperCollider.txt"
        cp "$sc/external_libraries/nova-simd/COPYING" "$doc/nova-simd.txt"
        cp "$sc/external_libraries/portaudio/portaudio_submodule/LICENSE.txt" "$doc/PortAudio.txt"
        cp "$sc/external_libraries/TLSF-2.4.6/COPYING" "$doc/TLSF.txt"
    elif [[ $pkg == timox-sc-probe ]]; then
        install -Dm755 "$build/plugins/probe/Release/sc-probe" "$root/usr/bin/sc-probe"
    fi
    find "$root" -type d -exec chmod 755 {} +
    find "$root/usr" -type f ! -path '*/bin/sc-probe' -exec chmod 644 {} +
    cat > "$root/DEBIAN/control" <<CONTROL
Package: $pkg
Version: $version
Section: sound
Priority: optional
Architecture: amd64
Maintainer: Timox <timox@users.noreply.github.com>
Homepage: https://github.com/timox/SC-VST
Depends: libc6 (>= 2.36), libstdc++6 (>= 12), libgcc-s1, libx11-6, libcairo2
Description: $name - stereo VST3 audio effect
 Native X11 editor and inter-track control buses for the Timox SC suite.
CONTROL
    target="$out/${pkg}_${version}_amd64.deb"
    dpkg-deb --root-owner-group --build "$root" "$target"
    dpkg-deb -x "$target" "$tmp/check"
done
cd "$out"
sha256sum timox-sc-*_"$version"_amd64.deb >SHA256SUMS.txt
