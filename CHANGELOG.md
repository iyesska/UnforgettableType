# Changelog

Notable changes to Unforgettable Type. Versions follow semantic versioning.

## Unreleased

### Fixed

- Font scan now builds the installed and loose DirectWrite collections on the worker thread
  and returns them with the library, so the UI thread never enumerates fonts or builds
  collections.
- Cancelling or superseding a scan stops the worker cooperatively while walking folders and
  enumerating families instead of only discarding the finished result.
- Per-user install rollback only removes registry values, loaded resources and files created
  by the failed call, and never overwrites an existing registry value; uninstall now reports
  registry failures and matches values that store a bare file name.
- Copy CSS fixes UNC and extended-length paths, emits `font-stretch`, keeps installed
  families and `.ttc`/`.otc` collections `local()`-only, and sanitizes CSS comments and
  quoted strings.
- The search field is now a themed native Windows edit control with a localized cue banner,
  restoring native selection, clipboard, IME and autocomplete behavior while keeping the
  window shortcuts.
- `settings.ini` writes atomically through a temporary file, and `preview_text` preserves
  leading/trailing spaces, quotes, backslashes and line breaks across a round trip.

### Changed

- New **Ut** logo across the application icon, title bar mark (dark ink on light theme,
  white and silver on dark theme), README and documentation screenshots.

## 0.1.0 - 2026-12-15

First public build. A native font manager and type specimen for Windows.

### Library

- Installed Windows fonts are enumerated with DirectWrite on a background worker, so the
  window paints before the font table has finished loading.
- Loose TTF, OTF, TTC and OTC files and folders are added with **Add fonts**, **Add folder**,
  drag and drop or command-line paths, and previewed through a DirectWrite font set without
  installing them. Folder scans stop at a bounded depth and file count.
- Filters for **All fonts**, **Installed**, **Font files** and **Favorites**, each with a
  live count; favorites and added sources persist in `settings.ini`.
- Search across family name, foundry, designer, style name and full name.
- The list draws each family name in its own typeface when the face has glyphs for it;
  icon and symbol fonts fall back to the interface typeface instead of replacement boxes.
- Files Windows cannot parse are reported in the status bar instead of being listed.

### Specimen and metadata

- A live specimen drawn in the selected family and style, with editable sample text and a
  20–120 px size slider.
- Style chips list the real faces the family ships; synthetic oblique and bold entries that
  DirectWrite invents are left out.
- Variable-font axes (weight, width, slant, optical size, italic and custom axes) show
  their localized names, ranges and default values when the face exposes them.
- Metadata rows for source, foundry, designer, version, license and file path come from the
  font's own informational strings.
- When the selected face has no glyphs for the sample, the specimen says so rather than
  drawing a row of empty boxes.

### Output and per-user font management

- **Copy CSS** copies one `@font-face` rule per style — a `local()` reference, the file URL
  with its format, weight, style and `font-display: swap` — plus a `.specimen` helper rule.
- **Reveal in Explorer** opens the selected font's folder and highlights the file.
- **Install** copies a loose family into `%LOCALAPPDATA%\Microsoft\Windows\Fonts`, registers
  it under `HKCU\Software\Microsoft\Windows NT\CurrentVersion\Fonts`, loads it with
  `AddFontResourceExW` and broadcasts `WM_FONTCHANGE`. No elevation is requested and other
  accounts are unaffected. The confirmation names the family and the scope.
- **Uninstall** is offered only for families whose files all live in the current account's
  fonts folder. It unloads the session font resource before removing the registry values
  and files, broadcasts the change, and confirms first with **Keep** focused. Errors are
  reported without claiming success.

### Interface and automation

- Custom-drawn Win32 window with Direct2D and DirectWrite; Manrope is the only interface
  typeface. Shared geometry and theme tokens follow the Unforgettable design system.
- Dark, light and system themes; English, Spanish and system-language interface with
  localized font metadata where the font provides it.
- Keyboard operation for every action in the main window: focus cycling, list navigation,
  style cycling, favorites, size changes, install and uninstall, dialogs, settings, sample
  text, adding fonts and refreshing. Modal dialogs trap focus, submit with `Enter`, cancel
  with `Esc` and move between choices with the arrow keys.
- Command line: `--screenshot`, `--screenshot-delay`, `--dark`, `--light`, `--english`,
  `--spanish`, `--select <family>`, `--help` and `--version`. Screenshot runs exit on their
  own and never save settings.
- Per-monitor DPI awareness and an embedded application manifest, icon and version
  resource.

### Packaging and documentation

- Portable ZIP (`UnforgettableType-<version>-portable-x64.zip`) with `SHA256SUMS.txt` on
  every release, built by GitHub Actions from a version tag after the tests and a window
  smoke test pass.
- Core test suite covering path and source expansion, CSS output, install/uninstall guards,
  settings round-trips, localization and formatting.
- Documentation set: install guide, architecture, decision log, releasing guide,
  contribution guide, code of conduct and security policy. README replaced by a user-facing
  overview with real screenshots.

### Notes and known limitations

- Windows 10 or newer, x64. Source is licensed under the MIT License.
- There is no installer in this release; use the portable ZIP. Settings live in
  `%LOCALAPPDATA%\UnforgettableType\settings.ini`, so the portable build is not fully
  self-contained yet.
- After a loose family is installed for the account, the loose files stay listed under
  **Font files** next to the installed copy.
- Fonts installed machine-wide or under `C:\Windows\Fonts` cannot be removed from the app.
- A UI Automation provider is not implemented yet; keyboard operation is complete, but
  screen-reader exposure is not claimed.
