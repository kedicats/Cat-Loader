# Cat Loader architecture

| Component | Responsibility |
| --- | --- |
| [Android entry point](../loader/loader/src/modloader.c) | Waits for IL2CPP, resolves engine functions and installs update hooks. |
| [Main thread](../loader/loader/src/beta1_init.inc) | Starts Lua on the first update, registers the bridge and dispatches callbacks. A lock prevents overlapping ticks. |
| [Script lifecycle](../loader/loader/src/beta1_mods.inc) | Loads each script into its own environment, tracks callback ownership and releases references on unload. |
| [Mod manager](../loader/loader/src/mod_manager.inc) | Validates archives, manages files and exposes operations to the [settings UI](../loader/loader/builtin/mod_manager.lua). |
| [Scene bridge](../scenebridge.inc) | Checks engine capabilities and exposes scene operations to Lua. |

The loader embeds its [built-in scripts](../loader/loader/builtin) and [Android file picker](../loader/loader/android/ModsPicker.java) in the native library. User scripts stay on disk. A worker stages ZIP imports. The main thread activates mods and applies deferred changes when the game returns to the main menu.

All mods share one Lua state and the game's permissions. Script environments separate callback names but provide no security sandbox. Check the target build and available game classes before calling version-specific APIs.
