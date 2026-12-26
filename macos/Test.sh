#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
set -euo pipefail
[[ "${GITHUB_ACTIONS:-}" == true && "${RUNNER_ENVIRONMENT:-}" == github-hosted ]] || exit 1
build="$PWD/build-mac"
host="$build/products/KManCheck"
validator=$(find "$build" -type f -name validator -print -quit)
plugins=/Library/Audio/Plug-Ins
vst="VST3/OCULUS K-Man 2.vst3"
au="Components/OCULUS K-Man 2.component"
for relative in "$vst" "$au"; do
    test ! -e "$plugins/$relative"
    test ! -e "$HOME$plugins/$relative"
done
sudo installer -pkg "$build"/package/*.pkg -target /
for relative in "$vst" "$au"; do
    diff -r "$build/stage/$relative" "$plugins/$relative"
    codesign --verify --strict --all-architectures --verbose=2 "$plugins/$relative"
done
for attempt in {1..15}; do
    auval -a > "$build/components.txt"
    if grep -E 'aumu +OcK2 +Ocul' "$build/components.txt"; then break; fi
    sleep 2
done
lipo "$host" -verify_arch arm64 x86_64
for cpu in arm64 x86_64; do
    echo "Testing installed plug-ins as $cpu"
    mkdir "$build/$cpu"
    cd "$build/$cpu"
    arch "-$cpu" /usr/bin/auvaltool -v aumu OcK2 Ocul | tee auval.txt
    grep -q 'AU VALIDATION SUCCEEDED' auval.txt
    arch "-$cpu" "$validator" "$plugins/$vst" > validator.txt || { tail -100 validator.txt; exit 1; }
    tail -4 validator.txt
    grep -q '0 tests failed' validator.txt
    arch "-$cpu" "$host" "$plugins/$vst" | tee check.txt
    grep -qx PASS check.txt
    for hit in VST3-*.f32; do cmp "$hit" "AU-${hit#VST3-}"; done
    shasum -a 256 VST3-*.f32 AU-*.f32
done
python3 - "$build" <<'PY'
from array import array
from pathlib import Path
import sys
root = Path(sys.argv[1])
for path in sorted((root / "arm64").glob("VST3-*.f32")):
    left = array("f", path.read_bytes())
    right = array("f", (root / "x86_64" / path.name).read_bytes())
    assert len(left) == len(right)
    delta = max(abs(a-b) for a,b in zip(left, right))
    print(path.name, "arm64 vs x86_64 peak delta", delta)
    assert delta < 1e-7
PY
