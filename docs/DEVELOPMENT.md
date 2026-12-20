# Source layout

[Native code](../loader/src) handles startup, the IL2CPP bridge and script lifetimes. The library embeds the [Lua scripts](../loader/builtin) and [Android file picker](../loader/android). Scripts share one Lua state and the host process's permissions. Separate script environments do not provide a security sandbox.

Run the host checks from the repository root on Linux with Python 3, GCC, binutils, ASan and UBSan.

```sh
python3 tools/embed_builtin.py
python3 test/run_tests.py
```

Regenerate the embedded header after changing built-in Lua. The [picker](../tools/build_picker.py) has its own build script. Host tests use fixtures and cannot verify Android rendering.

AI tools assisted with coding, debugging and documentation.
