# Ultrakill Cat Loader

**1.7 Beta** · Android · Lua 5.5 · IL2CPP API 0.11.3

Cat Loader lets you install Lua mods from a ZIP, change their settings and manage them inside ULTRAKILL on Android. **Mister Cat** maintains the project.

[Lua API overview](docs/MODDING.md) · [Build the loader](docs/BUILDING.md) · [Community Discord](https://example.invalid/local)

Cat Loader started with Lua scripts installed by hand. Players can now manage mods in the game, and authors can use the same bridge for custom scenes and multiplayer. Our [Discord community](https://example.invalid/local) has around 1,600 members who share mods, test builds and report issues.

Two independent projects using Cat Loader are now in beta. **Online Multiplayer** supports rooms of up to six players on 8D. **KindLevelLoader** loads custom levels from `.ukmap` packages. Both are distributed separately.

[Changelog](CHANGELOG.md) · [Architecture](docs/ARCHITECTURE.md) · [Lua examples](docs/MODDING.md#examples)

## Choose your build

Match the loader to the **game version** and the **game process architecture**. A 64-bit phone can run a 32-bit game.

| Game | 64-bit library | 32-bit library | What changes |
| --- | --- | --- | --- |
| **8D** | `arm64-v8a` | `armeabi-v7a` | Native HUD outline integration |
| **6B** | `arm64-v8a` | `armeabi-v7a` | Legacy settings layout and game-specific rendering path |

Both builds expose the same Lua API version. A mod that relies on specific game classes, scenes or shaders may still need a separate version for each game.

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

AI tools assisted with implementation, debugging and documentation. Community playtests helped identify issues on Android devices.

This independent fan project is maintained by Mister Cat. External contributions are closed. The [proprietary license](LICENSE) prohibits using protected project material to create another mod loader. Independent Lua mods are welcome. [Third-party notices](docs/BUILDING.md#third-party-notices) apply separately.
