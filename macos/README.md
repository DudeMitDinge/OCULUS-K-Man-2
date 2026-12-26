# macOS universal test build

K-Man 2 1.0.2 for Apple silicon and Intel. The VST3 and AUv2 instrument each contain the full processor, controller, presets and offline WebKit editor. The AU does not load a VST3 from disk.

**Local test only.** The plug-ins are signed ad hoc. The installer is unsigned and has no Apple notarization. Gatekeeper may block it.

## Build on a Mac

Use Xcode, CMake 3.25+, Ninja and Python 3. From a clean checkout, run

```sh
git clone https://github.com/apple/AudioUnitSDK.git build-apple-sdk
git -C build-apple-sdk checkout --detach bd98b31feff57a15989fcfab4cd86dc63382b1ac
cmake -S . -B build-mac -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DKMAN2_SDK_ROOT=external/vst3sdk -DBUILD_TESTING=OFF \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
cmake --build build-mac --parallel 3 --target KManVST KManAU KManCheck moduleinfotool validator
bash macos/Package.sh
```

The installer and checksum are in `build-mac/package`. The installation test in `Test.sh` runs only on a disposable GitHub-hosted Mac.

## Files

- VST3 and Components under `/Library/Audio/Plug-Ins`
- Presets and retained WAV drag exports under `~/Library/Application Support/OCULUS/K-Man 2` in the host's user environment

Apple AudioUnitSDK is built from the pinned upstream revision. Its license is included in the AU bundle. Both formats use the system WebKit framework.
