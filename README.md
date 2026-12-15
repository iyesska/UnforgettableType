<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/icons/unforgettable-type-mark-dark.png?v=2">
  <img src="assets/icons/unforgettable-type-mark-light.png?v=2" width="72" alt="Unforgettable Type logo">
</picture>

# Unforgettable Type

**Every typeface, up close.**

A fast, native font manager and type specimen for Windows: installed fonts and loose
font files, in one quiet window.

[![CI](https://github.com/iyesska/UnforgettableType/actions/workflows/ci.yml/badge.svg)](https://github.com/iyesska/UnforgettableType/actions/workflows/ci.yml)
[![Latest release](https://img.shields.io/github/v/release/iyesska/UnforgettableType?style=flat-square)](https://github.com/iyesska/UnforgettableType/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-green?style=flat-square)](LICENSE)
[![Platform: Windows 10+](https://img.shields.io/badge/platform-Windows%2010%2B%20x64-0078D4?style=flat-square)](https://github.com/iyesska/UnforgettableType/releases/latest)

[Download](https://github.com/iyesska/UnforgettableType/releases/latest) ·
[Install guide](docs/INSTALL.md) ·
[Roadmap](ROADMAP.md) ·
[Report a bug](https://github.com/iyesska/UnforgettableType/issues/new?template=bug_report.yml) ·
[Request a feature](https://github.com/iyesska/UnforgettableType/issues/new?template=feature_request.yml)

<img src="docs/screenshots/main-dark.png?v=2" alt="Unforgettable Type in the dark theme with Bahnschrift selected at 48 px" width="900">

<sub>The dark theme, a system family, and the live specimen drawn in Bahnschrift.</sub>

</div>

## Why Unforgettable Type

Windows can install a font, but it will not let you look at one before installing it,
compare the styles a family really ships, read who made it or under what license, or copy
the `@font-face` rules for a web project. Checking a downloaded font usually means
installing it system-wide, opening a design tool, and uninstalling it afterwards.

Unforgettable Type is one window for that job. It reads the fonts Windows already knows and
the TTF, OTF, TTC and OTC files you add, draws each specimen in the actual typeface, and
shows the metadata stored inside the font. Installing a loose font is a per-account action
that never needs administrator rights and can be undone from the same window. No browser
runtime, no accounts, no telemetry, and no font ever leaves the machine.

## Features

**Library**

- Every installed Windows font, listed with its styles and metadata.
- Loose font files and folders in TTF, OTF, TTC and OTC — preview them without installing.
- Filters for **All fonts**, **Installed**, **Font files** and **Favorites**, each with a
  live count.
- Search by family name, foundry, designer, style name or full name.
- Added files and folders, favorites, theme, language, sample text and window placement
  are remembered between launches.
- Drag and drop files or folders onto the window; `F5` rescans after you add fonts in
  Windows.

**Specimen**

- A live specimen drawn in the selected typeface and style, from 20 px to 120 px.
- Editable sample text, shared by every specimen.
- Style chips for the real styles the family ships — synthetic oblique entries DirectWrite
  invents are left out.
- Variable-font axes (weight, width, slant, optical size and custom axes) with their
  ranges and default values when the face exposes them.
- Metadata rows for source, foundry, designer, version, license and file path, taken from
  the font itself.
- When a face has no glyphs for the sample text, the specimen says so instead of drawing a
  row of boxes; icon and symbol fonts show their own name in the interface typeface.

**Output and font installation**

- **Copy CSS** writes one `@font-face` rule per style with a `local()` name, weight, style,
  stretch and `font-display: swap`, plus a `.specimen` helper class. Loose single-file fonts
  also include a percent-encoded `file:` URL and format; installed families and `.ttc`/`.otc`
  collections stay `local()` only because browsers cannot load them from a Windows file URL.
- **Install** copies a loose family into `%LOCALAPPDATA%\Microsoft\Windows\Fonts`, registers
  it under `HKEY_CURRENT_USER` and tells Windows the font table changed. The confirmation
  says exactly that, and other accounts on the PC are untouched.
- **Uninstall** removes only families installed for the current account in that folder,
  after a destructive confirmation that opens with **Keep** focused.
- **Reveal in Explorer** opens the font's folder with the file selected.

**The interface**

- One custom-drawn native window: Win32, Direct2D and DirectWrite, C++23. Manrope is the
  only interface typeface.
- Dark, light and system themes; English, Spanish and system-language UI.
- Per-monitor DPI awareness and a keyboard path for every action in the window.
- A command line for screenshots and reproducible checks.

<p align="center">
  <img src="docs/screenshots/main-light.png?v=2" width="440" alt="Unforgettable Type in the light theme with Segoe UI selected">
  <img src="docs/screenshots/main-spanish.png?v=2" width="440" alt="Unforgettable Type with the Spanish interface">
</p>

## Install

Unforgettable Type runs on Windows 10 or newer, x64. Every download is on
[Releases](https://github.com/iyesska/UnforgettableType/releases/latest).

| Build    | File                                             | Notes                                            |
| -------- | ------------------------------------------------ | ------------------------------------------------ |
| Portable | `UnforgettableType-<version>-portable-x64.zip`   | Unzip anywhere and run `UnforgettableType.exe`. |

Or install it with Scoop, from the author's bucket:

```powershell
scoop bucket add iyesska https://github.com/iyesska/scoop-bucket
scoop install unforgettabletype
```

There is no installer yet; a per-user setup is on the [roadmap](ROADMAP.md). The ZIP needs
no runtime libraries and writes nothing outside your user profile. Settings live in
`%LOCALAPPDATA%\UnforgettableType\settings.ini`, which is shared between copies of the
portable build — a settings file next to the executable is also on the roadmap.

Each release ships a `SHA256SUMS.txt` file. The [install guide](docs/INSTALL.md) covers
verification, what Install and Uninstall change on disk, where settings live, and how to
remove everything.

> **Status:** 0.1.0, the first public build. Settings and behavior can still change
> between releases. [What comes next](ROADMAP.md).

## Keyboard shortcuts

| Action                                   | Keys                                        |
| ---------------------------------------- | ------------------------------------------- |
| Focus search                             | `/` or `Ctrl+F`                             |
| Move focus between search, list, detail  | `Tab` / `Shift+Tab`                         |
| Move selection                           | `↑` / `↓` (`PgUp` / `PgDn` by 8, `Home` / `End`) |
| Cycle styles                             | `←` / `→`                                   |
| Add or remove favorite                   | `Space`                                     |
| Install or uninstall selected font       | `Enter` or `Ctrl+I`                         |
| Edit sample text                         | `Ctrl+E` or `F2`                            |
| Change specimen size by 4 px             | `+` / `-` or `Ctrl++` / `Ctrl+-`            |
| Copy CSS                                 | `Ctrl+C` (not while search has focus)       |
| Add fonts / add folder                   | `Ctrl+O` / `Ctrl+Shift+O`                   |
| Rescan the library                       | `F5`                                        |
| Settings                                 | `Ctrl+,`                                    |
| Clear search, leave field, back to all   | `Esc`                                       |
| Edit search text (native edit control)   | Standard Windows editing, `Ctrl+A/C/V/X/Z`  |

In dialogs, `Tab` and `Shift+Tab` move focus, `Enter` or `Space` activates the focused
choice, arrows move between choices, and `Esc` cancels. Destructive confirmations open
with **Keep** focused.

## Command line

```text
UnforgettableType.exe [options] [font file or folder ...]

  --screenshot <path>       Save a window screenshot and exit
  --screenshot-delay <ms>   Wait before taking the screenshot (default 1200)
  --dark                    Use the dark theme for this launch
  --light                   Use the light theme for this launch
  --english                 Use English for this launch
  --spanish                 Use Spanish for this launch
  --select <family>         Select a font family once the library is ready
  --help                    Show this message
  --version                 Show the version
```

Paths on the command line are added to the library like files dropped on the window.
`--dark`, `--light`, `--english` and `--spanish` apply to that launch only and do not
overwrite saved preferences. Screenshot runs do not save settings.

## Build from source

Requirements:

- Windows 10 or newer (x64).
- Visual Studio 2022 Build Tools with the **Desktop development with C++** workload
  (MSVC v14.4x), CMake 3.25+ and Ninja.
- PowerShell 5.1+.

Nothing has to be downloaded: the interface typeface, icons and mark are committed.

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
```

The executable is written to `build\release\bin\UnforgettableType.exe`; Debug builds go to
`build\debug\bin`. To package the portable ZIP and its checksums:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1
```

Artifacts are written to `dist`. Pushing a version tag runs the release workflow, which
checks that the tag, `CMakeLists.txt` and `CHANGELOG.md` agree, builds, tests, packages the
ZIP, writes `SHA256SUMS.txt` and publishes a GitHub release with the changelog section as
its notes. See [docs/RELEASING.md](docs/RELEASING.md).

## Project layout

| Path                 | What lives there                                                        |
| -------------------- | ----------------------------------------------------------------------- |
| `src/app`            | Entry point, command line, main window, dialogs.                        |
| `src/ui`             | Direct2D renderer, theme tokens, geometry, title bar, icons.            |
| `src/core/fonts`     | Font enumeration, loose-file collections, metadata, CSS, per-user install. |
| `src/core/storage`   | `settings.ini` read and write.                                          |
| `src/core/text`      | Localization (`core::tr`), UTF-8 and numeric formatting.                |
| `src/platform`       | System theme and Win32 error helpers.                                   |
| `tests`              | CTest suite covering the core logic.                                    |
| `assets`             | Embedded Manrope fonts (with OFL) and application mark/icon.            |
| `scripts`            | Build, package and documentation checks.                                |
| `docs`               | Architecture, install guide, decision log, release process, screenshots. |

More detail in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Contributing

Bug reports, failing font files and pull requests are welcome. Start with
[CONTRIBUTING.md](CONTRIBUTING.md); the [roadmap](ROADMAP.md) explains what is planned and
why. This project follows the [Contributor Covenant](CODE_OF_CONDUCT.md).

Two rules matter more than any other:

1. **No fabricated data.** Never invent a font count, a style, an axis, a metadata value or
   a state. Loading, empty and error states must be real.
2. **Never block the UI thread.** Scanning installed fonts and loose files, building
   collections, and installing or uninstalling fonts run on workers.

## Security

Unforgettable Type opens untrusted font files through Windows DirectWrite and writes to
your per-user fonts folder and registry when you confirm an install or uninstall. Please
report vulnerabilities privately; see [SECURITY.md](SECURITY.md).

## License

Unforgettable Type is free software under the **MIT License** ([LICENSE](LICENSE)).
Copyright (C) 2026 iyesska.

Third-party components keep their own licenses: Manrope is under the SIL Open Font License
1.1 ([assets/fonts/OFL.txt](assets/fonts/OFL.txt)). Windows system libraries (Direct2D,
DirectWrite, Windows Imaging Component, Win32) are part of the operating system.

## Acknowledgments

- [Manrope](https://github.com/sharanda/manrope) by Mikhail Sharanda for the interface
  typeface.
- The DirectWrite team for the font APIs that make real specimens possible without a
  rendering engine of our own.
- Everyone who reports a font that opens, installs or displays incorrectly.
