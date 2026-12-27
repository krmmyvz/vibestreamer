<div align="center">
  <img src="logo_concept1.svg" width="120" height="120" alt="Vibestreamer Logo" />
  <h1>Vibestreamer</h1>
  <p>Modern, feature-rich IPTV player built with <strong>C++17 · Qt6 · libmpv</strong></p>

  ![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-blue)
  ![Qt](https://img.shields.io/badge/Qt-6-41CD52?logo=qt)
  ![Version](https://img.shields.io/badge/version-1.3.5-BB86FC)
  ![License](https://img.shields.io/badge/license-MIT-orange)

  [![Sponsor](https://img.shields.io/badge/Sponsor-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/krmmyvz)
  [![Ethereum](https://img.shields.io/badge/ETH-3C3C3D?logo=ethereum&logoColor=white)](#support-the-project)
  [![Bitcoin](https://img.shields.io/badge/BTC-F7931A?logo=bitcoin&logoColor=white)](#support-the-project)
  [![Tron](https://img.shields.io/badge/TRON-FF0013?logo=tron&logoColor=white)](#support-the-project)
  [![Solana](https://img.shields.io/badge/SOL-9945FF?logo=solana&logoColor=white)](#support-the-project)
</div>

---

## Features

- **Xtream Codes API** — Live TV, VOD, and Series (with season & episode picker) with category browsing
- **M3U / M3U8 Playlist** — Local files or remote HTTP(S) playlists, background parsing, `#EXTGRP:` and `#EXTVLCOPT:` support
- **Independent Sorting** — Sort channel groups and channels independently (**Provider order**, **A–Z**, or **Z–A**), locale-aware (`QCollator`) with leading numeric/emoji prefix cleanup, remembered per source across Live, Movies, and Series
- **Manual & Auto Playlist Refresh** — On-demand refresh button, File menu entry, and rebindable shortcut (`F5`) for the active source (clears playlist cache + reloads EPG with last-updated timestamp); optional per-source auto-update interval (hourly to weekly, or Manual)
- **EPG (Electronic Program Guide)** — XMLTV-based, real-time program info overlay with progress bar
- **libmpv Playback** — Hardware-accelerated decoding via OpenGL render context
- **Picture-in-Picture** — Floating, draggable/resizable mini-player overlay
- **Multi-View (2×2)** — Inline split-screen: player area divides into four cells; click any cell to make it active, double-click a channel to stream into it
- **Favorites** — Persistent channel bookmarking with dedicated filter view
- **Stream Recording** — Direct stream capture via mpv with pause/resume/stop and segmented output
- **Sleep / Screen-Lock Inhibition** — Keeps the system awake and the screen unlocked while a video is playing (D-Bus on Linux, `SetThreadExecutionState` on Windows, IOKit on macOS); auto-released on pause/stop
- **Dark / Light Theme** — Full dynamic theme switching, no restart required
- **Accent Color** — Fully customizable UI accent color
- **Instant Search & Filter** — Real-time channel search using `QSortFilterProxyModel`, with search history autocomplete
- **State Persistence** — Resumes last played channel, volume, source, and category on startup
- **Auto-Update** — Configurable per-source refresh interval (hourly to weekly)
- **Persistent Logo Cache** — Channel logos cached to disk (MD5-keyed PNGs) to avoid redundant network fetches
- **7-Language UI** — English, Turkish, German, Italian, French, Portuguese, Arabic
- **System Tray** — Minimize to tray with mute/unmute context menu
- **Fully Configurable Shortcuts** — Rebind every key action from Settings

---

## Screenshots

> Launch the app and use Settings → Appearance to switch between Dark and Light themes.

| Dark Theme | Light Theme |
|:---:|:---:|
| ![Dark Theme](screenshots/01_dark_theme.png) | ![Light Theme](screenshots/02_light_theme.png) |

| Multi-View (2×2) | Add Source |
|:---:|:---:|
| ![Multi-View](screenshots/03_multiview.png) | ![Add Source](screenshots/04_add_source.png) |

| Settings |
|:---:|
| ![Settings](screenshots/05_settings.png) |

---

## Getting Started

### Dependencies

#### Linux (Arch / Manjaro)
```bash
sudo pacman -S mpv qt6-base qt6-opengl cmake
```

#### Linux (Ubuntu / Debian)
```bash
sudo apt install libmpv-dev qt6-base-dev libqt6opengl6-dev \
     libqt6svg6-dev libqt6xml6 cmake build-essential
```

#### macOS (Homebrew)
```bash
brew install mpv qt cmake
```

#### Windows
1. [Qt6 SDK](https://www.qt.io/download)
2. [libmpv](https://sourceforge.net/projects/mpv-player-windows/files/libmpv/) — extract and set `MPV_DIR`
3. [CMake](https://cmake.org/download/)

---

### Build

#### Linux / macOS
```bash
git clone https://github.com/krmmyvz/vibestreamer.git
cd vibestreamer
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/Vibestreamer
```

#### Windows (MSVC)
```cmd
cmake -B build -DCMAKE_BUILD_TYPE=Release -DMPV_DIR=C:\path\to\mpv-dev
cmake --build build --config Release
.\build\Release\Vibestreamer.exe
```

---

## Keyboard Shortcuts

All shortcuts are rebindable in Settings → Shortcuts.

| Key | Action |
|-----|--------|
| `Space` | Play / Pause |
| `F11` / Double-click | Toggle fullscreen |
| `←` / `→` | Seek ±10 seconds |
| `↑` / `↓` | Volume ±5 |
| `M` | Toggle mute |
| `F` | Toggle favorite |
| `N` / `P` | Next / Previous channel |
| `A` | Select audio track |
| `S` | Select subtitle |
| `I` | Show media info |
| `F5` | Refresh active playlist & EPG |
| `Esc` | Exit fullscreen / PiP |

### Playlist Caching & Auto-Update Behavior

Each source has an **Auto-Update** interval (`Off (Manual)`, `1h`, `4h`, `12h`, `24h`, `7d`):

- **Off (Manual):** Cached M3U playlists are loaded instantly from disk on startup and stay cached until you manually refresh the active source via the **Refresh** button (next to the source selector), **File → Refresh Playlist**, or `F5`. Other sources are untouched.
- **Timed intervals (1h–7d):** Checked shortly after startup and every 10 minutes while running. When the interval has elapsed since a source's last update, its RAM & disk caches are cleared and reloaded automatically.
- **Last Updated:** Displayed per source in **Edit Source** and in the Refresh button tooltip.

---

## Configuration

Config is stored at `~/.config/Vibestreamer/config.json` and includes:

| Field | Description |
|-------|-------------|
| `sources` | Xtream Codes or M3U source definitions |
| `favorites` | Bookmarked channel list |
| `theme_mode` | `0` = Dark, `1` = Light |
| `accent_color` | Hex color for UI highlights (default `#BB86FC`) |
| `language` | `en` · `tr` · `de` · `it` · `fr` · `pt` · `ar` |
| `state_persistence` | Resume last channel/source/volume on startup |
| `volume` | Last volume level (0–200) |
| `shortcuts` | Key binding map |
| `mpv_hw_decode` | Hardware decode mode passed to libmpv |
| `mpv_extra_args` | Additional whitelisted libmpv property overrides |
| `record_path` | Directory for recorded streams |
| `minimize_to_tray` | Send to system tray on window close |

---

## Project Structure

```
vibestreamer/
├── CMakeLists.txt
├── logo_concept1.svg
├── resources.qrc
├── translations/
│   ├── en.json · tr.json · de.json
│   ├── it.json · fr.json · pt.json · ar.json
└── src/
    ├── main.cpp                    — Entry point, app metadata
    ├── core/
    │   ├── models.h                — Data models (Source, Category, Channel, SeriesInfo, EpgProgram)
    │   ├── security.h              — Shared URL/path/MPV property validators & credential masking
    │   ├── sorting.h               — Locale-aware QCollator sorting for categories & channels
    │   ├── sleepinhibitor.h/cpp    — Cross-platform sleep & screen-lock inhibition
    │   └── config.h/cpp            — Atomic JSON config persistence (~/.config/Vibestreamer/)
    ├── network/
    │   ├── xtreamclient.h/cpp      — Async Xtream Codes API client (Live, VOD, Series info)
    │   └── imagecache.h/cpp        — Async lazy logo cache with bounded disk & negative cache
    ├── parser/
    │   ├── m3uparser.h/cpp         — M3U/M3U8 playlist parser (background thread)
    │   └── epgmanager.h/cpp        — XMLTV EPG parser with gzip guard & background merge/sort
    ├── media/
    │   └── mpvwidget.h/cpp         — libmpv QOpenGLWidget renderer
    ├── i18n/
    │   └── localization.h          — I18n singleton, JSON-driven translations (incl. RTL)
    └── ui/
        ├── models/
        │   └── channellistmodel.h  — Virtual QAbstractListModel with lazy logos & on-demand EPG
        ├── styles/
        │   ├── theme.h             — Design token system (dark/light palettes + QSS)
        │   └── icons.h             — SVG icon factory with dynamic tinting
        ├── dialogs/
        │   ├── sourcedialog.h/cpp  — Add / edit source dialog (validation + last-updated)
        │   ├── settingsdialog.h/cpp — Preferences dialog (color picker + live shortcuts)
        │   └── seriesdialog.h/cpp  — Xtream Series season & episode selector
        ├── widgets/
        │   ├── channeldelegate.h   — List & Grid delegate with EPG progress bars
        │   └── multiviewwidget.h/cpp — Inline 2×2 split-screen widget with cell headers
        ├── mainwindow.h
        ├── mainwindow.cpp              — Constructor, core helpers, event handlers
        ├── mainwindow_setup.cpp        — UI construction (sidebar, player, control bar, tray)
        ├── mainwindow_theme.cpp        — Theme application and inline style updates
        ├── mainwindow_navigation.cpp   — Source/category/channel loading, search, playback routing
        ├── mainwindow_controls.cpp     — Playback controls, volume, speed, track menus
        ├── mainwindow_epg.cpp          — EPG panel, program info, favorites
        ├── mainwindow_recording.cpp    — Stream recording (start/pause/stop)
        ├── mainwindow_multiview.cpp    — Multi-view mode and fullscreen toggle
        └── mainwindow_pip.cpp          — Picture-in-Picture mode, drag/resize event filter
```

---

## Security

v1.3.1 includes a full security hardening pass:

- **MPV property injection** — `mpv_extra_args` validated against an explicit whitelist of safe properties
- **URL scheme enforcement** — All network clients (Xtream, EPG, M3U, image cache) reject non-`http(s)` schemes
- **Query injection prevention** — Category and stream IDs encoded via `QUrlQuery` instead of string concatenation
- **Download size limits** — M3U capped at 100 MB, EPG at 200 MB, channel logos at 2 MB per file
- **Config bounds** — All numeric config values clamped with `qBound` on load
- **Credential-free persistence** — Stream URLs (which embed Xtream credentials) are never written to disk; `lastChannelId` + `lastChannelSourceId` are stored instead
- **Recording path** — Output directory validated to be within the user's home directory
- **Reserved filename guard** — Windows reserved names (CON, NUL, COM1–9, LPT1–9) replaced in recording filenames

---

## Support the Project

If you find Vibestreamer useful, consider supporting its development:

<div align="center">

[![Sponsor](https://img.shields.io/badge/GitHub_Sponsors-Support-ea4aaa?logo=githubsponsors&logoColor=white&style=for-the-badge)](https://github.com/sponsors/krmmyvz)

</div>

You can also donate via crypto:

| Network | Address |
|:--------|:--------|
| ![Ethereum](https://img.shields.io/badge/EVM-3C3C3D?logo=ethereum&logoColor=white) Ethereum / BSC / Arbitrum | `0x19B5BBd3303D929058Fa917a129faDA0b24C6d8C` |
| ![Tron](https://img.shields.io/badge/TRC--20-FF0013?logo=tron&logoColor=white) TRON | `TAfmRNw859PYW7pHX7oAszXVUV9vqbphbk` |
| ![Bitcoin](https://img.shields.io/badge/BTC-F7931A?logo=bitcoin&logoColor=white) Bitcoin | `bc1qpyclcxm6xghgp66ujns7jxlutkqea6vsg6se9j` |
| ![Solana](https://img.shields.io/badge/SPL-9945FF?logo=solana&logoColor=white) Solana | `6VeaTtJSWMMK1DzNGf44KnYCcAojnMXpHWe931vyokbd` |

---

## License

MIT License © 2025 [krmmyvz](https://github.com/krmmyvz)
