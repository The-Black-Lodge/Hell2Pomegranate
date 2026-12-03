# Hell2Pomegranate details

This document has the status, install, build, and release information for Hell2Pomegranate. For a short summary and the credits, see the [README](../README.md).

## Supported systems

- Apple Silicon Mac
- macOS 13.3 or later
- Hades II from Steam (arm64)

## Status

**Version:** `0.1.0` (SemVer). Set it only in `src/core/version.h`. A release version has three numbers only, such as `0.1.0`. Thunderstore does not accept other versions. The Hell2Modding identity that mods see stays separate.

Related docs:

- Tested game versions: [docs/tested-versions.md](tested-versions.md)
- `rom.memory` support file: [docs/rom-memory-support.md](rom-memory-support.md)
- Mod state line: [docs/mod-state.md](mod-state.md)
- Writing style: [docs/writing-style.md](writing-style.md)

**Release packaging:** `scripts/make-release.sh` builds a checked package from a clean commit. It can also use `--from-dylib` in tests. It writes notices, the LGPL source package, memory-support JSON, and optional signed release data. It does not publish. `scripts/make-thunderstore-package.sh` makes the Thunderstore zip from that package.

**Prototype.** These Hell2Modding mods have run on Mac: JowdayDamageMeter, BoonBuddy, Perfectoinist, BanManager, PonyMenu, WeaponFusion, AspectYoungMel, and Zagreus Journey. Core template libraries and their ImGui menus also run.

Verified in-game on 2026-11-28/29 (Steam build 1.143476, Apple Silicon):

- **Loading:** Hell2Pomegranate loads as a proxy of a bundled library. The game runs normally ([ADR 0001](adr/0001-load-via-proxy-dylib.md)).
- **Hooking:** [frida-gum](https://github.com/frida/frida-gum) hooks game functions and SDL. The game is not killed for code signing.
- **ImGui:** An overlay draws over the Metal frame. Toggle it with F10 or Insert after a save loads ([ADR 0002](adr/0002-imgui-overlay.md)).
- **Lua:** Hell2Pomegranate uses the game's Lua state through sol2. It does not load a second Lua copy.
- **Mods:** The Lua API comes from ReturnOfModdingBase and Hell2Modding sources, with macOS seams ([ADR 0003](adr/0003-borrow-upstream-lua-api.md)).
- **Console:** An optional log window follows the loader log and the game output.

### What mods get (v1 contract, [ADR 0005](adr/0005-v1-rom-api-contract.md))

- **Works as on Windows:**
  - `rom.mods`, `rom.on_import`, `rom.game`, `rom.path`, `rom.paths`, `rom.log`, `rom.gui`, `ImGui`, `rom.toml`, `rom.config`, `rom.inputs`, and the SJSON hooks
  - `_PLUGIN` and the `plugins/`, `plugins_data/`, and `config/` layout (macOS paths; `\` in mod paths is accepted)
  - lovely patches, mod `.pkg` packages, replacement `.gpk` models, map, voice and movie files, and `Hell2Modding-SJSON/` overlays
  - `rom.audio` and `rom.tethers`
  - `rom.socket` / `require('socket')` (LuaSocket 3.1.0)
  - `rom.tolk`: speech goes to VoiceOver when VoiceOver is on; otherwise to built-in speech
  - `rom.discord`: Rich Presence over Discord's local socket
  - `rom.gpk` and `rom.extent` (game collision extents only)
  - larger name table, 3D model buffers, Lua memory, and a lifted Mac audio memory pool
  - standard Lua libraries and `lpeg`
- **Partly:**
  - `rom.data` omits `reload_game_data`, `draw_swap_to_variant`, and `draw_restore_stock` (inlined on Mac). Cast shadows can remain after hide calls.
  - `rom.memory` matches a known Windows pattern table (for example WeaponFusion). Other patterns find nothing. `dynamic_hook` works for integer and pointer signatures. `dynamic_hook_mid` works only for exact table entries. `pointer` reads and writes work.
- **Not yet:** the three `rom.data` functions above raise "not yet supported on macOS". `rom.mod_settings` is not in Hell2Modding releases yet.

### Mod-specific patches

Some mods check for Windows-only paths in their own Lua. Hell2Pomegranate can patch one file as it loads ([ADR 0006](adr/0006-known-mod-patches.md)).

Current patch: Zagreus Journey 1.3.0 Hades 1 detection. It only accepts `Hades.exe` without the patch. With the patch it finds Steam's Mac Hades 1. If a mod update changes the file, the patch is skipped and the log says so.

### Cannot run native Windows code on macOS

Mods that ship `.asi`, `.dll`, or `.exe` files cannot run that code on a Mac. That includes TheNormalnijMods-Hades2ModExtension and mods built on it (Coop, AGON). It also includes tools such as CG3HBuilder. Hell2Pomegranate still loads their Lua and warns that parts will not work. Those parts need Mac builds from their authors.

Development is tracked in GitHub issues. See the wayfinder map (issue #1), [docs/adr](adr/), and [.scratch/v1-loader-spec/research](../.scratch/v1-loader-spec/research/).

## Install with h2macmods

**Warning: make a backup of your saves before you install or remove mods.**

Install Hell2Pomegranate and mods with [h2macmods](https://github.com/The-Black-Lodge/h2macmods). Do not install Hell2Modding as a mod. Hell2Pomegranate takes its place.

1. Open **Browse mods**.
2. Select a mod.
3. Choose **Install this mod**. Cancel is selected first.

Mods go in `~/Library/Application Support/Hell2Pomegranate/plugins/` ([ADR 0004](adr/0004-mod-root-in-application-support.md)). In Finder, use Go → Go to Folder… and paste that path.

Then launch Hades II from Steam.

## What changes in the game

Hell2Pomegranate replaces one bundled library with a proxy library. The original is kept as a backup. Steam verify restores the original if needed.

The build does not upload a game library. It does not change mods or saves by itself.

## Known limits

- Overlay: nothing shows at the main menu. After a save loads, F10 (or Fn+F10) or Insert opens the overlay.
- While the overlay is open, clicks and typing on ImGui windows do not reach the game.
- Console: a Terminal titled "Hell2Pomegranate console" shows the log. It closes when the game quits. Turn it off with `Console Enabled = false` under `[Logging]` in `~/Library/Application Support/Hell2Pomegranate/config/Hell2Pomegranate-General.cfg`.
- Long paths: a replacement game file path has a maximum of 511 bytes. Longer paths are skipped. The log gives the reason.
- Special characters: if the log folder path has a control character, the console does not open. The game still starts.
- Logs: each start writes `~/Library/Logs/Hell2Pomegranate/probe-YYYYMMDD-HHMMSS-<pid>.log`. `probe.log` links to the current file. Hell2Pomegranate keeps the 10 newest starts. `~/Library/Application Support/Hell2Pomegranate/LogOutput.log` is the mod loader log. Lovely uses `lovely.log` and `lovely_dump/` in the same folder.

## Build from source (development)

This section is for building from source. Users should install with h2macmods when a release exists.

Requirements: Apple Silicon Mac, macOS 13.3 or later, Hades II from Steam, Xcode command line tools, CMake 3.24+, `git`, and Rust ([rustup](https://rustup.rs), stable) for lovely-lib.

```sh
cmake -S . -B build
cmake --build build
scripts/install.sh
```

Quit the game before `scripts/install.sh`.

All builds need an original game library listed in `cmake/game-libraries.txt`. If a game update changes that library, the build stops. Before you add a new library, compare it with the Steam manifest. The build does not change the game.

Each source dependency has a fixed commit or SHA-256. Rust packages use a lock file.

### Clean build and release package

**Do not share a build from scripts/make-release.sh or scripts/build-clean.sh until you test it in the game.**

```sh
scripts/build-clean.sh COMMIT OUTPUT-FOLDER
```

This uses a clean copy in a temporary folder. It stops if a tool differs from `cmake/release-tools.cmake`. It stops if the library has a private Mac path. It does not sign or share files.

```sh
scripts/make-release.sh COMMIT OUTPUT-FOLDER --key /path/to/ed25519-key
```

This runs notices and tests, builds or accepts a test dylib, checks the dylib, writes memory-support JSON, and can sign with namespace `hell2pomegranate-release`. Use a temporary Ed25519 key only in automatic tests. The script never publishes. Test the exact dylib in the game on a separate Mac before any share. Pass `--skip-tests` only when `./run-tests` already ran.

### Thunderstore package

Hell2Pomegranate uses the Thunderstore name `Jowday-Hell2Pomegranate`. h2macmods installs it when a mod needs `Hell2Modding-Hell2Modding`.

```sh
scripts/make-thunderstore-package.sh RELEASE-FOLDER OUTPUT.zip
```

RELEASE-FOLDER is the output folder of `scripts/make-release.sh`. The script does these steps:

1. It checks the version, the dylib checksum, the notices, and the icon.
2. It writes `manifest.json` and `NOTICE.txt`.
3. It makes a zip with the files at the top level.

The package name, description, and categories are in `thunderstore/thunderstore.toml`. The page text is in `thunderstore/README.md`. Before each release, set `versionNumber` in `thunderstore/thunderstore.toml` to the release version. Before each release, add a heading for the version to `thunderstore/CHANGELOG.md`.

The script does not publish. Upload the zip on thunderstore.io as the Jowday team, in the Hades II community. Put the LGPL source package on the GitHub release first, because `LGPL-SOURCE.txt` links to it.

### Publish a release

Do these steps in this order. Use the version from `src/core/version.h`, such as `0.1.0`.

1. Make sure that `thunderstore/thunderstore.toml` and `thunderstore/CHANGELOG.md` have the same version. Commit and push.
2. Run `scripts/make-release.sh HEAD OUTPUT-FOLDER`. Add `--key` to also sign the release data for h2macmods.
3. If the game is open, close it.
4. Run `scripts/install.sh OUTPUT-FOLDER/libsdkencryptedappticket.dylib`. This installs the exact release file.
5. Start the game, load a save, and test some mods. Then run `scripts/uninstall.sh`.
6. Make a zip of `OUTPUT-FOLDER/lgpl-package`, with the name `Hell2Pomegranate-VERSION-lgpl-source.zip`.
7. Make the GitHub release `vVERSION`. Attach the dylib, its `.sha256` file, and the LGPL source zip.
8. Run `scripts/make-thunderstore-package.sh OUTPUT-FOLDER Jowday-Hell2Pomegranate-VERSION.zip`.
9. On thunderstore.io, upload that zip as the Jowday team. Select the Hades II community and the categories from `thunderstore.toml`.

Before you commit a code change, run `./run-tests`. The automatic tests do not use the game. See [tests/README.md](../tests/README.md).

### Development install and remove

`install.sh` and `uninstall.sh` are only for development. `install.sh` installs `build/libsdkencryptedappticket.dylib`. To install a different file, such as a release build, give its path. They find the right original for the installed game version. If Steam is not ready or the right original is not clear, they stop. Any dylib can be installed, such as your own build. `install.sh` warns if the dylib does not have the Hell2Pomegranate version mark, or if it does not match a `.sha256` file beside it. If the active library is not one that the scripts recognize, they keep a copy in `~/Library/Application Support/Hell2Pomegranate/backup/replaced`, then replace it.

To remove Hell2Pomegranate after a development install:

1. Close the game.
2. Run `scripts/uninstall.sh`.

This restores the right original library. It does not delete a game file, so `libsdkencryptedappticket.orig.dylib` stays. If the script stops, use *Verify integrity of game files* in Steam. Originals are also in `~/Library/Application Support/Hell2Pomegranate/backup/originals`.

## Repository layout

| Path | What |
|---|---|
| `src/core/` | Loader: proxy entry, hooks, ImGui overlay, Lua glue |
| `src/borrowed/` | Files from ReturnOfModdingBase and Hell2Modding |
| `src/seams/` | macOS versions of Windows parts |
| `src/lua/` | Lua API functions missing from the game binary |
| `scripts/` | Development install, uninstall, and release scripts |
| `thunderstore/` | Thunderstore package settings, page text, changelog, and icon |
| `cmake/` | Third-party dependencies at pinned versions |
| `tests/` | Automatic tests and test mods |
| `run-tests` | Builds and runs the automatic tests |
| `prototypes/` | Earlier throwaway prototypes |
| `docs/adr/` | Architecture decision records |
| `CONTEXT.md` | Glossary of project terms |
| `.scratch/v1-loader-spec/research/` | Research notes linked from issues |
| `docs/agents/` | Configuration for AI agent skills |

## Licenses and LGPL source

MIT License. Copyright (c) 2026 Jen Guerra. See [LICENSE](../LICENSE).

Third-party notices stay in [notices/](../notices/) and under `src/borrowed/`. Do not change the license of work from others. Run `scripts/check-notices.sh` before a release.

frida-gum uses the wxWindows Library Licence (LGPL 2 with exception). For each release, including test builds, build the matching source package:

```sh
scripts/make-lgpl-package.sh COMMIT OUTPUT-FOLDER
```

That package includes the exact frida-gum source pin from `cmake/lgpl-sources.txt`, the Hell2Pomegranate tree for that commit, license texts, and `REBUILD.md`. It does not include game or Valve files. Users rebuild with their own Hades II.app. `scripts/make-release.sh` writes the same package under `OUTPUT/lgpl-package/` and puts `LGPL-SOURCE.txt` next to the dylib notices.

**Do not share the LGPL package before Jowday approves the test builds.** A change-and-run check of each LGPL part is a separate ticket.

## Security

For a security problem, read the [security instructions](../SECURITY.md). Do not make the details public.
