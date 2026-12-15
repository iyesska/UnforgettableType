# Security policy

## Supported versions

Unforgettable Type is in the 0.1.x series. Security fixes land on the latest release; older
builds are not patched.

| Version | Supported |
| ------- | --------- |
| 0.1.x   | Yes       |
| < 0.1   | No        |

## Reporting a vulnerability

Please **do not open a public issue**.

Report privately through GitHub Security Advisories:

<https://github.com/iyesska/UnforgettableType/security/advisories/new>

Include, as far as you can:

- The version (`UnforgettableType.exe --version` or the release file name) and your Windows
  build (`winver`).
- The component involved (loose-file scanning, font preview, per-user install or uninstall,
  settings parsing, screenshot command line, release archive).
- Steps to reproduce, and the impact you believe it has.
- A font file if the issue needs one. Say whether it can be shared publicly.

You can expect an acknowledgement within a few days and a status update once the report is
reproduced. If the issue is confirmed, a fix and a release follow, and you are credited in
the advisory unless you ask not to be.

## Scope

Unforgettable Type reads untrusted local font files and, when the user confirms it, changes
the current account's font registration. The parts worth attacking are:

- **Font parsing**: loose TTF, OTF, TTC and OTC files and the installed font table are parsed
  by Windows DirectWrite. A malformed font must not crash the app or execute code. Issues
  that live in DirectWrite or the Windows font stack itself should also be reported to
  Microsoft, but tell us so we can update how the app calls it and document any mitigation.
- **Path handling**: files and folders from the command line, drag and drop, the Add fonts
  and Add folder dialogs, and the recursive folder scan. No path traversal, no writes to
  chosen font files, no unbounded recursion or scanning (depth and file count are capped).
- **Per-user install and uninstall**: registry writes are limited to
  `HKEY_CURRENT_USER\Software\Microsoft\Windows NT\CurrentVersion\Fonts`, and font files are
  written or deleted only inside `%LOCALAPPDATA%\Microsoft\Windows\Fonts`. Uninstall must
  refuse any file outside that folder, must not follow a path crafted to escape it, and
  must not delete a different file whose name merely collides. No elevation, no `HKLM`, no
  `C:\Windows\Fonts`.
- **Settings**: parsing `%LOCALAPPDATA%\UnforgettableType\settings.ini`. A corrupt or hostile
  file must fall back to defaults, not crash or write outside the expected locations.
- **Command line and screenshots**: `--screenshot <path>` writes one PNG to the path the
  user supplied; it must not overwrite unrelated files on its own or be steerable by a font
  file.
- **Release archive**: the portable ZIP should contain only the documented files and be
  verifiable against `SHA256SUMS.txt`.

## Out of scope

- Crashes that require editing the settings file by hand, replacing the executable or
  running a tampered build.
- Denial of service from adding an extremely large folder or font file on purpose; the scan
  is bounded, and a user can remove the source from `settings.ini`.
- Issues that require an attacker to already have code execution as the same user.
- Malicious fonts that only misrender or mislabel themselves in harmless ways (wrong
  metadata, odd style names) unless they crash or corrupt data.
- Vulnerabilities in Windows components that are already fixed by an update; report them so
  the project can note a required Windows version.

## Design commitments

- No telemetry, no analytics, no network requests.
- No elevation and no writes outside the current user's profile and `HKCU`.
- Loose font files and installed system fonts are never modified, moved or deleted by
  browsing, previewing, copying CSS or favoriting them.
- Install and Uninstall state their exact scope; Uninstall opens with **Keep** focused, lists
  what will be deleted, and reports files it could not delete instead of claiming success.
