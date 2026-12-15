# Project rules

Unforgettable Type is a native C++23 font manager and type specimen for Windows: Win32,
Direct2D, DirectWrite, WIC for screenshots, CMake/Ninja. No Electron, Chromium or JavaScript
runtime, and no fabricated data or controls that do nothing.

## UI work

Before changing any pixel, follow the Unforgettable design system shared with
UnforgettableView: Manrope is the only interface typeface (embedded fonts, no Segoe UI, no
icon fonts, no emoji), colors come from `src/ui/theme` (`Theme` tokens), shared metrics
from `src/ui/ui_geometry.h`, icons from `src/ui/rendering/icons.*` drawn through
`ui::draw_icon`, and user-visible strings from `core::tr`. If a local copy of the design
skill exists at `.opencode/skills/unforgettable-design/SKILL.md`, it is the authority; the
`.opencode/` directory is local-only and never committed.

- Add the English key and its Spanish translation in
  `src/core/text/localization.cpp` in the same change.
- Dialogs are modal: `Tab`/`Shift+Tab` cycle, `Enter`/`Space` activate the focused control,
  `Esc` cancels, and destructive confirmations open with the safe choice (**Keep**)
  focused.
- Render only real data: no placeholder counts, styles, axes or metadata. Loading, empty,
  no-result and error states must be distinct and honest.

## Font work

- Font enumeration and loose-file collection run on the `core::FontLoader` worker. The UI
  thread never walks font folders, builds DirectWrite collections or copies font files.
- Synthetic faces (`GetSimulations() != DWRITE_FONT_SIMULATIONS_NONE`) are skipped so style
  lists match what the family actually ships.
- Specimens must be the real face. If the selected face lacks glyphs for the text, the list
  falls back to Manrope and the specimen says so; never silently substitute another font.
- Per-user install only: copy into `%LOCALAPPDATA%\Microsoft\Windows\Fonts`, register under
  `HKCU\Software\Microsoft\Windows NT\CurrentVersion\Fonts`, `AddFontResourceExW`, then
  broadcast `WM_FONTCHANGE`. Never overwrite a different existing file; roll back on
  failure.
- Uninstall only families whose files all live in the per-user fonts folder. Unload with
  `RemoveFontResourceExW` before deleting registry values and files, then broadcast. See
  `docs/DECISIONS.md`.
- Never elevate, never write to `C:\Windows\Fonts` or `HKLM`, never call the network.

## Verification

Build with `powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test`.
Use `--screenshot <path>` (plus `--dark`/`--light`, `--english`/`--spanish`,
`--select <family>`) for visual checks on a real window; screenshot runs never save
settings. When testing Install/Uninstall, use a disposable font family and clean up its
files and registry values afterwards. Run `scripts\check-docs.ps1` after editing
documentation, and keep `.opencode/`, `build/` and `dist/` out of git.
