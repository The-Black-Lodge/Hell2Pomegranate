# Hell2Pomegranate details

This document has the status, install, build, and release information for Hell2Pomegranate. For a short summary and the credits, see the [README](../README.md).

## Supported systems

- Apple Silicon Mac
- macOS 13.3 or later
- Hades II from Steam (arm64)

## Status

**Version:** `1.0.3` (SemVer). Do not change it by hand. `./make-release` sets it in `src/core/version.h` and in this line. A release version has three numbers only, such as `0.1.0`. The Hell2Modding identity that mods see stays separate.

**Release packaging:** `./make-release` builds, tests, and publishes a release. `scripts/make-release.sh` builds a checked package from a clean commit. It can also use `--from-dylib` in tests. It writes notices, the LGPL source package, memory-support JSON, and optional signed release data. It does not publish.

**Prototype.** These Hell2Modding mods have run on Mac: JowdayDamageMeter, BoonBuddy, Perfectoinist, BanManager, PonyMenu, WeaponFusion, AspectYoungMel, and Zagreus Journey. Core template libraries and their ImGui menus also run.

Verified in-game on 2026-11-28/29 (Steam build 1.143476, Apple Silicon):

- **Loading:** Hell2Pomegranate loads as a proxy of a bundled library. The game runs normally.
- **Hooking:** [frida-gum](https://github.com/frida/frida-gum) hooks game functions and SDL. The game is not killed for code signing.
- **ImGui:** An overlay draws over the Metal frame. Toggle it with F10 after a save loads. You can change the key. The overlay uses the macOS clipboard. It also loads a system font for Chinese and Cyrillic text.
- **Lua:** Hell2Pomegranate uses the game's Lua state through sol2. It does not load a second Lua copy.
- **Mods:** The Lua API comes from ReturnOfModdingBase and Hell2Modding sources, with macOS seams.
- **Console:** An optional log window follows the loader log and the game output.

### What mods get (v1 contract)

- **Works as on Windows:**
  - `rom.mods`, `rom.on_import`, `rom.game`, `rom.path`, `rom.paths`, `rom.log`, `rom.gui`, `ImGui`, `rom.toml`, `rom.config`, `rom.inputs`, and the SJSON hooks
  - `_PLUGIN` and the `plugins/`, `plugins_data/`, and `config/` layout (macOS paths; `\` in mod paths is accepted)
  - lovely patches, mod `.pkg` packages, replacement `.gpk` models, map, voice and movie files, and `Hell2Modding-SJSON/` overlays
  - `rom.audio` and `rom.tethers`
  - `rom.socket` / `require('socket')` (LuaSocket 3.1.0)
  - `rom.tolk`: speech goes to VoiceOver when VoiceOver is on; otherwise to built-in speech
  - `rom.discord`: Rich Presence over Discord's local socket
  - `rom.gpk` and `rom.extent` (game collision extents, with the obstacle, projectile and unit filters of the Debug Draw menu. The colours and the unit AI lines are not on Mac yet.)
  - larger name table, 3D model buffers, Lua memory, thread frame allocators (20 MB), text buffers (56 MB), and a lifted Mac audio memory pool
  - the guard for obstacles with no animation (Hades 1 lights in Zagreus Journey), which stops a crash in Elysium
  - a larger stack for obstacles with many attached obstacles (880, not 64), which stops a crash at the start of Asphodel in Zagreus Journey
  - sprite outlines from `AddOutline` and `RemoveOutline`, with `HighlightTopAnimOnly`
  - outlines and hit flashes on Bink animations, for example the elite outlines of Hades 1 enemies in Zagreus Journey. Outlines use the `OutlineBink` shader of the game, which loads in place of the level editor outline.
  - standard Lua libraries and `lpeg`
- **Partly:**
  - `rom.data` omits `reload_game_data`, `draw_swap_to_variant`, and `draw_restore_stock` (inlined on Mac). `draw_set_mesh_visible` and `draw_set_visible` hide the mesh in the main pass and in the shadow pass. The game data of the mesh does not change.
  - `rom.memory` matches a known Windows pattern table (for example WeaponFusion). Other patterns find nothing. `dynamic_hook` works for integer and pointer signatures. `dynamic_hook_mid` works only for exact table entries. `pointer` reads and writes work.
- **Not yet:**
  - The three `rom.data` functions above raise "not yet supported on macOS".
  - `rom.mod_settings` is not in Hell2Modding releases yet.
- **Not on Mac:**
  - Crash reports and the bug reporter still run.
  - The vanilla game log is not copied into the mod log.
  - The Traditional Chinese line break correction is not ported.
  - Vanilla debug keys are not forced on.

### Mod-specific patches

Some mods use Windows-only paths or Windows-only code in their own Lua. Hell2Pomegranate can patch one file as it loads.

Current patches:

- Zagreus Journey 1.3.0 Hades 1 detection. It only accepts `Hades.exe` without the patch. With the patch it finds Steam's Mac Hades 1.
- MelSkin 1.25.0 laurel cinder hue. This code uses addresses in the Windows game, and without the patch MelSkin does not load. With the patch, Hell2Pomegranate sets the same hue on macOS, so the burning laurel crown gets the crown color.
- AmbientLightingRando 0.0.1 light functions. This code uses addresses in the Windows game, and without the patch the mod has no window and changes no light. With the patch, Hell2Pomegranate gets and sets the ambient light of the current map on macOS.
- MelModelSwap 0.2.0 animations and vertex buffer. This code uses addresses in the Windows game, and without the patch the mod skips it: the new models keep the animations of Melinoë, and the staff can be away from the hand. With the patch, Hell2Pomegranate changes the animations of Melinoë for her new model, as the mod does on Windows. It also makes the static vertex buffer of shader effect 34 larger.

If a mod update changes the file, the patch is skipped and the log says so.

### Development: local mod projects

Dev mode loads mod projects from your own folders. It is for mod authors who test changes with the game.

To turn it on, set `Enabled = true` in the `[Developer]` section of `config/Hell2Pomegranate-General.cfg` in the mod folder. Two settings take folder lists that use `;` as the separator:

- `IncludePaths`: the folders to search. The loader searches each folder and all of its subfolders for `thunderstore.toml` files.
- `ExcludePaths`: the folders that the search does not enter.

Version 0.2.0 used other names in the `[General]` section: `DevMode`, `AutoImportLocalModsFromPaths`, and `AutoImportLocalModsExcludePaths`. When the game starts, the loader moves their values to the new settings and removes the old settings. If a new setting is already in the file, the loader keeps its value.

Each project folder gives one local mod. The mod loads its scripts folder from the `[[build.copy]]` entries. A local mod with the same ID replaces the installed mod. A `lovely.toml` file or a `lovely` folder in the project adds lovely patches. An optional `./plugins_data` entry gives the `_PLUGIN` data paths.

A local mod that replaces an installed mod gets a dev data folder. It sits at `dev_data/<guid>` under the Hell2Pomegranate application support folder. A project with its own `./plugins_data` entry keeps that entry instead. The loader copies the installed `plugins_data/<guid>` folder into the dev data folder, one time. On an APFS disk, each file is a clone. A clone is almost instant and uses no more disk space until the mod changes the file. On other disks, the loader makes a normal copy. The log shows the file count and the size before the copy starts, and the time when it is done. If the installed mod had no data folder, the loader makes an empty dev data folder. This keeps the mod data paths the same on each start. The mod reads and writes this copy through the `_PLUGIN` data paths, and the installed folder stays untouched. The copy is the mod's persistent state, so the loader never refreshes it. When an installed mod updates and adds data, the copy can go stale. To reset, delete the dev data folder. The log warns about a dev data folder whose mod ID the scan does not know. The loader does not delete it.

The data folder of a local mod is its `./plugins_data` entry, its dev data folder, or `plugins_data/<guid>` when it has neither. The loader uses this folder in all of these places:

- The `_PLUGIN` data paths.
- Lua paths in `plugins_data/<guid>`. A mod that builds `rom.paths.plugins_data()/<guid>` gets the same folder. The change applies to the Lua file functions (`io`, `os`, `loadfile`, `dofile`) and to the `rom` functions that take a path. `rom.paths.plugins_data()` itself still gives the shared folder.
- The startup scans for packages, maps, movies, voice banks, and SJSON overlay files. They read the data folder of each local mod and skip the installed `plugins_data/<guid>` folder of a replaced mod.

The startup scans run one time, when the game starts. After you add, remove, or rename a package, map, movie, or SJSON overlay file, start the game again. The scans do not follow links in a local data folder.

With dev mode on, the loader watches the project folders. A `.lua` change reloads the mod. A lovely patch file change rebuilds the lovely patch table. A new project folder needs a game restart.

The search does not follow links. The loader does not write into a project folder. A mod can still write into it. The `_PLUGIN` data paths point at the `./plugins_data` entry inside the project. A mod that saves its own config or data puts those files in the project folder.

Files that a mod makes when it runs also go into the project data folder. Some mods make many large files the first time they run. For example, Zagreus Journey copies about 1,700 files (about 5 GB) from the Hades install into its data folder. In a project with a `./plugins_data` entry, these files go into the repo `data/` folder. Add them to the `.gitignore` of the repo, so that git does not track them.

The loader permits a write into a project folder, but it writes a warning in the log. The first write into each project folder in a game session gives a warning with the path. Later writes into the same folder go to the log at debug level only. The check covers these Lua functions, from all mods:

- `io.open` with a write mode, `io.output` with a file name, `os.remove`, and `os.rename`
- `rom.path.create_directory` and `rom.path.copy_file`
- `rom.toml.encodeToFile`
- `rom.config.config_file`
- `rom.gpk.decompress_file` and `rom.gpk.decompress_folder`

The check compares the paths as text. It does not follow links, so a write through a link into a project folder gives no warning. Functions from other libraries, such as LuaSocket, are not checked.

With dev mode on, the overlay shows a **DEV MODE** menu. It lists the watched projects and says if the watcher reloaded a mod or found an error. The **Mods** menu marks a local mod with a `[local]` tag. The **Mod Info** window shows the project root, the scripts folder, and the data and lovely folders of the project. It also shows the installed mod that the local mod replaces, when there is one. It has an **Open Project Folder** button. A crash report from a dev mode session starts with the line `Dev mode: on`, and it marks local mods with `[local]`. The report does not show project paths.

### Cannot run native Windows code on macOS

Mods that ship `.asi`, `.dll`, or `.exe` files cannot run that code on a Mac. That includes TheNormalnijMods-Hades2ModExtension and mods built on it (Coop, AGON). It also includes tools such as CG3HBuilder. Hell2Pomegranate still loads their Lua and warns that parts will not work. Those parts need Mac builds from their authors.

Development is tracked in GitHub issues. See the wayfinder map (issue #1).

## Install with h2macmods

**Warning: make a backup of your saves before you install or remove mods.**

Install Hell2Pomegranate and mods with [h2macmods](https://github.com/The-Black-Lodge/h2macmods). Do not install Hell2Modding as a mod. Hell2Pomegranate takes its place.

1. Open **Browse mods**.
2. Select a mod.
3. Choose **Install this mod**. Cancel is selected first.

Mods go in `~/Library/Application Support/Hell2Pomegranate/plugins/`. In Finder, use Go → Go to Folder… and paste that path. Hell2Pomegranate makes this folder when the game starts with it. If the folder is not there, start Hades II one time, then close it. You can also make the `plugins` folder yourself.

Then launch Hades II from Steam.

## What changes in the game

Hell2Pomegranate replaces one bundled library with a proxy library. The original is kept as a backup. Steam verify restores the original if needed.

The build does not upload a game library. It does not change mods or saves by itself.

When mods are on, the game does not send crash reports, metrics or bug reports to Supergiant. When mods are off (`rom_enabled=false`), the game sends them as usual.

## Known limits

- Overlay: nothing shows at the main menu. After a save loads, F10 (or Fn+F10) opens the overlay.
- Overlay key: the first time a save loads, a welcome window shows the key and lets you change it. To change it later, use the GUI menu. Hell2Pomegranate keeps the key in `config/Hell2Pomegranate-Hotkeys.cfg` and the other GUI settings in `config/Hell2Pomegranate-GUI.cfg`.
- While the overlay is open, the game does not get key presses, clicks, or the mouse wheel. To change this, turn on "Let game input go through the GUI" in the GUI menu. Then the game gets all input that ImGui windows do not use. Hell2Pomegranate saves this option in `config/Hell2Pomegranate-GUI.cfg`.
- Window places and sizes: Hell2Pomegranate saves them in `imgui.ini` in the Hell2Pomegranate folder, as Hell2Modding does. It does not replace this file if it is a link.
- Console: a Terminal titled "Hell2Pomegranate console" shows the log. It closes when the game quits. Turn it off with `Console Enabled = false` under `[Logging]` in `~/Library/Application Support/Hell2Pomegranate/config/Hell2Pomegranate-General.cfg`.
- Console colors: the time at the start of each line is gray. The level tag has a color for its level: DEBUG blue, INFO green, WARNING yellow, and ERROR red. The game levels `DBG|`, `INFO|`, `WARN|`, and `ERR|` use the same colors. The message text has no color. The log files have no color codes. To turn off the colors, set `NO_COLOR` before you start the game.
- Long paths: a replacement game file path has a maximum of 511 bytes. Longer paths are skipped. The log gives the reason.
- Special characters: if the log folder path has a control character, the console does not open. The game still starts.
- Logs: each start writes `~/Library/Logs/Hell2Pomegranate/probe-YYYYMMDD-HHMMSS-<pid>.log`. `probe.log` links to the current file. Hell2Pomegranate keeps the 10 newest starts. `~/Library/Application Support/Hell2Pomegranate/LogOutput.log` is the mod loader log. Lovely uses `lovely.log` and `lovely_dump/` in the same folder.
- Untested game: if the game build is not in the tested list (`src/core/game_build.c`), the log has a warning. Mods stay on.

## If the game crashes

If the game crashes or stops because of an error, Hell2Pomegranate writes a crash report. A crash report is a text file in the mod folder, `~/Library/Application Support/Hell2Pomegranate`. To open this folder, use **Open mod folder** in h2macmods.

The name of the file has the date, the time, and the process number: `crash-YYYYMMDD-HHMMSS-<pid>.txt`. Each crash makes a new file. Hell2Pomegranate does not remove or change old reports. You can remove old reports when you do not need them. Each report is 512 KB or less.

A report contains:

- The versions of Hell2Pomegranate, the game, and macOS
- The type of crash, the registers, and the stack trace
- The Lua traceback, if Lua stopped the game
- The Lua mod and file that Hell2Pomegranate noted last
- The list of mods and their versions
- The loaded libraries
- The last lines of `LogOutput.log` and the startup log

To get help, send the newest report. A report can contain your Mac user name and text from mods. Read it before you share it in a public place.

These events write a report:

- A crash signal: `SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE`, `SIGTRAP`, or `SIGABRT`
- A C++ exception that nothing catches
- A Lua panic
- A stop because of a mod file error

If the mod folder does not exist yet, the report goes in `~/Library/Logs/Hell2Pomegranate`. After the report, the crash goes to the next crash handler, so macOS also writes its own report.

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

### Publish a release

Use `./make-release` in a terminal. It does the same steps as `make-release` in h2macmods.

1. Commit and push all changes on `main`.
2. Run `./make-release`. The first time, put the line `key = PATH` in `~/.config/hell2pomegranate/make-release.conf`, with the path of the release key. If that file is not there, the tool uses `~/.config/h2macmods/make-release.conf`, because the two projects use the same key. Never put a private key in the repository.
3. The tool shows the newest release and the next versions. Push Enter for the patch version, or type 2 for minor or 3 for major. Type y to confirm.
4. The tool sets the version in each file that names it. Then it commits and pushes the change. The list of these files is `@VERSION_FILES` in `make-release`.
5. The tool runs the tests and `scripts/make-release.sh`. The release data keeps all earlier releases and gets a higher number.
6. Close the game. Type y to install the exact release file. Then start the game, load a save, and test some mods. Type y if the build works. If the game version is new, add it to `src/core/game_build.c`.
7. Read the release notes. Type `e` to change them, `y` to upload, or `n` to stop.
8. The tool uploads a draft. It downloads the draft and compares it with the built files.
9. If the files match, the tool publishes the release. Then it commits and pushes `release-data/hell2pomegranate.signed`. h2macmods reads this file to find and check releases.

For a test version, use `--version 0.2.0-test.1`. Use `--draft` to make a GitHub draft without a change to the release data. Use `--no-publish` to build and check the files only. Without a terminal, the tool never publishes. Use `--dry-run` to check the release data and show the next versions.

The tool checks the signature of the earlier release data with the public keys in `release-data/allowed_signers`. If the signature is not correct, it stops.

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
| `release-data/` | The signed release data that h2macmods reads |
| `cmake/` | Third-party dependencies at pinned versions |
| `tests/` | Automatic tests and test mods |
| `run-tests` | Builds and runs the automatic tests |
| `data/` | The `rom.memory` support sample that the tests and release build use |
| `make-release` | Builds, tests, and publishes a release |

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

For a security problem, send a [private report](https://github.com/The-Black-Lodge/Hell2Pomegranate/security/advisories/new). Do not make the details public.
