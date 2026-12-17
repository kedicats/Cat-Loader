# Changelog

Selected milestones from the Android builds. Versions before 1.7 predate this repository.

## Unreleased

- Added two Lua examples and checks for ZIP import, startup, updates and shutdown.
- Collected dependency notices alongside build outputs and removed local source paths from compiler-generated file names.

## 1.7 Beta

- Added separate 8D and 6B targets for ARM64 and ARMv7, including the legacy 6B settings layout.
- Added a live log panel switch under **Cat Loader → Modloader Settings**.
- Updated the 8D HUD outline pass to distinguish more mesh parts and respect per-renderer property overrides.

## 1.5 Beta

- Adopted the Cat Loader name and retained bridge API 0.11.3.
- Added ARMv7 builds, followed by startup and performance fixes.
- Introduced experimental native HUD outline support in later 8c2 builds.

## 1.2.0–1.2.5 Beta

- Added in-game mod management and ZIP selection through Android Files.
- Integrated the Mods page with the game's settings menu and added icons, configuration editing and restore controls.
- Deferred changes made during a level until the player returns to the main menu.

## 1.1.0 Beta

- Updated loader logging and main menu credits for 8c2.
- Improved compatibility with existing mods and shared hook callbacks.
