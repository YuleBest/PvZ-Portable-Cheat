<div align="center">
    <!-- title -->
    <h1 align="center">PvZ-Portable-Cheat</h1>
    <!-- lang -->
    <div>
        <a href="README.md">🇨🇳 简体中文 · </a>
        <a href="README_en.md">🇺🇸 English</a>
    </div>
    <a href="#cheat-features">Cheat Features</a> · <a href="#installation-and-usage">Installation and Usage</a> · <a href="#license-and-acknowledgments">License and Acknowledgments</a>
    <br />
    <!-- logo -->
    <img src="icon-readme.png?v=202612062137" alt="PvZ-Portable-Cheat" width="320">
    <br />
    <i>
        This is a cheat-enhanced fork of <a href="https://github.com/wszqkzqk/PvZ-Portable" target="_blank">PvZ-Portable</a>, adding a suite of cheats and handy utilities!
    </i>
    <br />
    <br />
    <div>
        <a href="PROJECT.md">Project Overview ↗</a>&nbsp;&nbsp;
        <a href="#installation-and-usage">Start Playing!</a>&nbsp;&nbsp;
        <a href="DEVELOPMENT.md">Development Guide ↗</a>
    </div>
    <br />
</div>

> [!IMPORTANT]
> - **Game Assets Required:** This repository does not include any copyrighted assets (graphics, audio, fonts) owned by PopCap Games or Electronic Arts. To run the game, you must provide the `main.pak` file and `properties/` folder from a legally purchased copy of *Plants vs. Zombies: Game of the Year Edition* ([Steam](https://store.steampowered.com/app/3590/Plants_vs_Zombies_GOTY_Edition/) / [EA](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies)).
> - **Code Origin:** The game engine comes from the upstream clean-room implementation of PvZ-Portable, rewritten by hand from publicly available community research ([Plants vs. Zombies Tieba](https://tieba.baidu.com/f?ie=utf-8&kw=%E6%A4%8D%E7%89%A9%E5%A4%A7%E6%88%98%E5%83%B5%E5%B0%B8), [PvZ Wiki](https://wiki.pvz1.com/doku.php?id=home), [PvZ Tools](https://pvz.tools/memory/)) with no reverse-engineered code from original binaries. This fork only adds features on top without altering the clean-room nature of the engine.
> - **Non-Commercial & Educational Use:** This project is developed for educational purposes, focusing on cross-platform porting, engine modernization, and multi-architecture compatibility. It is not affiliated with, authorized, or endorsed by PopCap Games or Electronic Arts.

---

## What Changed Compared to Upstream

All changes are incremental additions on top of [wszqkzqk/PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable), without rewriting or replacing the engine code. See [PROJECT.md](PROJECT.md) for the full list of modifications. Compatibility details:

- **Save format unchanged.** Your `.v4` level saves and `users.dat` / `user1.dat` read/write logic are identical to upstream. Both old and new saves load normally and can be copied back and forth with upstream builds.
- **Gameplay logic unchanged.** Aside from cheats and visual overlays, game rules, AI, and level data match upstream—with cheats disabled, it is the pure original experience.
- **Easy to sync with upstream.** Changes live in self-contained modules without intruding into core gameplay code, so upstream updates can be merged in cleanly.

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ Back to Top</a>
</div>

---

## Cheat Features

> [!TIP]
> Settings (toggle states, game speed, AI and WebDAV credentials) are automatically saved to `cheats.cfg` in the save directory and restored on the next launch. The file is not rewritten if unchanged.

**The web control panel is enabled by default.** Launch the game and open `http://127.0.0.1:8730` in your browser.

```bash
./pvz-portable                      # Default: listen on 127.0.0.1:8730
./pvz-portable -listen 0.0.0.0      # Allow access from LAN devices (e.g. another computer)
./pvz-portable -webport 9000        # Custom port
./pvz-portable -noweb               # Disable the web panel (e.g. if the port is already in use)
```

The panel displays live game status: sun, level, wave, zombie count, plant count, coins, current scene, and more.

Features are organized into six categories, plus AI recommendations and save sync:

| Category                     | Features                                                                                                                                                                                                                                                               |
|:-----------------------------|:-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| **Current Lineup**           | Level info, available plants (sun cost / theoretical DPS), zombie lineup (count / HP / speed)                                                                                                                                                                          |
| **Visual Overlays**          | Health bars & numeric HP, shield & helmet dividers, treat headless zombies as dead, projectile damage values, floating damage numbers, plant countdowns, crater & fog countdowns, wave prediction, unit names, zombie speed, DPS / level total damage / sun efficiency |
| **Resources & Planting**     | Auto-collect sun, auto-collect coins, infinite sun, free planting (0 sun), no cooldown, show planting cooldown                                                                                                                                                         |
| **Combat**                   | Invincible plants (God Mode), pause zombie spawning, game speed (1–32x), Thanos Snap executes zombies only, replace peas with Cob Cannon cobs                                                                                                                          |
| **Instant Actions**          | +$1000 Money, Clear Zombies, Clear Graves, Clear Fog, Thanos Snap, Instant Win                                                                                                                                                                                         |
| **AI Lineup Recommendation** | Configure an OpenAI-compatible API so an LLM recommends plants based on the current level data                                                                                                                                                                         |
| **Save Upload & Download**   | One-way WebDAV upload / download for save files                                                                                                                                                                                                                        |

### AI Lineup Recommendation

> [!WARNING]
> Not supported on Windows or WebAssembly builds (lacks POSIX sockets; the web panel itself is also unavailable). Android builds support the system CA certificate directory, so `https://` endpoints work out of the box.

Enter your **OpenAI-compatible** API base URL, API key, and model name in the web panel, then click "Generate Recommendation". The program sends the current level data to the LLM and returns recommended plant combinations along with explanations.

- **Data sent:** Level info, available plants, zombie lineup
- **Data returned:** Each recommended plant with reasoning, overall strategy notes, and an expandable view of the model's reasoning process

### Save Upload & Download (WebDAV)

Enter your WebDAV URL, username, and password in the web panel, then use the two one-way transfer buttons:

| Button                  | Behavior                                                                                |
|:------------------------|:----------------------------------------------------------------------------------------|
| **Upload to Cloud**     | Push all local save files to the cloud, **overwriting** remote files with the same name |
| **Download from Cloud** | Pull all cloud save files locally, **overwriting** local files with the same name       |

Checking "Include cheat configuration" also transfers `cheats.cfg`. The remote directory is created automatically if missing (default: `PvZPortable`). The panel displays a local save summary (level, money, adventure completions) and lists per-file results once done.

> [!TIP]
> - Transfers perform **whole-file overwrites**—no merging and no timestamp comparison. Clicking "Upload" makes local win; clicking "Download" makes cloud win—decide which side holds the progress you want beforehand.
> - Operations are blocked **while inside a level** to avoid conflicting with the game's own save writes. Return to the main menu first.
> - Downloading replaces local progress; make sure the cloud copy is the latest before proceeding.

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ Back to Top</a>
</div>

---

## Supported Platforms

| Platform            | Assets & Save Location                                               | Status                                            |
|:--------------------|:---------------------------------------------------------------------|:--------------------------------------------------|
| **Linux**           | Executable directory (assets); user app data directory (saves/cache) | **Fully supported**, includes web panel & AI      |
| **Windows**         | Executable directory (assets); user app data directory (saves/cache) | **Fully supported** (no web panel / AI / WebDAV)  |
| **macOS**           | Executable directory (assets); user app data directory (saves/cache) | **Fully supported**, includes web panel & AI      |
| **BSD Family**      | Executable directory (assets); user app data directory (saves/cache) | Supported (verified on FreeBSD)                   |
| **Haiku**           | Executable directory (assets); user app data directory (saves/cache) | *Partially working* (no music)                    |
| **Android**         | `Android/data/io.github.wszqkzqk.pvzportable/files/`                 | **Fully supported**, web panel enabled by default |
| **iOS / iPadOS**    | App Documents folder (via Files app / Finder)                        | Supported (requires sideloading unsigned IPA)     |
| **Web (WASM)**      | Browser IndexedDB (saves); assets loaded locally at runtime          | Supported (no web panel / AI / WebDAV)            |
| **Nintendo Switch** | `sdmc:/switch/PvZPortable`                                           | *Works on real hardware* (crashes on Kenji-NX)    |

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ Back to Top</a>
</div>

---

## Installation and Usage

### Guide

- [Let an Agent Install It](#let-an-agent-install-it)
- [Game Assets and Version Compatibility](#game-assets-and-version-compatibility)
- [Desktop (Linux, Windows, macOS, BSD, etc.)](#desktop)
- [Android](#android)
- [iOS and iPadOS](#ios-and-ipados)
- [Web (Browser and WebAssembly)](#web-browser-and-webassembly)

---

### Let an Agent Install It

Copy this prompt to your AI agent:

```
Help me install https://github.com/YuleBest/PvZ-Portable-Cheat and explain what to do next once it's installed.
```

### Game Assets and Version Compatibility

You need the `main.pak` file and `properties/` folder from a legally purchased copy of *Plants vs. Zombies: Game of the Year Edition* (unpacked asset files can also replace `main.pak`). This project is primarily designed and tested against **GOTY Edition 1.2.0.1073 (English, PopCap standalone release)**, which is the recommended version.

> [!NOTE]
> Other official editions—including **Steam GOTY 1.2.0.1096** and **non-English GOTY editions** (`1.2.0.1093` German/Spanish/French/Italian, or the `1.1.0.1056` Chinese edition based on 1.2.0.1073)—are also fully playable with identical gameplay mechanics. Because these editions renamed a small number of XML string keys, you may notice minor UI text differences unless you generate a compatibility override file:
>
> ```bash
> python3 scripts/make-compat-overrides.py "/path/to/main.pak"
> ```
>
> This script generates `pvz-portable.xml` inside the `properties/` folder next to `main.pak` (use `-o` for a custom output path, or `--force` to overwrite an existing file).

### Desktop

Place `main.pak` and the `properties/` folder in the same directory as the `pvz-portable` executable.

The game resolves read-only assets relative to the executable's directory, so you can launch it from any working directory.

> [!NOTE]
> Per-user writable files are stored separately under `io.github.wszqkzqk/PvZPortable` in your OS's standard application data directory:
>
> - **Linux:** `~/.local/share/io.github.wszqkzqk/PvZPortable/`
> - **Windows:** `%APPDATA%\io.github.wszqkzqk\PvZPortable\`
> - **macOS:** `~/Library/Application Support/io.github.wszqkzqk/PvZPortable/`
>
> Inside this directory, the game maintains:
>
> - `userdata/`: Player save profiles and mid-level save files.
> - `cache64/` (64-bit builds) or `cache32` (32-bit builds): Locally compiled animation and definition startup caches (not meant to be shared across machines; automatically rebuilt if cache or schema checks fail).
> - `registry.regemu`: Persisted game settings.
> - `cheats.cfg`: Cheat toggles along with AI / WebDAV configuration (added by this fork).
>
> After launching, open `http://127.0.0.1:8730` in your browser to use the web control panel.

### Android

Download the prebuilt `arm64-v8a` APK from [Releases](https://github.com/YuleBest/PvZ-Portable-Cheat/releases) (or build from source for other ABIs). Requires Android 7.0+.

1. **First Launch:** Install and open the APK. If no assets are detected, the asset importer screen opens automatically.
2. **Import Assets:** Choose either:
   - A ZIP archive containing `main.pak` and `properties/` (at the archive root or inside a single top-level folder such as `PvZ/main.pak`), or
   - A folder containing `main.pak` and `properties/`.
3. Once imported, tap **Start Game**.
4. **Manage Data Later:** Long-press the app icon in your launcher and select **Manage Data** to re-import assets or import/export save files.

> [!NOTE]
> - All files are stored under `Android/data/io.github.wszqkzqk.pvzportable/files/`. Import/export uses Android's Storage Access Framework (SAF) and does not require broad storage permissions.
> - **The web control panel is enabled by default.** Open `http://127.0.0.1:8730` in your phone's browser (enabled by default since Android cannot pass CLI flags).
> - The Android build preserves the desktop 4:3 aspect ratio and mouse-driven interaction model via SDL3's touch-to-mouse mapping, without a mobile-redesigned UI.
> - The web panel requires the `INTERNET` permission; this fork already declares it in the Manifest (older versions unable to open the panel on Android were usually missing this permission).

### iOS and iPadOS

Download the unsigned IPA from [Releases](https://github.com/YuleBest/PvZ-Portable-Cheat/releases), or build it via `ios/build-ios.sh`. Requires iOS 16.4+ (`arm64`).

> [!TIP]
> 1. **Sideload the IPA:** Install using [AltStore](https://altstore.io/), [TrollStore](https://github.com/opa334/TrollStore), or Xcode with a free Apple ID (free Apple ID signatures expire after 7 days; TrollStore installations are permanent).
> 2. **Copy Game Assets:** Open the iOS **Files** app (or Finder / iTunes File Sharing on desktop) and copy `main.pak` and the `properties/` folder into the **PvZ Portable** Documents folder.

### Web (Browser and WebAssembly)

**Play Online:** Open <https://yulebest.github.io/PvZ-Portable-Cheat/>.

1. The page only shows an upload interface: load your game assets from a ZIP archive or a folder containing `main.pak` and `properties/`, then click **Start Game**.
   - The web version **does not host any game assets**; everything is processed locally in your browser and never uploaded to any server.
   - Saves are stored in the browser's IndexedDB and can be exported or imported as ZIP archives using the UI controls.
2. The web version does not include the web control panel, AI recommendations, or WebDAV sync, though visual overlays and hotkeys still work.

> [!TIP]
> To self-host: download the WASM archive from [Releases](https://github.com/YuleBest/PvZ-Portable-Cheat/releases) and serve it over HTTP (e.g., `python3 -m http.server`). Due to browser security restrictions, opening the `.html` file directly via `file://` will not work.

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ Back to Top</a>
</div>

---

## Important Notes

1. **Credentials are stored in plaintext.** Your AI API key and WebDAV password are written to `cheats.cfg` inside the save directory; if "Include cheat configuration" is checked, they will also be uploaded to your WebDAV server.

2. **The panel listens only on `127.0.0.1` by default.** Exposing it to your LAN with `-listen 0.0.0.0` allows any device on the same network to access the panel and control your game.

3. **Platform limitations.** Windows and WebAssembly do not support the web panel, AI recommendations, or WebDAV sync (due to missing POSIX sockets), while visual overlays and hotkeys function normally.

4. **Common Pitfall: `properties/` may be packed inside `main.pak`**
   > Some localized or repacked editions only have **a single `main.pak` file** in the game directory, with no `properties/` folder on disk—it is packed inside the `.pak` archive. On startup, the game checks that both `main.pak` and the `properties/` folder exist alongside the executable; missing either one triggers a "Game resources not found" error.
   >
   > In that case, unpack `main.pak` first and extract `properties/` next to `main.pak`. You can use [pvz-pak-tool](https://github.com/YuleBest/pvz-pak-tool) (written in Go; supports unpacking, packing, interactive browsing, and file search):
   >
   > ```bash
   > # Install (requires Go 1.24+)
   > git clone https://github.com/YuleBest/pvz-pak-tool.git
   > cd pvz-pak-tool && go build -o pkt ./cmd/pkt
   >
   > # Unpack main.pak to a target directory
   > ./pkt /path/to/main.pak -o extracted/
   > ```
   >
   > After unpacking, copy `extracted/properties/` into the same directory as `main.pak`. You can also run `./pkt main.pak` for interactive mode and use `ls` to inspect the archive layout and confirm where `properties/` is located.
   >
   > Note that `main.pak` uses PopCap's pak format (contents obfuscated with XOR `0xF7`), which standard archive tools cannot open.

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ Back to Top</a>
</div>

---

## License and Acknowledgments

Upstream Copyright: Copyright (C) 2026 Zhou Qiankang `<wszqkzqk@qq.com>`

This project is licensed under the [**GNU Lesser General Public License v3.0 or later**](https://www.gnu.org/licenses/lgpl-3.0.html) (`LGPL-3.0-or-later`). Full license texts are available in `LICENSE` (LGPL-3.0) and `COPYING` (GPL-3.0) at the repository root. The code is provided "as is" without warranty of any kind. Modifications in this fork are likewise licensed under LGPL-3.0-or-later.

- **Intellectual Property:** *Plants vs. Zombies* and all original game assets are the property of PopCap Games and Electronic Arts. The LGPL-3.0-or-later license applies solely to the source code in this repository. Project icons and platform badges were created by the upstream author and are not official PopCap/EA assets.
- **PopCap Games Framework:** Portions of `src/SexyAppFramework` are derived from the [PopCap Games Framework](src/SexyAppFramework/LICENSE), refactored and modernized by the community under LGPL-3.0-or-later:

  > *"This product includes portions of the PopCap Games Framework, © 2005-2009 PopCap Games, Inc. All rights reserved. (http://popcapframework.sourceforge.net/)."*

### Acknowledgments

- **PopCap Games** for creating *Plants vs. Zombies* and releasing the SexyAppFramework under a permissive license.
- **[@wszqkzqk](https://github.com/wszqkzqk)** for creating [PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable).
- **The SDL Team** for SDL3 and SDL3_mixer powering cross-platform windowing, input, rendering, and audio backends.
- **The OpenMPT Team** for `libopenmpt`, enabling accurate MO3 tracker music playback.
- **The OpenSSL Project** for TLS support used by HTTPS requests for AI and WebDAV.
- All community contributors and researchers, especially [@Headshotnoby](https://github.com/headshot2017) and [@Patoke](https://github.com/Patoke) for their foundational work.

### About This Fork

This repository is a fork of [wszqkzqk/PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable) that solely adds cheats, visual overlays, AI recommendations, and save sync without modifying the engine's gameplay logic or save format. All upstream license terms and notices apply equally to this fork. If you prefer a pure vanilla experience, please use the upstream project.
