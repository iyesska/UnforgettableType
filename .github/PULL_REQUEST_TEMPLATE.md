## What does this change?

<!-- One or two sentences. Link the issue it closes, if there is one. -->

Closes #

## Why?

<!-- The problem this solves. If it is a bug, what was the wrong behaviour? -->

## How was it tested?

<!--
Be specific: which build, which Windows version, which fonts. For UI changes include a
screenshot or a short recording. For Install/Uninstall changes say which disposable font
family you used and confirm its files and registry values were cleaned up.
-->

- [ ] `scripts\build.ps1 -Configuration Release -Test` passes
- [ ] Tried it on a real window with real font files
- [ ] Updated `CHANGELOG.md` under `Unreleased` (user-visible changes only)

## Checklist

- [ ] No fabricated data: loading, empty and error states reflect reality.
- [ ] No font enumeration, folder scanning or install work on the UI thread.
- [ ] Per-user Install/Uninstall still writes only under `HKCU` and `%LOCALAPPDATA%\Microsoft\Windows\Fonts`.
- [ ] User-visible strings go through `core::tr` (English key, Spanish translation added).
- [ ] Colors and metrics come from the theme and `ui_geometry.h`; Manrope is the only interface typeface.
- [ ] The change is focused; unrelated refactors are separate pull requests.

## Screenshots or recordings

<!-- Drag files here. Delete this section if it does not apply. -->
