# Roadmap

This is the direction the project is heading, not a promise of dates. Things move faster
when someone reports a real font file that misbehaves; issues with the font, its source and
a reproduction are the strongest input.

## Now — 0.1.x

- **Stability.** Fix crashes, wrong style lists, inaccurate metadata, specimen layout
  problems and settings that do not survive a restart.
- **Honest install flow.** Tighten the per-user Install and Uninstall path, cover partial
  failures and keep the library in step after Windows font-table changes. The duplicate
  listing of a loose file next to its newly installed copy is a known rough edge.
- **Packaging.** Portable ZIP and `SHA256SUMS.txt` on every release; Scoop manifest in the
  author's bucket (added with 0.1.0); release notes copied from the changelog.
- **Documentation.** Installation, architecture, decision log and release process kept in
  step with the code.
- **Tests.** More coverage for path handling, source expansion, CSS output, localization
  keys and the install/uninstall rules, so a refactor cannot silently drop a font format
  or a registry safeguard.

## Next

- **UI Automation and a screen-reader pass.** Publish the sidebar filters, list rows,
  detail pane, actions, status line and dialogs through a window-hosted UI Automation
  provider with stable identities, and verify keyboard and screen-reader operation with
  NVDA or Narrator.
- **Manage added sources.** A way to see and remove loose files and folders from the
  library without editing `settings.ini`, plus handling for drives that go offline.
- **Installed and loose, side by side.** Group or de-duplicate a loose family that is also
  installed for the account, so the library shows the relationship instead of two rows.
- **Per-user installer.** An Inno Setup package alongside the portable ZIP once it can be
  built and tested on clean machines; not promised for 0.1.x.
- **Truly portable settings.** An option to keep `settings.ini` next to the executable when
  a marker file exists, instead of always sharing `%LOCALAPPDATA%`.
- **Settings schema.** A stored schema version so upgrades can migrate old values instead
  of falling back to defaults.
- **Type comparison.** A compact comparison view for two families at the same size, useful
  when choosing between downloaded candidates.
- **Better large-library behavior.** Keep list, search and detail layout responsive with
  thousands of loose files across many folders.

## 1.0

The release that ends the 0.1.x caveat in the README:

- Settings survive every upgrade and the file format is documented.
- Portable ZIP, installer (if shipped) and uninstall are tested on clean Windows 10 and 11
  machines.
- Accessibility is checked with a screen reader, not only by hand.
- The security policy has a published process and a response record.
- The supported font formats, install behavior and limitations are stable enough to depend
  on.

## Not planned

- Editing, converting, creating or subsetting fonts. The app looks at and installs fonts; it
  does not rewrite them.
- Activating or deactivating fonts in bulk for other applications, or replacing Windows'
  system font management.
- Accounts, sync, cloud storage, web font browsing or telemetry. Fonts stay on the machine.
- Uploading or rendering specimens on a remote server.

## How an item moves up

1. Someone reports it with a font file, a screenshot or exact steps.
2. It is reproduced on a supported Windows version.
3. It gets an issue and, when small enough, the `good first issue` label.
4. It lands with a test or a documented manual check.

The [decision log](docs/DECISIONS.md) records the choices behind the architecture; this file
records what comes next.
