#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
set -euo pipefail
build="$PWD/build-mac"
stage="$build/stage"
out="$build/package"
version=$(cat "$build/version.txt")
name="OCULUS-K-Man-2-$version-macOS-Universal.pkg"
vst="VST3/OCULUS K-Man 2.vst3"
au="Components/OCULUS K-Man 2.component"
mkdir "$stage" "$out"

for kind in vst3 au; do
    if [[ $kind == vst3 ]]; then relative="$vst"; module=KManVST
    else relative="$au"; module=KManAU; fi
    bundle="$stage/$relative"
    docs="$bundle/Contents/Resources"
    mkdir -p "$bundle/Contents/MacOS" "$docs"
    binary="$bundle/Contents/MacOS/OCULUS K-Man 2"
    cp "$build/products/$module" "$binary"
    lipo -info "$binary"
    lipo "$binary" -verify_arch arm64 x86_64
    python3 macos/Bundle.py "$bundle/Contents/Info.plist" "$version" "$kind"
    plutil -lint "$bundle/Contents/Info.plist"
    cp "$build/editor.html" "$docs/"
    cp LICENSE "$docs/AGPL-3.0.txt"
    cp source/plugin/LICENSE-SDK.txt "$docs/VST3-LICENSE.txt"
    cp external/json/LICENSE.MIT "$docs/json-LICENSE.MIT"
    cp THIRD_PARTY_NOTICES.txt "$docs/"
    if [[ $kind == au ]]; then
        cp build-apple-sdk/LICENSE.txt "$docs/AudioUnitSDK-LICENSE.txt"
    else
        codesign --force --sign - --timestamp=none "$bundle"
        tool=$(find "$build" -type f -name moduleinfotool -print -quit)
        "$tool" -create -version "$version" -path "$bundle" -output "$docs/moduleinfo.json"
        grep -qi C3C7152288D341E2B49F243298A4E488 "$docs/moduleinfo.json"
        grep -qi 23187B2027044EAEAE3B048A9CBDE184 "$docs/moduleinfo.json"
    fi
    cat > "$docs/TEST-BUILD.txt" <<EOF
OCULUS K-Man 2 $version for macOS. Local testing only.
Ad-hoc plug-in signature. Unsigned installer. No Developer ID or Apple notarization.
Distributed under GNU AGPL v3 without warranty.
VST is a trademark of Steinberg Media Technologies GmbH.
Source and build instructions
https://github.com/DudeMitDinge/OCULUS-K-Man-2/tree/$(git rev-parse HEAD)
EOF
    codesign --force --sign - --timestamp=none "$bundle"
    codesign --verify --strict --all-architectures --verbose=2 "$bundle"
done

components="$build/components.plist"
pkgbuild --analyze --root "$stage" "$components"
for i in 0 1; do
    plutil -replace "$i.BundleIsRelocatable" -bool NO "$components"
done
pkgbuild --identifier de.oculus-music.kman2.test.pkg --version "$version" \
    --root "$stage" --component-plist "$components" --ownership recommended \
    --install-location /Library/Audio/Plug-Ins "$out/$name"
pkgutil --expand-full "$out/$name" "$build/expanded"
diff -r "$stage" "$build/expanded/Payload"
pkgutil --payload-files "$out/$name"
cd "$out"
shasum -a 256 "$name" | tee SHA256SUMS.txt
shasum -a 256 -c SHA256SUMS.txt
