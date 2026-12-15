# Contributing to Unforgettable Type

Thanks for taking the time to help. This document covers the setup, the rules that matter
and the fastest way to get a change merged.

By participating you agree to the [Code of Conduct](CODE_OF_CONDUCT.md).

## Ways to help

- **Report a bug** with the exact version, Windows build, font file or family and steps. A
  font that reproduces the problem is worth more than a paragraph; say whether it can be
  shared publicly.
- **Report a font that looks wrong**: a missing style, a wrong style name, missing metadata,
  a variable font whose axes do not appear, a specimen that clips or refuses to draw.
- **Fix a bug** from the issue tracker, especially anything labelled `good first issue`.
- **Improve the docs**, translations or keyboard handling.
- **Test a build** on a Windows version, display scaling or font setup you have and report
  what you see. Screen-reader and high-contrast checks are especially useful, since those
  are still open work.

## Development setup

Requirements:

- Windows 10 or newer (x64).
- Visual Studio 2022 Build Tools with **Desktop development with C++** (MSVC v14.4x).
- CMake 3.25+ and Ninja (the Visual Studio CMake component ships both).
- PowerShell 5.1+.

```powershell
git clone https://github.com/iyesska/UnforgettableType.git
cd UnforgettableType
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
```

The build writes `build\release\bin\UnforgettableType.exe`. Debug builds go to
`build\debug\bin`. There are no external dependencies to fetch: Manrope, the mark and the
icons are committed or generated from code. `scripts\package.ps1` produces the portable ZIP
and `SHA256SUMS.txt` under `dist`.

## The two rules that are not negotiable

1. **No fabricated data.** Do not invent a font count, a style, an axis, a metadata value,
   a preview or a control that does nothing. Loading, empty and error states must reflect
   reality. A type tool that shows a style the font does not contain, or a specimen that is
   not the chosen face, is worse than no tool.
2. **Never block the UI thread.** Enumerating fonts, walking loose-file folders, building
   DirectWrite collections and copying or deleting font files run on workers. If your change
   does that work on the message loop, it will be sent back.

Additional constraints:

- **Per-user only.** Install and Uninstall write under `HKCU` and copy files into
  `%LOCALAPPDATA%\Microsoft\Windows\Fonts`. No elevation, no `HKLM`, no `C:\Windows\Fonts`,
  no overwriting an existing file that differs. The per-user path checks in
  `src/core/fonts/font_install.cpp` are the gate: do not loosen them.
- **Uninstall order matters.** Unload session resources before removing registry values;
  see [docs/DECISIONS.md](docs/DECISIONS.md) entry 7.
- **No telemetry, no network calls, no shell integrations** the user did not ask for. The
  app reads local fonts and writes its own settings (plus confirmed per-user font
  changes).
- **Destructive confirmations** state the real scope, open with the safe choice focused,
  let `Enter` activate the focused button and keep `Esc` as cancel.

## Code style

- C++23, four-space indent, 100-column soft limit, `snake_case` for functions and variables,
  `PascalCase` for types, trailing underscore on private members where the file already does
  it.
- Match the surrounding file. The codebase favors small free functions in anonymous
  namespaces, explicit ownership and no exceptions across module boundaries.
- User-visible strings go through `core::tr` with the English text as the key, so a missing
  translation falls back to English instead of hiding text. Spanish lives in
  `src/core/text/localization.cpp`; add the translation in the same change.
- Colors come from `src/ui/theme` (`Theme` tokens), shared metrics from
  `src/ui/ui_geometry.h`, icons from `src/ui/rendering/icons.cpp` via `ui::draw_icon`. Do not
  hard-code a color, a pixel metric or a new icon font. Manrope is the only interface
  typeface.
- Comments explain why, not what. Delete commented-out code.
- Do not commit anything under `.opencode/`, `build/` or `dist/`; they are local and ignored.

## Tests

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
```

Add a unit test for logic in `src/core`. Tests must not modify the real font registry or the
user's fonts folder; use temporary files or pure helpers. For UI changes, include a
screenshot in the pull request. `--screenshot <path>` waits for the library and writes the
window to a PNG before exiting, which is also how CI smoke-tests the app:

```powershell
.\build\release\bin\UnforgettableType.exe --dark --english --select Bahnschrift --screenshot shot.png
```

Because the screenshot run never saves settings, it is safe to run on your own machine.
Pass multi-word family names as one argument, for example `--select "Segoe UI"`.

## Pull requests

1. Open an issue first for anything larger than a bug fix or a small improvement, so we can
   agree on the approach before you spend time on it.
2. Keep the change focused. One concern per pull request; unrelated refactors go separately.
3. Write a clear description: what problem it solves, how you tested it, what font or
   Windows build you used, and what you could not test.
4. Update `CHANGELOG.md` under an `Unreleased` heading for user-visible changes.
5. Make sure `scripts\build.ps1 -Configuration Release -Test` and
   `scripts\check-docs.ps1` pass and the CI job is green.

Commit messages: short imperative subject line, then a body that explains the why. Example:

```
Unload per-user fonts before deleting their registry values

Deleting the HKCU value first makes Windows reload the per-user font
table, so RemoveFontResourceEx no longer unloads the face and the
family stays in DirectWrite until the next font change. Remove first,
then delete the values and files, then broadcast.
```

## Reporting security issues

Do not open a public issue for a vulnerability. Follow [SECURITY.md](SECURITY.md).

## License of contributions

By submitting a pull request you agree that your contribution is licensed under the MIT
License, the same license as the project.
