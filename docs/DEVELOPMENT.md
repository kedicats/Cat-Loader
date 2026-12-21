# Source layout

[Native code](../loader/src) handles startup, the IL2CPP bridge and script lifetimes. The library embeds the [Lua scripts](../loader/builtin) and [Android file picker](../loader/android). Scripts share one Lua state and the host process's permissions. Separate script environments do not provide a security sandbox.

## Host checks

Run the host checks from the repository root on Linux with Python 3, GCC, binutils, ASan and UBSan.

```sh
python3 tools/embed_builtin.py
python3 test/run_tests.py
```

Regenerate the embedded header after changing built-in Lua. The [picker](../tools/build_picker.py) has its own build script. Host tests use fixtures and cannot verify Android rendering.

## Android builds

Use x86-64 Linux, Python 3.12, GCC and binutils. Run commands from the repository root. Both targets use Android API 24. Choose `8D`, `8c2` or `6B` with `--game`. Each build replaces the previous output for its architecture.

**ARM64** requires `dpkg-deb` and the LLVM 19 runtime (`libLLVM19`). The setup script downloads pinned tools and headers into `toolchain/`. Run it once per checkout.

```sh
python3 tools/setup_toolchain.py
python3 tools/build_arm64.py --game 8D
python3 tools/audit_elf.py
```

**ARMv7** uses Android NDK r27d. Set `ANDROID_NDK_ROOT` to the NDK directory. The script downloads the pinned ShadowHook source on first use.

```sh
python3 tools/build_armv7.py --game 8D --ndk "${ANDROID_NDK_ROOT:?Set the NDK path}"
```

The libraries are `out/libmodloader.so` (ARM64) and `out/armeabi-v7a/libmodloader.so` (ARMv7).

## Sharing a build

Include the [license notices](../third_party/NOTICE.md) from the matching output directory. When offering downloads, provide the complete corresponding source alongside the binary, including build scripts, any local changes and required dependency sources. Recipients need access even if the repository is private. A tag alone does not provide that access.

AI tools assisted with coding, debugging and documentation.
