<p align="center">
  <img src="https://github.com/extension-publisher-vsx-registry/daya-language-portable-server/raw/main/icon/icon.png" alt="Daya Programming Language Logo" width="200" height="400">
</p>

<h1 align="center">⚡ Daya Programming Language & Portable Server</h1>

<p align="center">
  <strong>A versatile, modern programming language and portable language server built for CLI, TUI, cross-platform GUI, game development, web servers, and AI integration.</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Language-Daya%20(.dya)-blue?style=for-the-badge" alt="Daya Language">
  <a href = "https://github.com/extension-publisher-vsx-registry/daya-language-portable-server/releases"> <img src="https://img.shields.io/badge/Server-Portable%20LSP-success?style=for-the-badge" alt="Portable Server"><a/>
  <a href = "https://github.com/extension-publisher-vsx-registry/daya-language-portable-server/tags" ><img src="https://img.shields.io/badge/Platform-Windows%20%7C%20Linux%20%7C%20macOS-lightgrey?style=for-the-badge" alt="Cross Platform"><a/>
  <a href = "https://github.com/extension-publisher-vsx-registry/daya-language-portable-server" ><img src="https://img.shields.io/badge/License-Open%20Source-orange?style=for-the-badge" alt="Open Source"><a/>
</p>

<img src = "https://github.com/extension-publisher-vsx-registry/daya-language-portable-server/raw/main/dayaku.png">

---

**Daya** is a versatile, modern programming language designed to make software development effortless—from CLI scripts, TUI apps, cross-platform GUIs, and *game development* to *web servers* and AI integration. Using the `.dya` file extension, Daya comes bundled with a comprehensive *standard library* (`pack/`) and ready-to-run sample projects (`pak/`).

---

<img src = "https://github.com/extension-publisher-vsx-registry/daya-language-portable-server/blob/main/dy.png">

> **Baru: Daya 3 untuk Windows, Linux, dan macOS** dengan sintaks ala Python, `daya build` lintas platform, dan installer. Lihat [docs/DAYA3.md](docs/DAYA3.md).

> **Daya 3.0:** endpoint API ditulis langsung dalam bahasa Daya (`api_get`, `api_post`, ...), ditambah paket `api`, `rest`, `auth`, `testing`, dan lainnya. Panduan: [docs/DAYA3.md](docs/DAYA3.md).

## 📑 Table of Contents

* [Versions & Auto-Update Releases](#-versions--auto-update-releases)
* [Key Features](#-key-features)
* [1. Setup & Portable Server Installation](#-1-setup--portable-server-installation)
* [2. Ecosystem Directory Structure (`package/`)](#-2-ecosystem-directory-structure-package)
* [3. Usage & Running Projects](#-3-usage--running-projects)
* [4. Standard Library Reference (`pack/`)](#-4-standard-library-reference-pack)
* [5. Sample Projects & Demos (`pak/`)](#-5-sample-projects--demos-pak)
* [6. Creating a New Module (`TEMPLATE`)](#-6-creating-a-new-module-template)
* [7. Quick Troubleshooting](#-7-quick-troubleshooting)
* [8. FAQ (Frequently Asked Questions)](#-8-faq-frequently-asked-questions)
* [Contributing](#-contributing)
* [License](#-license)

---

<img src = "dya.png">

## 🚀 Versions & Auto-Update Releases

Daya is automatically built and published via GitHub Actions on every commit to `main` (rolling `latest` release) and on version tags (`v*`):

| Version / Channel | Target Platform | Package / Artifact | Auto-Update Trigger |
| :--- | :--- | :--- | :--- |
| **`v3.0.0`** (Stable) | Linux (`x64`, `arm64`) | `daya-3.0-linux.tar.gz` | Tag `v*` & Commit to `main` (`latest`) |
| **`v3.0.0`** (Stable) | macOS (`x64`, `arm64`) | `daya-3.0-macos.tar.gz` | Tag `v*` & Commit to `main` (`latest`) |
| **`v3.0.0`** (Stable) | Windows (`x64` Inno Setup 7) | `daya-setup-win64.exe` | Tag `v*` & Commit to `main` (`latest`) |
| **`v3.0.0`** (Stable) | Android / Termux (`aarch64`) | `daya_3.0.0_aarch64.deb` | Commit to `main` (GitHub Pages APT) |
| **`v3.0.0`** (Stable) | GitHub Packages (npm) | `@extension-publisher-vsx-registry/daya-language-portable-server` | GitHub Release (`published`) |

> Download the newest builds anytime from the [**GitHub Releases (`latest`)**](https://github.com/extension-publisher-vsx-registry/daya-language-portable-server/releases) page.

### 📝 What's New & Recent Updates (`v3.0.0` — 2026-12-25)

* **Daya 3.0 Core & Syntax:** Python-like syntax with cross-platform compilation (`build-all.sh`, `build.sh`).
* **Built-in API & Web Routing:** Native HTTP endpoints (`api_get`, `api_post`), `router`, `middleware`, `rest`, and `auth`.
* **Automatic Cross-Platform Publishing:**
  * **Linux & macOS (`release.yml`):** Automatically compiles `x64`/`arm64` binaries, runs `tests/test.dya`, and updates the `latest` GitHub Release on every commit to `main`.
  * **Windows Setup (`build-setup.yml`):** Builds `daya-setup-win64.exe` with **Inno Setup 7**, automatically configures system `PATH`, registers `.dya` file associations, and updates the `latest` release.
  * **Termux APT (`termux.yml`):** Automatically packages `daya_3.0.0_aarch64.deb` and deploys the APT repository to GitHub Pages.
  * **Package Registry (`publish-package.yml`):** Publishes `@extension-publisher-vsx-registry/daya-language-portable-server` to GitHub Packages on release.
* **Standard Library & Demos:** 35+ modules in `package/pack/` (fixed `csvlib` module indentation) and runnable demos in `package/pak/`.

See [CHANGELOG.md](CHANGELOG.md) for the full version history.

### 🛠️ Complete Tutorial: Private Cross-Platform App Compiling via GitHub Actions

Every user can compile their own customizable WebView/Desktop/Mobile application directly in the cloud without colliding with other users and **without publishing their compiled app publicly**:

1. **Create Your Own Isolated Fork (Private Build Space)**
   - Click **Fork** in the top-right corner of this GitHub repository to copy it to your own GitHub account.
   - *(Recommended for privacy)*: In your forked repository **Settings → Danger Zone → Change repository visibility**, set it to **Private** (or keep your app scripts in `apps/` which is ignored by `.gitignore`) so only **you** can view your source code and compiled builds.
   - **`Daya Public App Builder` never publishes to public GitHub Releases** — compiled files are uploaded strictly as workflow **Artifacts** scoped to your own GitHub run (`app-<username>-<run_id>-...`), so other users cannot overwrite or conflict with your build.

2. **Customize Your WebView App (`apps/my_app/main.dya`)**
   - Create `apps/my_app/main.dya` (or edit `package/pak/webview_app/main.dya`).
   - Default WebView example (fully customizable URL, title, window size, icon, and metadata):
   ```daya
   ; Customizable Daya WebView App
   app_title   = "My Daya App"
   webview_url = "https://dayaku.pages.dev/"
   win_width   = 1160
   win_height  = 760

   gui_web app_title webview_url win_width win_height
   ```
   - You can replace `"https://dayaku.pages.dev/"` with any web URL or local Daya server (`http://127.0.0.1:18082/`).

3. **Run the Compiler in GitHub Actions**
   - Open the **Actions** tab in your GitHub repository → select **Daya Public App Builder** → click **Run workflow**.
   - Fill in the customization inputs:
     - `script`: path to your `.dya` file (e.g. `package/pak/webview_app/main.dya` or `apps/my_app/main.dya`)
     - `app_name`: your application display name (e.g. `My Daya App`)
     - `version`: your application version (e.g. `1.0.0`)
     - `publisher`: your publisher name
     - `mode`: `webview`, `gui`, `terminal`, or `apk`
     - `icon_png` / `icon_ico`: paths to your custom `.png` and `.ico` icons
     - `targets`: `all`, `windows`, `linux`, `macos`, or `apk`

4. **Download Your Compiled Apps & Installers**
   - Once the workflow finishes, scroll down to **Artifacts** on your workflow run page (only visible in your own run/repo):
     - **Windows:** `DayaApp.exe` (WebView app) & `DayaApp-setup.exe` (Inno Setup 7 installer)
     - **Linux:** `DayaApp` (binary) & `DayaApp.deb` (Debian/Ubuntu installer)
     - **macOS:** `DayaApp.app` (bundle) & `DayaApp.dmg` (disk image)
     - **Android:** `DayaApp.apk` (Native WebView APK)

---

## ✨ Key Features

* **🌐 Built-in Web Server & Networking:** Includes libraries for building HTTP/Web servers rapidly (`server`, `serve`, `router`, `middleware`, `netlib`).
* **🖥️ Multi-Backend GUI & TUI:** Supports multiple graphical frameworks (Qt, Kivy, Toga, Tkinter, *Modern GUI*, & *Webview*) alongside a modern terminal UI (`tui_modern`).
* **🎮 Game Development & Animation:** Provides `game_engine`, `gamelib`, and `anim` for building interactive applications and games (both GUI and TUI).
* **🤖 AI & Media Integration:** Built-in support for language model integration (`llama`), *Text-to-Speech* (`tts`), and media handling (`media`).
* **🔐 Security & Complete Utilities:** Covers cryptography (`crypto`), authentication (`auth`), database management (`dblib`), data processing (`jsonlib`, `csvlib`), statistics, and finance.
* **🧳 Portable-First Architecture:** Designed to move easily across machines or USB drives without relying on complex absolute paths.
* **🧩 Modular Package System:** Clean separation between reusable core libraries (`pack/`) and runnable demo projects (`pak/`), plus a ready-to-use `TEMPLATE`.
* **⚡ Language Server Protocol (LSP) Ready:** Seamless integration with VS Code and Open VSX-compatible editors for syntax highlighting, diagnostics, and autocomplete.

---

## 📥 1. Setup & Portable Server Installation

### A. System Prerequisites

Before running the **Daya Language Portable Server**, make sure your environment meets these basic requirements:

* **Operating System:** Windows 10/11, Linux (64-bit), or macOS.
* **Git:** Installed in your terminal to clone the repository.
* **Editor (Optional, Recommended):** VS Code or any editor supporting Open VSX extensions / *Language Server Protocol* (LSP).

### B. Cloning the Repository

Clone the **Daya Language Portable Server** repository to your local machine:

```bash
git clone https://github.com/extension-publisher-vsx-registry/daya-language-portable-server.git
cd daya-language-portable-server
```

### C. Checking the Entrypoint & Runtime

Because this repository is *portable*, inspect the manifest files or main scripts in the cloned directory before running:

* **Manifest files:** `README.md`, `package.json`, `pyproject.toml`, or `Cargo.toml` (to identify the required runtime).
* **Executable/script directories:** check `bin/`, `scripts/`, or the main server entry file.
* **Daya package structure:** ensure `package/pack/` (libraries) and `package/pak/` (sample projects) sit inside the same *workspace* so modules can be imported properly.

*(On Linux/macOS, if there is a binary executable, make sure execute permissions are enabled:)*

```bash
chmod +x <binary-name>
```

---

## 📂 2. Ecosystem Directory Structure (`package/`)

The package repository is organized into two main directories: **`pack/`** (core libraries/modules) and **`pak/`** (sample applications, demos, and project *templates*).

```text
package/
├── pack/                # Collection of Daya libraries and modules (.dya)
│   ├── anim/            # Animation module
│   ├── auth/            # Authentication module
│   ├── gui_modern/      # Modern GUI module
│   ├── router/          # Web/API routing module
│   ├── TEMPLATE/        # Template for creating new modules
│   └── ...              # 35+ additional modules
└── pak/                 # Collection of demo apps, code examples, and templates
    ├── hello/           # Basic Hello World example
    ├── server/          # Complete Web Server example
    ├── serve/           # Static file server example
    ├── all_packs_demo/  # Combined demo showcasing all modules
    └── ...              # 13+ additional demo projects
```

---

## 🚀 3. Usage & Running Projects

### A. Running `.dya` Scripts

Ensure the **Daya** runtime/binary is installed or accessible from your terminal. To run sample projects or servers:

```bash
# Run the Hello World example
daya package/pak/hello/main.dya

# Run the Daya Web Server
daya package/pak/server/main.dya

# Run the static file server example
daya package/pak/serve/main.dya

# Run the GUI application example
daya package/pak/gui_app/main.dya

# Run the TUI (Terminal) application example
daya package/pak/tui_app/main.dya

# Run the all-packs demo
daya package/pak/all_packs_demo/main.dya
```

> **Note:** Replace `daya` above with the official binary/CLI name provided by your *portable server* or Daya compiler (for example, `./daya` on Linux/macOS or `daya.exe` on Windows).

### B. Running the Portable Server (Local / Editor Mode)

* **Portable Mode:** Use relative paths or *environment variables* from the project directory to avoid hard-coded machine-specific paths.
* **LSP Integration (VS Code / Open VSX):**
  1. Open the *workspace* folder containing your `.dya` files along with `pack/` and `pak/`.
  2. Point your editor's LSP client configuration to the *portable server* command or executable (typically using `stdio` mode or the server's configured port/socket).
  3. Open `package/pak/hello/main.dya` to verify *syntax highlighting*, diagnostics, or *autocomplete*.
  4. Check the editor's **Output** panel to monitor server activity and logs.

---

## 📦 4. Standard Library Reference (`pack/`)

Below are the module categories available inside `package/pack/`:

### 1. Web Server, Networking & Security

| Module | Description |
| :--- | :--- |
| `router` | Routing system for building APIs and web applications. |
| `middleware` | Request/response *middleware* handling for servers. |
| `netlib` | Low-level networking utilities and HTTP/socket communication. |
| `auth` | User authentication and session management. |
| `crypto` | Encryption, decryption, and *hashing* functions. |
| `seclib` | Additional security utilities for application protection. |
| `validator` | Input and schema validation. |

### 2. User Interfaces (GUI & TUI) & Visuals

| Module | Description |
| :--- | :--- |
| `gui_modern` | Feature-rich modern GUI library with extensive customization. |
| `gui_qt` | Qt-based graphical interface integration. |
| `gui_kivy` | Cross-platform GUI support powered by Kivy. |
| `gui_toga` | Native-style interfaces powered by Toga. |
| `gui_tk` | Lightweight Tkinter-based interface. |
| `gui_simple` | Simple GUI library for rapid prototyping. |
| `tui_modern` | Modern *Text User Interface* (TUI) components for the terminal. |
| `theme` & `color_pal` | Theme and color palette management for interfaces. |
| `anim` | Animation and visual transition library. |
| `plot` | Chart generation and data visualization. |

### 3. Data, System & Utilities

| Module | Description |
| :--- | :--- |
| `dblib` | Database connection interface and utilities. |
| `jsonlib` & `csvlib` | JSON and CSV parsers and processors. |
| `fslib` & `oslib` | File system operations and OS interaction. |
| `env` | *Environment variable* management. |
| `sysinfo` | Hardware and system information retrieval. |
| `logger` | Application logging system. |
| `datetime` | Date and time manipulation. |
| `strlib` | Advanced string manipulation utilities. |
| `helper` & `builder` | Helper utilities and project *build* management. |
| `health` | Service/server *health check* utilities. |
| `TEMPLATE` | Starter scaffold for creating new `pack` modules. |

### 4. Math, Games, AI & Media

| Module | Description |
| :--- | :--- |
| `mathlib` & `math_adv` | Basic to advanced mathematical functions. |
| `stats` & `finance` | Statistical calculations and financial utilities. |
| `game_engine` & `gamelib` | Core game engine and game development libraries. |
| `llama` | Integration with AI / LLM models (Llama). |
| `tts` & `media` | *Text-to-Speech* support and media file handling. |

---

## 🧪 5. Sample Projects & Demos (`pak/`)

The `package/pak/` directory contains practical examples built with **Daya**:

* **Server & Web:**
  * `server/` — Complete *web server* implementation in Daya.
  * `serve/` — Static file serving example (`demo.txt`).
  * `webview_app/` — *WebView*-based desktop application.
* **Desktop, Terminal & Game Apps:**
  * `gui_app/` — GUI application example.
  * `tui_app/` — Terminal (TUI) application example.
  * `game_gui/` — Full game with a graphical interface.
  * `game_tui/` — Text/terminal-based game.
* **Daya Fundamentals:**
  * `hello/` — Classic "Hello World" program (`main.dya`).
  * `custom_var/` — Custom variable usage.
  * `if/`, `loop/`, `input/`, `math/`, `string/` — Core examples for control flow, loops, user input, math, and strings.
* **Other:**
  * `all_packs_demo/` — Comprehensive demo combining multiple libraries from `pack/`.
  * `module_demo/` — How to import and use modules.
  * `stats_chart/` — Statistical chart visualization example.
  * `custom_exe/` — Custom *executable* setup/configuration example.

---

## 🧩 6. Creating a New Module (`TEMPLATE`)

You can extend the **Daya** ecosystem with your own reusable modules:

1. Copy the template directory:

   ```bash
   cp -r package/pack/TEMPLATE package/pack/your_new_module
   ```

2. Open and edit `package/pack/your_new_module/main.dya` to implement your module's functionality.

3. Test your module by importing it inside a demo project such as `package/pak/module_demo/`.

---

## 🛠️ 7. Quick Troubleshooting

| Issue | Possible Cause | Solution |
| :--- | :--- | :--- |
| `daya` command not found | Binary is not registered in your system `PATH`. | Run it using a relative path (e.g., `./daya`) or add the binary folder to your `PATH`. |
| Modules in `pack/` cannot be resolved | Command was run outside the *workspace root*. | Run scripts or open your editor from the root directory containing `package/pack/`. |
| Server fails to start in editor | Missing execute permission or incompatible *runtime*. | Run `chmod +x <binary-name>` (Linux/macOS), verify the *runtime* version, and inspect errors in the editor's **Output** panel. |
| Server port is already in use | Another process is bound to the same port. | Stop the conflicting process or change your server's port configuration. |

---

## ❓ 8. FAQ (Frequently Asked Questions)

**What is the difference between `pack/` and `pak/`?**

* `pack/` contains reusable *libraries* and modules.
* `pak/` contains sample projects, demos, and ready-to-run applications.

**Can this be used offline or portably from a USB drive or separate folder?**

Yes. As long as the full folder structure (`package/pack/`, `package/pak/`, and the server *runtime*) is moved together and uses relative paths, the project remains portable.

---

## 🤝 Contributing

Want to contribute or build a new library for the Daya ecosystem? Copy the structure from `package/pack/TEMPLATE/main.dya`, customize it for your use case, and submit a *Pull Request* to the main repository.

## 📄 License

This project is distributed under an open-source license. Please refer to the license file in the main repository for more details.
