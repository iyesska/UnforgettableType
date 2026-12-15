# Releasing

The release workflow builds, tests, packages and publishes from a tag. A release is a
version bump, a changelog section and a tag; everything after that is automated except the
Scoop manifest.

## Before tagging

1. **Bump the version** in `CMakeLists.txt`:

   ```cmake
   project(UnforgettableType VERSION 0.2.0 LANGUAGES CXX)
   ```

2. **Add the changelog section** as the first entry of `CHANGELOG.md`:

   ```markdown
   ## 0.2.0 - 2026-01-15

   - What changed, in the user's terms.
   ```

   The workflow copies this section into the GitHub release notes and fails if the version
   has no section.

3. **Build, test and package locally**, so a packaging problem is caught before the tag:

   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
   powershell -ExecutionPolicy Bypass -File scripts\check-docs.ps1
   powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
   ```

   `package.ps1` writes `dist\UnforgettableType-<version>-portable-x64.zip` and
   `dist\SHA256SUMS.txt`. Check `UnforgettableType.exe --version` and a real
   `--screenshot` run from the staged folder before tagging.

4. **Check the documentation** that mentions the version or the download names:
   `README.md`, `docs/INSTALL.md`, `docs/RELEASING.md`.

## Tag and publish

```powershell
git add CMakeLists.txt CHANGELOG.md
git commit -m "Release 0.2.0"
git tag v0.2.0
git push origin main --tags
```

The tag starts the `Release` workflow: it checks that the tag, `CMakeLists.txt` and
`CHANGELOG.md` agree, builds Release, runs the tests, packages the portable ZIP, writes the
checksums and publishes the GitHub release with the changelog section as its body.

Verify on the release page:

- `UnforgettableType-<version>-portable-x64.zip`
- `SHA256SUMS.txt`

Download the ZIP and check its hash against `SHA256SUMS.txt`; a truncated upload is rare
but silent. The archive should contain `UnforgettableType.exe` at its root, alongside
`README.md`, `CHANGELOG.md`, `LICENSE` and `licenses\Manrope-OFL.txt`.

Never move or rewrite a published tag. If a build is wrong, bump the patch version and
release again; package managers and users cache by version.

## Scoop

The bucket lives at [iyesska/scoop-bucket](https://github.com/iyesska/scoop-bucket).
Update `bucket/unforgettabletype.json` after the GitHub release exists:

- `version` to the new version,
- `architecture.64bit.url` and `hash` to the new portable ZIP and its SHA-256,
- keep `checkver` and `autoupdate` so the next update can be verified.

Or, in a clone of the bucket, run `scoop checkver -u unforgettabletype`: it reads the latest
GitHub release, rewrites the version, URL and hash from the release's `SHA256SUMS.txt`, and
leaves the change for review.

```powershell
git -C ..\scoop-bucket add bucket/unforgettabletype.json
git -C ..\scoop-bucket commit -m "Add Unforgettable Type 0.1.0"
git -C ..\scoop-bucket push
```

The bucket's CI validates every manifest against the Scoop schema. When Scoop is available,
install from the manifest once to confirm the URL and hash work:

```powershell
scoop install .\bucket\unforgettabletype.json
scoop uninstall unforgettabletype
```

There is no winget manifest for Unforgettable Type yet. If one is added later, record the
submitted files and update steps in this section.

## After the release

- Close the issues the release fixes, referencing the version.
- If the release changed the supported font formats, install behavior or the settings
  file, update the roadmap, `docs/INSTALL.md`, `docs/DECISIONS.md` and the README's status
  note.
- Check that the README screenshots still match the current window; regenerate them with
  `--screenshot` when the layout changed.
