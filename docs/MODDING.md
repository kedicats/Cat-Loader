# Cat Loader Lua API

Cat Loader 1.7 Beta exposes Lua 5.5 and bridge API 0.11.3 on Android. Each mod has its own script environment. Mods share a Lua state and run with game permissions. Only install code you trust.

## Discovery and packaging

A ZIP should contain one top-level folder with a unique, short name. The loader looks for the following files directly inside it.

| File | Purpose |
| --- | --- |
| `main.lua` | Required entry point. Use a single mod folder per ZIP. |
| `mod.cfg` | Optional text settings, up to 64 KiB. Put one `key=value` pair per line. The editor saves the text. Your Lua code reads it. |
| `icon.png` | Optional PNG, at most 1024 × 1024 pixels and 5 MiB. The menu uses the built-in Filth icon as a fallback. |

Keep all three at the same level. Use a short, unique folder name. Avoid a second wrapper folder when exporting the ZIP.

## Examples

- [loader_info](../examples/loader_info/main.lua) prints the loader build, game target and API version when enabled.
- [session_timer](../examples/session_timer/main.lua) adds up update intervals and logs the total when disabled. It measures callback time, including updates while paused.

From the repository root, create a separate archive for each example.

```sh
cd examples
python3 -m zipfile -c loader_info.zip loader_info
python3 -m zipfile -c session_timer.zip session_timer
```

At the main menu, enable **Options → Cat Loader → Modloader Settings → Log Panel**. Import each ZIP through **Mods → Add Mod**. Check the startup line, wait a few seconds and disable **session_timer** to see its elapsed time.

## Lua callbacks

Define callbacks as global functions in `main.lua` so the loader can find them in your mod's environment.

| Callback | When to use it |
| --- | --- |
| `on_start()` | Read configuration and initialize resources after the script loads. |
| `on_update(dt)` | Run ongoing logic. The loader supplies elapsed seconds. Omit this function when the mod has no ongoing work. |
| `on_stop()` | Release owned objects and undo changes on unload or reload. Do not rely on it after an abrupt process exit. |

Use `MOD_NAME` for the folder name, `MOD_DIR` for its path and `log(message)` for diagnostics. Keep file reads and scene-wide searches out of per-frame callbacks.

## Check compatibility

- `il2cpp.loader_target` identifies the compiled loader target, either `8D` or `6B`. It does not detect a mismatched APK.
- `il2cpp.loader_version` identifies the loader build. `il2cpp.version` identifies the bridge API, currently `0.11.3`.
- `il2cpp.class(name)` returns a class or `nil` and an error. Check for missing classes before using them. A class can exist on both builds with different methods or fields.

Test a fresh install, configuration edit, disable, re-enable and scene change on every target you advertise. Include the tested game builds and loader version with your release.
