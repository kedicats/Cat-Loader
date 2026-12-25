# Cat Loader

Cat Loader runs Lua 5.5 mods on Android through a native Unity IL2CPP bridge. It supports ARM64 and ARMv7.

The project started with Lua scripts installed by hand. Today, players can import a ZIP, edit a mod’s settings and switch mods on or off from the in-game menu. Changes made during play take effect on return to the main menu.

## Writing a mod

A mod starts with a `main.lua` file. This example logs the loader version and build target when the mod starts.

```lua
function on_start()
    log(("%s | %s"):format(il2cpp.loader_version, il2cpp.loader_target))
end
```

[Loader Info](examples/loader_info/main.lua) also reports the bridge API version. [Session Timer](examples/session_timer/main.lua) shows how to track elapsed time across updates and log it when the mod stops.

Scripts share the host app’s permissions. Only run mods you trust.

## Working on the loader

The [native bridge](loader/src/modloader.c) connects Lua to IL2CPP. The [built-in scripts](loader/builtin) handle the mod menu, console and other in-game features.

[Building and testing](docs/DEVELOPMENT.md) · [Changelog](docs/CHANGELOG.md)

## License

Copyright © 2026 Mister Cat. Cat Loader is licensed under the [GNU General Public License, version 3 only](LICENSE) (`GPL-3.0-only`). [Third-party components](third_party/NOTICE.md) retain their own licenses.

Additional attribution and origin-marking terms under GPLv3 Sections 7(b) and 7(c) apply to Cat Loader material copyrighted by Mister Cat. See [ATTRIBUTION.md](ATTRIBUTION.md).
