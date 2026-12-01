# h2macos

> [!NOTE]
> **AI-generated.** Most of the code, research notes and docs in this repository were written by an AI coding assistant (Claude, by Anthropic) and reviewed and tested by a human. Expect rough edges, and check anything you depend on.

A native macOS mod loader for **Hades II**: the Mac counterpart of [Hell2Modding](https://github.com/SGG-Modding/Hell2Modding). The goal is to run existing Hell2Modding mods (Thunderstore packages built on the community mod template) unchanged on the Steam Mac build, with full Lua and ImGui support, and no Wine or CrossOver.

h2macos is an independent project, not a fork. Hell2Modding is used only as reference for how a working loader is built.

## Status

**Version:** `0.1.0-dev` (SemVer). Set it only in `src/core/version.h`. The Hell2Modding identity that mods see stays separate. The signed list of tested game versions is described in [docs/tested-versions.md](docs/tested-versions.md). The `rom.memory` support file shape is in [docs/rom-memory-support.md](docs/rom-memory-support.md). Each start writes a mod state line described in [docs/mod-state.md](docs/mod-state.md).

**Release packaging:** `scripts/make-release.sh` builds a checked package from a clean commit (or `--from-dylib` for tests), writes notices, memory-support JSON, and optional signed release data. It does not publish. The LGPL source package and game/Mac rebuild tests stay on other tickets.

**Prototype.** The first Hell2Modding mods run: JowdayDamageMeter, BoonBuddy, Perfectoinist and BanManager, PonyWarrior's PonyMenu, zerp's WeaponFusion, JarlUlsfark's AspectYoungMel and NikkelM's Zagreus Journey, with the template core libraries and their ImGui menus.

Verified in-game on 2026-11-28/29 (Steam build 1.143476, Apple Silicon):

- **Loading:** h2macos loads into the game as a proxy of a bundled library and the game runs normally ([ADR 0001](docs/adr/0001-load-via-proxy-dylib.md)).
- **Hooking:** game functions and SDL can be hooked with [frida-gum](https://github.com/frida/frida-gum) without the game being killed for code signing.
- **ImGui:** an ImGui overlay draws over the game's Metal frame, with mouse, keyboard and text input, toggled with F10 or Insert. Frames are built on the game's main thread, and only once a save is loaded, as on Windows ([ADR 0002](docs/adr/0002-imgui-overlay.md)). It has a main menu bar with a Mods menu, and always-draw windows stay visible while the overlay is closed.
- **Lua:** h2macos runs Lua inside the game's own Lua state through sol2, without loading a second copy of Lua. It also supplies the `io`, `os` and `package` libraries and the Lua API functions the game binary left out.
- **Mods:** Hell2Modding's Lua API comes from ReturnOfModdingBase and Hell2Modding source files, with macOS replacements for their Windows parts ([ADR 0003](docs/adr/0003-borrow-upstream-lua-api.md)). Tested with: JowdayDamageMeter 2.9.16 (window, Mods menu entry, Ctrl+Y keybind, SJSON edits), JowdayBoonBuddy 1.1.0, JowdayPerfectoinist 0.2.3 (including its texture package), JowdayBanManager 0.2.1, PonyWarrior-PonyMenu 0.12.3, zerp-WeaponFusion 1.8.1 (lovely patches, SJSON overlay files, its `rom.memory` patches) JarlUlsfark-AspectYoungMel 1.0.12 (replacement weapon models, package overrides, mesh swaps) and NikkelM-Zagreus_Journey 1.3.0 with Steam's Mac Hades 1 (install, Hades 1 rooms, models, music and voices), with ENVY, ModUtil, Chalk, ReLoad, SJSON and DemonDaemon.
- **Console:** an optional log window follows the loader's log and the game's output.

### What mods get (the v1 contract, [ADR 0005](docs/adr/0005-v1-rom-api-contract.md))

- **Works as on Windows:**
  - `rom.mods`, `rom.on_import`, `rom.game`, `rom.path`, `rom.paths`, `rom.log`, `rom.gui`, `ImGui`, `rom.toml`, `rom.config`, `rom.inputs` and the SJSON hooks;
  - `_PLUGIN` and the `plugins/`, `plugins_data/` and `config/` layout (the paths h2macos gives mods are macOS paths; `\` in paths mods pass in is accepted);
  - lovely patches, mod `.pkg` packages, replacement `.gpk` models, map, voice and movie files, and `Hell2Modding-SJSON/` overlay files;
  - `rom.audio` (sound banks, custom voice banks) and `rom.tethers`;
  - `rom.socket` / `require('socket')` (LuaSocket 3.1.0 with its bundled `socket.http`, `ltn12`, `mime` and the rest);
  - `rom.tolk`: speech goes to VoiceOver when it's on, and to the Mac's built-in speech otherwise (as Tolk falls back to SAPI on Windows);
  - `rom.discord`: Rich Presence over Discord's local socket;
  - `rom.gpk` (decompress `.gpk` archives) and `rom.extent` (the game's collision extents; upstream's extra outlines, AI vectors and blast circles aren't drawn);
  - the larger game limits Hell2Modding provides: the name table, the 3D model buffers (`[Pool Sizes]` in `h2macos-General.cfg`) and Lua memory. h2macos also lifts the Mac game's fixed audio memory pool, which big audio mods run out of.
  - the standard Lua libraries and `lpeg`.
- **Partly:**
  - `rom.data` has everything but `reload_game_data`, `draw_swap_to_variant` and `draw_restore_stock`, which need game functions the Mac build has inlined. `draw_set_visible` and `draw_set_mesh_visible` leave cast shadows, as `draw_set_mesh_visible` does on Windows.
  - `rom.memory` recognises a table of known Windows byte patterns, currently zerp-WeaponFusion's, and finds nothing for the rest. `dynamic_hook` works for integer and pointer signatures, `dynamic_hook_mid` only where the table has a Mac equivalent for the exact mod file and callback, and `pointer` reads and writes work.
- **Not yet** (these raise "not yet supported on macOS"): the three `rom.data` functions above. `rom.mod_settings` isn't in Hell2Modding's releases yet, so it isn't here either.

### Mod-specific patches

A few mods check for Windows-only things in their own Lua. For those, h2macos patches the one file involved as it loads ([ADR 0006](docs/adr/0006-known-mod-patches.md)). Currently there's one: Zagreus Journey 1.3.0's Hades 1 detection, which only accepts `Hades.exe`. With the patch it finds Steam's Mac Hades 1 (`steamapps/common/Hades`). If a mod update changes the file, the patch is skipped and the log says so.

### Can't run on macOS

Mods that ship Windows programs or libraries (`.asi`, `.dll`, `.exe`) can't run that code on a Mac. That includes TheNormalnijMods-Hades2ModExtension and the mods built on it (Coop, AGON). It also includes mods that run a bundled `.exe` tool, such as CG3HBuilder. h2macos still loads their Lua, as Windows would, and warns in the log and at install time that parts of them won't work. They need Mac versions from their authors.

Next: shipping, together with the Mod installer in its own repository, and surviving game updates.

Development is tracked in GitHub issues. The plan lives in the wayfinder map (issue #1) and its sub-issues, decisions are recorded under [docs/adr](docs/adr/), and research notes are in [.scratch/v1-loader-spec/research](.scratch/v1-loader-spec/research/).

## Trying the prototype

This section is for building from source. Requirements: an Apple Silicon Mac on macOS 13.3 or later, Hades II from Steam, Xcode command line tools, CMake 3.24+, `git` and Rust ([rustup](https://rustup.rs), stable toolchain) for lovely-lib.

```sh
cmake -S . -B build     # fetches frida-gum, ImGui 1.90.5, lovely-lib and the other dependencies at pinned versions
cmake --build build
scripts/install.sh      # quit the game first
```

All builds need an original game library that is in `cmake/game-libraries.txt`. If a game update changes this library, the build stops. Before you add a new library to this file, compare it with the Steam manifest. The build does not change the game.

Each source dependency has a fixed commit or SHA-256. Rust packages use a lock file. To build a commit with the exact release inputs, run this command:

```sh
scripts/build-clean.sh COMMIT OUTPUT-FOLDER
```

This command uses a clean copy in a temporary folder. It stops if a tool is different from `cmake/release-tools.cmake`. It also stops if the library has a private path from the Mac. It does not sign a release or share files. **Do not share the result.** The LGPL source package is not part of this script yet.

To run the automatic tests, check notices, build that clean package, check the dylib, write memory-support JSON, and optionally sign release data with a maintainer key (namespace `h2macos-release`):

```sh
scripts/make-release.sh COMMIT OUTPUT-FOLDER --key /path/to/ed25519-key
```

Use a temporary Ed25519 key only in automatic tests. The script never publishes. **Do not share the result.** Test the exact dylib in the game on a separate Mac before any share. Pass `--skip-tests` only when a caller already ran `./run-tests`.

Before you commit a code change, run `./run-tests`. The automatic tests do not use the game. See [tests/README.md](tests/README.md).

Install mods with [h2macmods](https://github.com/The-Black-Lodge/h2macmods). Open **Browse mods**, select a mod, then **Install this mod**. Cancel is selected first. Hell2Modding is not installed as a mod; h2macos takes its place.

Mods go in `~/Library/Application Support/h2macos/plugins/` ([ADR 0004](docs/adr/0004-mod-root-in-application-support.md)), laid out the way a mod manager lays them out. In Finder, use Go → Go to Folder… and paste that path.

Then launch Hades II from Steam.

- **Overlay:** nothing shows at the main menu. Once a save is loaded, F10 (or Fn+F10) or Insert opens the overlay: a menu bar with a Mods menu holding each mod's entry, plus the mods' own windows. While it's open, clicks and typing on ImGui windows don't reach the game.
- **Console:** a Terminal window titled "h2macos console" shows the log and closes by itself when the game quits. Turn it off with `Console Enabled = false` under `[Logging]` in `~/Library/Application Support/h2macos/config/h2macos-General.cfg`.
- **Long paths:** If a mod file replaces a game file, its full path can have a maximum of 511 bytes. If the path is longer, h2macos does not use that file. The log gives the path and the reason. Some characters use more than one byte.
- **Special characters:** If the path of the log folder has a control character, such as a new line, the console does not open. The game still starts.
- **Logs:** Each game start writes `~/Library/Logs/h2macos/probe-YYYYMMDD-HHMMSS-<pid>.log` (everything, including the game's own output). `probe.log` is a link to the current file. h2macos keeps the 10 newest starts and limits the size of each log and of all logs together. An older single `probe.log` from a previous version is kept as one older log until it ages out. `~/Library/Application Support/h2macos/LogOutput.log` is the mod loader's log, as on Windows: it starts with the build line, and earlier runs' logs move to `backup/`. Lovely patches log to `lovely.log` in the same folder, and `lovely_dump/` there holds the patched game scripts.

`install.sh` and `uninstall.sh` are only for development. Before they replace the active library, they find the right original for the installed game version. If Steam is not ready or a file is not clear, they stop. Each replacement library is copied and checked before the script renames it into place.

To remove h2macos, close the game and run `scripts/uninstall.sh`. This restores the right original library. It does not delete a game file, so `libsdkencryptedappticket.orig.dylib` stays. If the script stops, use *Verify integrity of game files* in Steam. The original libraries are also in `~/Library/Application Support/h2macos/backup/originals`. If an older script installed h2macos, the new scripts do not recognize it. Use the Steam file check first.

## Repository layout

| Path | What |
|---|---|
| `src/core/` | The loader: proxy entry, hooks, ImGui overlay, glue to the Lua layer |
| `src/borrowed/` | Files borrowed from ReturnOfModdingBase and Hell2Modding (see its README for h2macos-owned exceptions) |
| `src/seams/` | macOS versions of the Windows parts those files depend on |
| `src/lua/` | The Lua API functions the game binary left out |
| `scripts/` | Install and uninstall the loader for development |
| `cmake/` | Third-party dependencies at pinned versions |
| `tests/` | Automatic tests, test mods, and how to use them |
| `run-tests` | Builds and runs the automatic tests |
| `prototypes/` | Earlier throwaway prototypes |
| `docs/adr/` | Architecture decision records |
| `CONTEXT.md` | Glossary of the project's terms |
| `.scratch/v1-loader-spec/research/` | Research notes linked from the issues |
| `docs/agents/` | Configuration for the AI agent skills used on this repo |

## Credits

- [Hell2Modding](https://github.com/SGG-Modding/Hell2Modding) and [ReturnOfModdingBase](https://github.com/xiaoxiao921/ReturnOfModdingBase) (MIT), the reference implementation.
- **xiaoxiao921** — code and libraries used with permission (see `notices/xiaoxiao921.txt`).
- BepInEx (MIT, Copyright (c) 2018 Bepis) and sol2_ImGui_Bindings (MIT, Copyright (c) 2020 MSeys); see `notices/`.
- [frida-gum](https://github.com/frida/frida-gum) (wxWindows Library Licence), [lovely-lib](https://github.com/xiaoxiao921/lovely-lib) (MIT), [Dear ImGui](https://github.com/ocornut/imgui) (MIT), [SDL](https://github.com/libsdl-org/SDL) headers (zlib).
- LebJe [toml.lua](https://github.com/LebJe/toml.lua) 0.4.0 (MIT); notice kept in source and in `notices/toml.lua-MIT.txt`.
- Hades II is © Supergiant Games. This project is not affiliated with or endorsed by Supergiant Games.

The full third-party list for a dylib release is in [notices/THIRD_PARTY.md](notices/THIRD_PARTY.md). Run `scripts/check-notices.sh` before a release.

## Security

For a security problem, read the [security instructions](SECURITY.md). Do not make the details public. The private report page will be available after the repository becomes public.

## License

MIT License. Copyright (c) 2026 Jen Guerra. See [LICENSE](LICENSE). Third-party notices stay in [notices/](notices/) and under `src/borrowed/`. Do not change the license of work from others.
