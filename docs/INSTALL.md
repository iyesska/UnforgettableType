# Installing Unforgettable Type

Unforgettable Type runs on Windows 10 or newer, x64. It uses the DirectWrite, Direct2D and
Windows Imaging Component libraries that ship with Windows; there is nothing else to
install or download next to the executable.

Every download is on the
[releases page](https://github.com/iyesska/UnforgettableType/releases).

## Which download

| Build    | File                                           | Use it when                                      |
| -------- | ---------------------------------------------- | ------------------------------------------------ |
| Portable | `UnforgettableType-<version>-portable-x64.zip` | Always, for now: there is no installer yet.      |

## Portable

1. Unzip the archive anywhere you can write, for example `D:\Tools\UnforgettableType`.
2. Run `UnforgettableType.exe`.

The ZIP needs no installer and no registry entries to start. It contains the executable,
this project's README, changelog and license, and the Manrope OFL license under
`licenses\`.

One caveat: settings are written to `%LOCALAPPDATA%\UnforgettableType\settings.ini`, so the
portable build is shareable but not self-contained — two copies of the app on the same
account share preferences. A settings file next to the executable is on the
[roadmap](../ROADMAP.md). Fonts you install for your account from the app are stored in
`%LOCALAPPDATA%\Microsoft\Windows\Fonts`, outside the unzipped folder.

## Package managers

### Scoop

The author's bucket carries the portable build:

```powershell
scoop bucket add iyesska https://github.com/iyesska/scoop-bucket
scoop install unforgettabletype
```

`scoop update unforgettabletype` picks up new releases after the bucket is updated.

There is no winget manifest for Unforgettable Type yet.

## Verify the download

Each release includes `SHA256SUMS.txt`. Compare it with the file you downloaded:

```powershell
$file = '.\UnforgettableType-<version>-portable-x64.zip'
(Get-FileHash $file -Algorithm SHA256).Hash.ToLower()
Select-String -Path .\SHA256SUMS.txt -Pattern ([IO.Path]::GetFileName($file))
```

The two hashes must match. The same value appears in the Scoop manifest, so a package
manager install verifies it for you.

The executable is not code-signed. Windows SmartScreen may show **Windows protected your
PC** for a new release; choose **More info → Run anyway** after checking the hash, or build
from source. A code-signing certificate is a paid subscription, so the published hashes are
the current guarantee that the file is the one this repository built.

## Installing fonts for your account

Unforgettable Type can install a loose font file for your Windows account without
administrator rights, and remove it again later.

- **Install** appears for a family that comes from **Font files**. After you confirm, the
  app copies each style file into `%LOCALAPPDATA%\Microsoft\Windows\Fonts`, registers it
  under `HKEY_CURRENT_USER\Software\Microsoft\Windows NT\CurrentVersion\Fonts`, loads it in
  the current session and tells Windows the font table changed. No elevation is requested
  and other accounts on the PC are untouched. If a file with the same name already exists
  in the user fonts folder, the app reuses it only when its contents are identical;
  otherwise it picks a new name instead of overwriting anything.
- **Uninstall** appears only for families whose files all live in that per-user fonts
  folder. It unloads the fonts from the session, removes their registry values, deletes the
  files and broadcasts the change. The confirmation opens with **Keep** focused, and the
  app cannot restore files after deleting them. Other applications using the family fall
  back to another typeface.
- Fonts installed for all users on the PC, or stored under `C:\Windows\Fonts`, are shown as
  **System font** and cannot be removed from the app.
- After installing a loose family, its original files remain in the library under
  **Font files** next to the installed copy under **Installed** and **All fonts**. Removing
  the loose source is on the [roadmap](../ROADMAP.md).

Uninstalling the app itself does not remove fonts you installed for your account; remove
them in the app first if you no longer want them.

## Upgrading

- **Portable:** unzip the new archive over (or instead of) the old folder. Settings, added
  sources, favorites and fonts installed for your account are kept.
- **Scoop:** `scoop update unforgettabletype`.

## Uninstalling

Delete the folder you unzipped. If you installed fonts for your account from the app and
want them gone, uninstall them in the app before deleting it. To reset preferences as well,
delete `%LOCALAPPDATA%\UnforgettableType` — it holds only `settings.ini`.

## If something goes wrong

- Open an issue with the version from `UnforgettableType.exe --version`, your Windows build
  (`winver`), the font file or family involved and the steps to reproduce. A font file that
  reproduces the problem is the fastest path to a fix; say whether it can be shared
  publicly.
- Report vulnerabilities privately through
  [GitHub Security Advisories](https://github.com/iyesska/UnforgettableType/security/advisories/new),
  not in a public issue.
