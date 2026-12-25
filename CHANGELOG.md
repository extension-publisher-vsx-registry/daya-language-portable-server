# Changelog

All notable changes to **Daya Programming Language & Portable Server** will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com),
and this project adheres to [Semantic Versioning](https://semver.org).

## [Unreleased]

### Planned
- Expanded Termux APT package repository stability (`apt-repo/`).
- Additional community modules in `package/pack/`.

## - 2026-12-25

### Added
- **Daya 3.0 Core & Syntax:** Python-like syntax support and cross-platform build tooling (`build-all.sh`, `build.ps1`, `build.sh`).
- **Built-in API & Web Routing:** Native HTTP endpoint definitions (`api_get`, `api_post`) alongside `router`, `middleware`, `rest`, and `auth` packages.
- **Portable Server & LSP:** Standalone portable language server binaries and DLL modules (`daya_server.dll`, `daya_tui.dll`, `daya_math.dll`, `daya_fs.dll`, `daya_sec.dll`, `daya_anim.dll`, `daya_health.dll`).
- **Cross-Platform Installers & Packages:** Added Windows setup (`daya-setup-win64.exe`), portable executable (`daya_portable.exe`), Linux/macOS archives (`daya-3.0-linux.tar.gz`, `daya-3.0-macos.tar.gz`), and ARM64/Termux Debian package (`daya_3.0.0_aarch64.deb`).
- **Standard Library (`package/pack/`):** Added 35+ modules covering GUI (`gui_modern`, `gui_qt`, `gui_kivy`, `gui_toga`, `gui_tk`), TUI (`tui_modern`), game engine (`game_engine`, `gamelib`), AI (`llama`, `tts`), and database (`dblib`).
- **Sample Projects (`package/pak/`):** Added runnable templates and demos including `hello`, `server`, `serve`, `gui_app`, `tui_app`, and `all_packs_demo`.

### Changed
- Restructured ecosystem directories to separate core libraries (`package/pack/`) from demo applications (`package/pak/`).
- Updated documentation and guides in `README.md` and `docs/DAYA3.md`.

