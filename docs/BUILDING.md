# Building Cat Loader 1.7 Beta

Use an x86-64 Linux host with Python 3.12, GCC, binutils and the AddressSanitizer and UndefinedBehaviorSanitizer runtimes. Start at the repository root.

## Check the source

```sh
cd loader
python3 tools/embed_builtin.py
python3 test/run_tests.py
```

The embedded header is tracked. Regenerate it after editing [built-in Lua](../loader/loader/builtin). The [Android picker](../loader/loader/android) has a separate [DEX build tool](../loader/tools/build_picker.py). The regular build uses the checked-in header.

Host tests exercise the bridge, settings and mod lifecycle with fixtures. The [scene compatibility test](../loader/test/scene_bridge_test.c) checks scene creation, activation, object transfer and unloading. No APK is required for the default tests.

## Build Android libraries

Continue in `loader/`. For ARM64, install the host LLVM 19 runtime and `dpkg-deb`. The setup script downloads pinned compiler and header packages into `toolchain/`. For ARMv7, set `ANDROID_NDK_ROOT` to Android NDK r27d. The build downloads a pinned ShadowHook archive.

```sh
python3 tools/setup_toolchain.py
for game in 8D 6B
do
  python3 tools/build_arm64.py --game "$game" || exit 1
  python3 tools/audit_elf.py || exit 1
  python3 tools/build_armv7.py --game "$game" --ndk "${ANDROID_NDK_ROOT:?Set the NDK path}" || exit 1
  mkdir -p "out/$game/lib/arm64-v8a" "out/$game/lib/armeabi-v7a"
  cp out/libmodloader.so "out/$game/lib/arm64-v8a/"
  cp out/armeabi-v7a/libmodloader.so "out/$game/lib/armeabi-v7a/"
done
```

Each target now has its own `out/<game>/lib/` tree. Always pass the game explicitly. Copy the corresponding library into each matching ABI directory of a loader-enabled APK. Verify startup, the file picker, mod reloads and scene transitions on Android. Host tests cannot establish device performance or visual parity.

## Third-party notices

Keep the [Lua](../third_party/lua-5.5.0/LICENSE) and [miniz](../third_party/miniz/LICENSE) notices with binary distributions. For ARMv7 also include the notices in `out/armeabi-v7a/licenses/` for [ShadowHook v2.0.0](https://github.com/bytedance/android-inline-hook/tree/v2.0.0), xdl and lss.
