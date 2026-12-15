# Publishing plugins and extensions

Native Studio's Plugin Explorer and Extension Store read two GitHub release streams in this
repository (they are independent of the application's own releases):

| Release tag          | Contains                         | Read by            |
| -------------------- | -------------------------------- | ------------------ |
| `plugins-v<N>`       | every language plugin            | Plugin Explorer    |
| `extensions-v<N>`    | every native extension           | Extension Store    |

Each release has an `index.json` asset plus the binaries and extension manifests. The
index lists name, version, description, per-platform binary file names and a **SHA-256 checksum
for every binary** (and manifest). The apps refuse any download whose checksum differs, so the
index can never silently drift from the files.

## Cutting a release

1. Build Native Studio on each platform you ship.
2. `powershell -File tools/package-release.ps1 -Version <N> -BuildDir <build tree>`
   writes `dist/plugins-v<N>/` and `dist/extensions-v<N>/`. Run it once per platform with the
   same `-Version`; the index merges the platforms.
3. Create GitHub releases tagged `plugins-v<N>` and `extensions-v<N>` and upload every file from
   the matching folder. The apps always use the newest non-draft, non-prerelease release with
   that tag prefix.

Binaries must be built with the same Qt version and compiler as the application that will load
them. An item's own version (`version` in its manifest / plugin json) decides whether the app
offers an update.
