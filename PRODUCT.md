# Product

<!-- unforgettable:product-schema 1 -->

## Platform

windows

## Stack

C++23, Win32, Direct2D, DirectWrite, Windows Imaging Component (PNG screenshots), CMake,
Ninja. A native Win32 application; no Electron, Chromium or JavaScript runtime.

## Users

Windows 10 and Windows 11 users who work with type: designers and developers checking
which fonts are installed and which styles a family really ships, people evaluating a
downloaded TTF, OTF, TTC or OTC file before installing it, and anyone who wants a specimen,
the font's own metadata or `@font-face` rules without opening a browser-based tool or a
design suite. They value keyboard control, low resource use, local-only files and a calm,
legible workspace. The first release targets x64 Windows.

## Product Purpose

Unforgettable Type is a native font manager and type specimen. It lists the fonts Windows
knows and the loose font files the user adds, draws every specimen in the actual typeface,
and reports what the font itself declares: styles, foundry, designer, version, license and
variable axes. A loose family can be installed for the current Windows account and
uninstalled from the same window. Success means a downloaded font can be judged without
being installed, the specimen never pretends to be a face that cannot render the sample,
and every file or registry change is named before it happens.

## Positioning

The focus of a specimen tool wrapped in a quiet Windows-native shell: DirectWrite renders
the real faces, the interface has one Manrope-based visual system, and nothing is uploaded,
indexed or synchronized. Where Windows Settings stops at "install" and web font tools start
by uploading a file, Unforgettable Type opens the local file or installed family in place,
shows what is inside it and offers one explicit, reversible-for-the-user install action.

## Operating Context

Everyday type work on Windows: opening the app to browse installed families, adding a
folder of downloaded fonts to judge them side by side, typing a phrase in the specimen,
stepping through style chips and sizes, reading metadata and variable axes, copying CSS
into a project, marking favorites, installing a chosen family for the current account,
uninstalling a family installed there earlier, and revealing the font file in Explorer.
Fonts arrive from the library scan, the Add fonts and Add folder actions, drag and drop,
or paths on the command line. Everything stays local.

## Capabilities and Constraints

First release scope: system font enumeration through DirectWrite; loose TTF, OTF, TTC and
OTC files and folders scanned up to a bounded depth and count; filters for All fonts,
Installed, Font files and Favorites with live counts; search across family name, foundry,
designer, style names and full names; a specimen drawn in the selected face and style;
editable sample text; 20–120 px specimen size; style chips with synthetic faces left out;
variable-axis details when the face exposes them; metadata rows from DirectWrite
informational strings; glyph-coverage checks so icon and symbol fonts do not render as
replacement boxes; Copy CSS with `@font-face` rules and a `.specimen` class; Reveal in
Explorer; per-user Install and Uninstall; dark, light and system themes; English, Spanish
and system-language interface; persisted settings; per-monitor DPI awareness; command-line
screening flags.

Constraints and explicit limits: per-user Install copies loose font files into
`%LOCALAPPDATA%\Microsoft\Windows\Fonts`, writes values under
`HKEY_CURRENT_USER\Software\Microsoft\Windows NT\CurrentVersion\Fonts`, loads them with
`AddFontResourceExW` and broadcasts `WM_FONTCHANGE`. Uninstall is offered only for
families whose files all live in that per-user folder; fonts installed machine-wide or in
`C:\Windows\Fonts` are never removed. No elevation, no writes outside the user profile and
`HKCU`, no telemetry, no network calls. A family added from a loose file stays listed under
Font files after it is installed for the account, alongside the installed copy; this
duplicate listing is a known limitation. No UI Automation provider is implemented yet;
keyboard operation is complete but screen-reader exposure is not claimed. The app views,
measures and installs fonts; it does not edit, convert or create them. Only a portable ZIP
is published; there is no installer yet.

## Brand Commitments

Product name: Unforgettable Type. Developer: iyesska. Part of the Unforgettable family
with UnforgettableView. Family slogan: "Everything in its place. Nothing in your way."
Product tagline: "Every typeface, up close." Official typeface: Manrope (embedded with its
OFL license); it is the only interface typeface. Minimalist premium direction; restrained
colour, precise spacing, consistent iconography. Wordmark: `UNFORGETTABLE TYPE`, tracked
uppercase in the title bar; the mark is the accent rounded tile with a white `T` and lives
in `assets/icons/`.

## Evidence on Hand

The product specification approved by iyesska. Real Windows system fonts and real loose
font files, plus disposable test families used during end-to-end Install and Uninstall
checks. Manrope font files under `assets/fonts/` with the SIL Open Font License. Mark and
icon assets under `assets/icons/`. Screenshots under `docs/screenshots/` captured from the
real window with `--screenshot`. No testimonials, benchmarks or invented screenshots.

## Product Principles

1. Show the real typeface: specimens render in the font itself, never in a silent
   substitute; a face without coverage says so.
2. Touch nothing silently: install and uninstall state their exact scope, destructive
   confirmations open with Keep focused, and nothing outside the user's profile changes.
3. Speed is felt: the window paints immediately and fonts are indexed on a worker.
4. Restraint over decoration: the specimen is the interface.
5. Native to Windows, not a web page in a frame.
6. Honest engineering: measured claims, explicit limitations, no mockups.

## Accessibility & Inclusion

Every action in the main window has a keyboard path: focus cycling between search, list
and detail, list navigation, style cycling, favorites, size changes, install and uninstall,
dialogs, settings, sample text and file actions. Theme (dark, light, system) and interface
language (English, Spanish, system) are switchable in the app and persisted. Layout is
per-monitor DPI aware and window chrome scales with the monitor DPI. A UI Automation
provider and a screen-reader pass are planned for a later release and are not claimed for
0.1.0.
