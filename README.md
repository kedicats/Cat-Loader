# Ultrakill Cat Loader

Private source repository maintained by **Mister Cat**. The current snapshot is **1.7 Beta**, with Lua API **0.11.3**.

| Android target | ARM64 | ARMv7 | Features |
| --- | --- | --- | --- |
| 8D | Build available | Build available | Online bridge and native HUD outline integration |
| 6B | Build available | Build available | Legacy settings layout. Online and the 8D HUD pass are disabled. |

## Development policy

External contributions are closed. Do not copy this code into another mod loader. See [LICENSE](LICENSE). Keep this repository private. Publish mod author documentation separately.

## Build and test

Use Linux with Python 3.12, GCC, Make and the Android NDK r27d. Run from the repository root.

```sh
cd loader
python3 tools/embed_builtin.py
python3 test/run_tests.py
python3 tools/setup_toolchain.py
python3 tools/build_arm64.py --game 8D
python3 tools/build_armv7.py --game 8D --ndk "$ANDROID_NDK_ROOT"
```

For 6B use `--game 6B` on both build commands. Copy each target's outputs before switching versions. The builds reuse the same paths.

| Output | APK destination |
| --- | --- |
| `out/libmodloader.so` | `lib/arm64-v8a/libmodloader.so` |
| `out/armeabi-v7a/libmodloader.so` | `lib/armeabi-v7a/libmodloader.so` |

Host tests exercise the bridge and simulated game objects. Test both ABIs on Android before releasing. APKs, signing keys, the standalone Online mod and device logs are excluded.

## Source layout

- [Native runtime](loader/loader/src) contains the bridge, hooks and mod lifecycle.
- [Built-in Lua](loader/loader/builtin) contains the UI, console and render integration. Regenerate embedded data after edits.
- [Android picker](loader/loader/android) contains the Java source for the embedded file picker.
- [Tests](loader/test) contain native and Lua fixtures.

## Third-party materials

[Lua](third_party/lua-5.5.0/LICENSE) and [miniz](third_party/miniz/LICENSE) retain their licenses. The ARMv7 build retrieves [ShadowHook v2.0.0](https://github.com/bytedance/android-inline-hook/tree/v2.0.0). Retain applicable notices in binary distributions. [KindLevelLoader](loader/test/fixtures/KindLevelLoader) is a separate compatibility test fixture and is excluded from the proprietary license. This is an independent fan project.
