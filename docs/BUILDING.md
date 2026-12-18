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

| Target | ARM64 | ARMv7 | Notes |
| --- | --- | --- | --- |
| 8D | `arm64-v8a` | `armeabi-v7a` | Native HUD outline integration |
| 6B | `arm64-v8a` | `armeabi-v7a` | Legacy settings layout without the 8D HUD pass |

Both targets expose Lua bridge API 0.11.3. Game classes, scenes and shaders can differ. The library requires a compatible host that loads it at startup. Copying a library into an unmodified APK alone does not add that integration.

Continue in `loader/`. For ARM64, install the host LLVM 19 runtime and `dpkg-deb`. The setup script downloads pinned compiler and header packages into `toolchain/`. For ARMv7, set `ANDROID_NDK_ROOT` to Android NDK r27d. The build downloads a pinned ShadowHook archive.

```sh
python3 tools/setup_toolchain.py
for game in 8D 6B
do
  python3 tools/build_arm64.py --game "$game" || exit 1
  python3 tools/audit_elf.py || exit 1
  python3 tools/build_armv7.py --game "$game" --ndk "${ANDROID_NDK_ROOT:?Set the NDK path}" || exit 1
  mkdir -p "out/$game/lib/arm64-v8a" "out/$game/lib/armeabi-v7a" "out/$game/licenses"
  cp out/armeabi-v7a/licenses/*.txt "out/$game/licenses/"
  cp out/libmodloader.so "out/$game/lib/arm64-v8a/"
  cp out/armeabi-v7a/libmodloader.so "out/$game/lib/armeabi-v7a/"
done
```

Each target now has its own `out/<game>/lib/` tree. Always pass the game explicitly. Copy the corresponding library into each matching ABI directory of a loader-enabled APK. Verify startup, the file picker, mod reloads and scene transitions on Android. Host tests cannot establish device performance or visual parity.

## Third-party notices

Ship the generated `licenses/` directory with each binary package. The ARM64 build writes notices to `out/licenses/`. The ARMv7 build writes the combined set to `out/armeabi-v7a/licenses/`.

| Dependency | Terms and attribution |
| --- | --- |
| [Lua 5.5](../third_party/lua-5.5.0/LICENSE) | MIT, Lua.org and PUC-Rio |
| [miniz](../third_party/miniz/LICENSE) | MIT, RAD Game Tools, Valve Software, Rich Geldreich and Tenacious Software |
| [ShadowHook 2.0.0](https://github.com/bytedance/android-inline-hook/tree/v2.0.0) and xdl | MIT, ByteDance and HexHacking Team |
| ShadowHook headers | BSD-3-Clause for Google's lss and the University of California queue header. BSD-2-Clause for Niels Provos's tree header. |
