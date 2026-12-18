# Cat Loader

**1.7 Beta** · Android · ARM64 (64-bit) · ARMv7 (32-bit) · Lua 5.5

Cat Loader lets players install Lua mods from ZIP files, edit settings and manage mods in the game. It gives mod authors a Lua API for working with Unity and IL2CPP on Android.

[Lua API](docs/MODDING.md) · [Examples](docs/MODDING.md#examples) · [Build guide](docs/BUILDING.md) · [Architecture](docs/ARCHITECTURE.md) · [Changelog](CHANGELOG.md)

## Compatibility

Cat Loader is an independent fan project for unofficial Android ports of ULTRAKILL. It has no affiliation with the game's developers or publisher. This repository contains the loader source and development tools. It does not include the game, its assets or an APK.

The game must already be configured to load the native library. Choose the [build target](docs/BUILDING.md#build-android-libraries) that matches the game and its process architecture. A 64-bit phone can run a 32-bit process.

## Community

Cat Loader grew from manually installed Lua scripts into an in-game mod manager. Our Discord community has around 1,600 members. Players share mods, test builds on different phones and report compatibility issues.

## Manage mods in the game

Start with a copy of the game that already includes Cat Loader. Back up your saves and use ZIPs from authors you trust. Mods execute code inside the game.

1. Open **Options → Cat Loader → Mods → Add Mod**.
2. Select the mod ZIP in Android Files. Leave it compressed.
3. Open **Installed** and select the mod. Use **Config** for its settings or **Disable** to turn it off.

Changes queued during a level take effect when you return to the main menu. **Remove** moves the mod to **Removed**, where you can restore it. Permanent deletion also removes its settings.

## Troubleshooting

- **No file picker** — Put the ZIP in `ModLoader/inbox/`, open **Add Mod**, then select the ZIP and **Install** from the fallback list.
- **No settings** — Check that the mod provides a configuration file. The preferred filename is `mod.cfg`.
- **Mod failed to start** — Open **Options → Cat Loader → Modloader Settings → Log Panel**. It toggles immediately in the main menu or while paused. For reports, include the game version, architecture, mod version and relevant lines from `modloader.log`. Redact personal paths and network addresses.

## License and credits

Mister Cat maintains Cat Loader with help from community testers. AI tools assisted with coding, debugging and documentation.

External contributions are closed. The [proprietary license](LICENSE) prohibits using protected project material to create another mod loader. Independent Lua mods are welcome. [Third-party notices](docs/BUILDING.md#third-party-notices) apply separately.
