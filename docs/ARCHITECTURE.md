# Architecture

Unforgettable Type is a single native Win32 executable. There is no runtime, no web view
and no scripting layer: the window, the Direct2D renderer, the DirectWrite font work and
the installer logic all live in one process.

## Layers

```
src/app        WinMain, command line, main window (created, actions, layout, paint), dialogs
src/ui         Direct2D renderer, theme tokens, shared geometry, icons, title bar
src/core       Font scanning and metadata, loose-file collections, CSS, per-user install,
               settings, localization, text helpers
src/platform   System theme, Win32 error formatting
tests          CTest suite covering the core
```

`app` owns the window and moves data between the parts. `ui` only draws and lays out; `core`
does font and storage work and is what the unit tests cover. Header-only interfaces sit next
to their implementations (`font_library.h`, `font_install.h`, `font_collection.h`).

## Threading model

- **UI thread** owns the window, the Direct2D render target, input, selection, settings and
  dialog state. It does not enumerate fonts, parse font files, walk loose-file folders or
  copy/delete font files.
- **Font scan worker** (`core::FontLoader`): one background thread that waits for a
  `ScanRequest` (loose sources plus interface language), builds a complete `FontLibrary`
  with its own DirectWrite factory — including the system and loose-file collections the UI
  adopts — and posts a completion message to the window. Requests carry a generation number;
  results from an outdated scan are discarded when they arrive, and a newer request or
  shutdown sets a cancel flag checked while walking folders and enumerating collections, so
  a refresh or source change never flashes stale fonts. If requests pile up, the newest one
  wins.
- **Action worker**: Install and Uninstall run on a short-lived thread. While it is busy the
  action button is disabled; completion is posted back to the window, which updates the
  status line, shifts favorite keys between the loose and installed identities, and starts
  a rescan.
- **Rendering** happens only on the UI thread during `WM_PAINT`. Specimen layout,
  measurement and glyph-coverage checks use DirectWrite on the UI thread against collections
  already built by the worker.

The window appears before the font scan finishes, showing `Reading fonts…`; the list fills
in when the worker reports back.

## Rendering

- Direct2D `ID2D1HwndRenderTarget` for shapes and text; DirectWrite for all text layout,
  including the specimen and its coverage check.
- Manrope (Regular, Medium, SemiBold, Bold, ExtraBold) is embedded as resources and loaded
  as private in-memory fonts, so the interface never depends on fonts installed on the
  machine. The application mark is embedded for the title bar; icons are vector strokes
  drawn by `ui::draw_icon` from `src/ui/rendering/icons.cpp`.
- Custom borderless chrome: the title bar paints the mark, the tracked `UNFORGETTABLE TYPE`
  wordmark and the caption buttons itself; the rest of the window is laid out from shared
  metrics in `src/ui/ui_geometry.h`.
- Colors come from `src/ui/theme` (`Theme`): dark, light and system themes. Components ask
  the theme for tokens; they do not hard-code colors.
- Layout is computed in DIP and scaled by the monitor DPI (`WM_DPICHANGED` recreates the
  render target and relayouts). The minimum window size is 900 x 600 DIP.
- The window is split into a sidebar (library filters and actions), toolbar (search, sample
  text, settings), font list, detail pane (specimen, size slider, style chips, variable
  axes, metadata) and action bar (install/uninstall, copy CSS, reveal, favorite) above a
  status bar.
- Dialogs are separate modal windows drawing their own chrome while keeping a native edit
  control for text entry. The toolbar search field is also a native `EDIT` child control
  (Manrope via GDI, themed through `WM_CTLCOLOREDIT`, with a localized cue banner), so
  selection, clipboard, IME and autocomplete behave like standard Windows editing while the
  window keeps its shortcuts through a subclass procedure. Destructive confirmations open
  with the cancel/keep button focused; `Enter` activates the focused button, `Tab` cycles,
  `Esc` cancels.

## Font pipeline

| Concern                  | Path                                                                                  |
| ------------------------ | ------------------------------------------------------------------------------------- |
| Installed fonts          | `IDWriteFactory::GetSystemFontCollection`, enumerated family by family                |
| Loose files              | `IDWriteFactory5::CreateFontSetBuilder` + `IDWriteFontSetBuilder1::AddFontFile`, then `CreateFontCollectionFromFontSet` |
| Source expansion         | `expand_font_sources`: files and recursive folders (.ttf, .otf, .ttc, .otc), bounded at 4000 files and depth 8, deduplicated by case-insensitive path |
| Styles                   | `IDWriteFontFamily::GetFont`; faces with `GetSimulations() != DWRITE_FONT_SIMULATIONS_NONE` are skipped, then sorted by weight, style, stretch and name |
| Paths and metadata       | `IDWriteFontFace3::GetFontFaceReference` → `IDWriteFontFile` → `IDWriteLocalFontFileLoader`; informational strings for foundry, designer, version, license, copyright, trademark, full name and PostScript name |
| Variable axes            | `IDWriteFontFace5::HasVariations` → `IDWriteFontResource` axis count, ranges, default values and localized axis names |
| Per-user detection       | A system family is removable from the app only when every variant file lives inside `%LOCALAPPDATA%\Microsoft\Windows\Fonts` |
| CSS                      | `build_font_css`: `@font-face` per style with `local()`, weight, style, stretch and `display: swap`, a percent-encoded `file:` URL only for loose single-file fonts (not installed families or `.ttc`/`.otc`), plus `.specimen` |
| Specimen and glyph check | `Renderer::draw_specimen`; `specimen_covers_all/any` map the visible code points through `IDWriteFontFace::GetGlyphIndices` to detect missing glyphs |
| Screenshot               | `PrintWindow(PW_CLIENTONLY \| PW_RENDERFULLCONTENT)` with a `BitBlt` fallback, encoded to PNG through WIC |

Names prefer the interface language locale (`es-es` or `en-us`), then the user's Windows
locale, then English. Families are sorted case-insensitively; a system family and a loose
family with the same name keep distinct identities (`s:<lowercase name>` and
`f:<lowercase name>`).

## Per-user install and uninstall

Install (`install_family_for_user`):

1. Copy each variant file into `%LOCALAPPDATA%\Microsoft\Windows\Fonts`, reusing an
   identical file that is already there and never overwriting a different one.
2. Register each file under
   `HKEY_CURRENT_USER\Software\Microsoft\Windows NT\CurrentVersion\Fonts` with the full
   name and `(TrueType)` or `(OpenType)` suffix.
3. Load the files with `AddFontResourceExW` and broadcast `WM_FONTCHANGE`.

Existing registry value names are never overwritten: a conflicting value gets a numeric
suffix, and a value already pointing at the same file is left alone. If any step fails,
only the registry values written, resources loaded and files copied by this call are rolled
back before the error is returned to the UI; earlier installs stay untouched.

Uninstall (`uninstall_family_for_user`) refuses anything that is not a per-user family. It
unloads the session font resources with `RemoveFontResourceExW` **before** deleting the
matching registry values (deleting the registry first lets Windows reload the per-user table
and the faces stay visible to DirectWrite until later), then deletes the files and
broadcasts `WM_FONTCHANGE`. Registry values are matched by full path or bare file name;
registry open/delete failures and files that cannot be deleted are reported instead of
claiming success.

## Settings

Settings live in `%LOCALAPPDATA%\UnforgettableType\settings.ini`, a UTF-8 text file with
three sections:

- `[app]` — `theme`, `language`, `preview_text`, `specimen_size`, `maximized`,
  `window_x`, `window_y`, `window_width`, `window_height`.
- `[loose]` — one `source=<path>` line per added file or folder.
- `[favorites]` — one `key=s:<name>` or `key=f:<name>` line per favorite.

Unknown keys and malformed lines are ignored, and a missing or unreadable file falls back
to defaults. `preview_text` is stored as a quoted, escaped value so outer spaces, quotes and
line breaks survive a round trip; legacy unquoted values still load trimmed. The file is
written to a temporary file next to it and swapped into place with `MoveFileExW` so a crash
cannot leave a half-written file. It is saved on close and whenever an action changes it.
Screenshot runs never save settings; `--dark`, `--light`, `--english` and `--spanish` apply
to one launch only.

## Tests and smoke check

One CTest target, `ut_core`, links the core sources and checks UTF-8 and path helpers,
localization, source expansion and scan cancellation, per-user install/uninstall against a
scratch folder and test registry subkey (including rollback), CSS output and settings
round-trips. CI builds Release, runs the tests, launches the app with
`--screenshot` and checks that it exits cleanly and writes a PNG.

## Build

CMake 3.25+ with Ninja and MSVC (C++23, `/W4`). `scripts/build.ps1` configures, builds and
optionally runs the tests; `scripts/package.ps1` stages the portable build and writes the
ZIP plus `SHA256SUMS.txt`. There are no runtime dependencies to download; the exe links
only Windows system libraries.
