# h2macos

> [!NOTE]
> **AI-generated.** Most of the code, research notes and docs in this repository were written by an AI coding assistant (Claude, by Anthropic) and reviewed and tested by a human. Expect rough edges, and check anything you depend on.

A native macOS mod loader for **Hades II**: the Mac counterpart of [Hell2Modding](https://github.com/SGG-Modding/Hell2Modding). The goal is to run existing Hell2Modding mods (Thunderstore packages built on the community mod template) unchanged on the Steam Mac build, with full Lua and ImGui support, and no Wine or CrossOver.

h2macos is an independent project, not a fork. Hell2Modding is used only as reference for how a working loader is built.

## Status

**Prototype.** The first Hell2Modding mods run: JowdayDamageMeter, BoonBuddy, Perfectoinist and BanManager, plus PonyWarrior's PonyMenu, with the template core libraries and their ImGui menus.

Verified in-game on 2026-11-28/29 (Steam build 1.143476, Apple Silicon):

- **Loading:** h2macos loads into the game as a proxy of a bundled library and the game runs normally ([ADR 0001](docs/adr/0001-load-via-proxy-dylib.md)).
- **Hooking:** game functions and SDL can be hooked with [frida-gum](https://github.com/frida/frida-gum) without the game being killed for code signing.
- **ImGui:** an ImGui overlay draws over the game's Metal frame, with mouse, keyboard and text input, toggled with F10 or Insert. Frames are built on the game's main thread, where Lua mods' callbacks will run, and only once a save is loaded, as on Windows ([ADR 0002](docs/adr/0002-imgui-overlay.md)). It has a main menu bar with a Mods menu, and always-draw windows stay visible while the overlay is closed.
- **Lua:** h2macos runs Lua inside the game's own Lua state through sol2, without loading a second copy of Lua. It also supplies the `io`, `os` and `package` libraries and the Lua API functions the game binary left out.
- **Mods (2026-11-29):** Hell2Modding's Lua API comes from ReturnOfModdingBase and Hell2Modding source files used behind macOS replacements for their Windows parts ([ADR 0003](docs/adr/0003-borrow-upstream-lua-api.md)). JowdayDamageMeter 2.9.16 runs with ENVY, ModUtil, Chalk, ReLoad, SJSON and DemonDaemon: its window, its Mods menu entry, its Ctrl+Y keybind and its SJSON edits to game data (the meter's bar graphics) all work. JowdayBoonBuddy 1.1.0, JowdayPerfectoinist 0.2.3 (including its own texture package from `plugins_data`), JowdayBanManager 0.2.1 and PonyWarrior-PonyMenu 0.12.3 work too. Lovely patches to the game's Lua scripts apply as on Windows (verified with zerp-WeaponFusion 1.8.1's five patch files). `rom.data.draw_set_mesh_visible` hides and shows model meshes (tested with `tests/mods/h2macos-DrawTest`). `rom.memory` is partly supported: `scan_pattern` maps known Windows byte patterns to the same function in the Mac binary (a table, currently zerp-WeaponFusion's two), `dynamic_hook` works for integer and pointer signatures, `dynamic_hook_mid` only where the table has a hand-written Mac equivalent, and `pointer` reads and writes work. Unknown patterns return a null pointer, so mods take their own fallback. New and replacement `.sjson` files in `plugins_data/<mod>/Hell2Modding-SJSON/` reach the game (verified with zerp-WeaponFusion's projectile and animation files). Not yet: the rest of `rom.data` (file redirects, granny/map/VO/bik files, the other draw functions), the rest of `rom.memory` (patching, allocation, `dynamic_call`, float signatures), `rom.audio` and `rom.tethers`, which raise "not yet supported on macOS".
- **Console:** an optional log window follows the loader's log and the game's output.

Next: back to the v1 API contract (#13).

Development is tracked in GitHub issues. The plan lives in the wayfinder map (issue #1) and its sub-issues, decisions are recorded under [docs/adr](docs/adr/), and research notes are in [.scratch/v1-loader-spec/research](.scratch/v1-loader-spec/research/).

## Trying the prototype

This section is for building from source. Requirements: an Apple Silicon Mac on macOS 13.3 or later, Hades II from Steam, Xcode command line tools, CMake 3.24+, `git` and Rust ([rustup](https://rustup.rs), stable toolchain) for lovely-lib.

```sh
cmake -S . -B build     # fetches frida-gum, ImGui 1.90.5, lovely-lib and the other dependencies at pinned versions
cmake --build build
scripts/install.sh      # quit the game first
```

Install mods from Thunderstore (dependencies included) with:

```sh
scripts/install-mod.sh Jowday-DamageMeter
```

Mods go in `~/Library/Application Support/h2macos/plugins/` ([ADR 0004](docs/adr/0004-mod-root-in-application-support.md)), laid out the way a mod manager lays them out. In Finder, use Go → Go to Folder… and paste that path.

Then launch Hades II from Steam.

- **Overlay:** nothing shows at the main menu. Once a save is loaded, F10 (or Fn+F10) or Insert opens the overlay: a menu bar with a Mods menu holding each mod's entry, plus the mods' own windows. While it's open, clicks and typing on ImGui windows don't reach the game.
- **Console:** a Terminal window titled "h2macos console" shows the log and closes by itself when the game quits. Turn it off with `Console Enabled = false` under `[Logging]` in `~/Library/Application Support/h2macos/config/h2macos-General.cfg`.
- **Logs:** `~/Library/Logs/h2macos/probe.log` (everything, including the game's own output) and `~/Library/Application Support/h2macos/LogOutput.log` (the mod loader's log, as on Windows: it starts with the build line, and earlier runs' logs move to `backup/`). Lovely patches log to `lovely.log` in the same folder, and `lovely_dump/` there holds the patched game scripts.

To remove it, run `scripts/uninstall.sh` or use Steam's *Verify integrity of game files*, which restores the original library. Your installation is changed in one place only: `install.sh` renames `Contents/Frameworks/libsdkencryptedappticket.dylib` to `libsdkencryptedappticket.orig.dylib` and puts the proxy in its place. It also keeps a backup copy in `~/Library/Application Support/h2macos/backup`.

## Repository layout

| Path | What |
|---|---|
| `src/core/` | The loader: proxy entry, hooks, ImGui overlay, glue to the Lua layer |
| `src/borrowed/` | Files borrowed from ReturnOfModdingBase and Hell2Modding (see its README) |
| `src/seams/` | macOS versions of the Windows parts those files depend on |
| `src/lua/` | The Lua API functions the game binary left out |
| `scripts/` | Install/uninstall the loader, install mods from Thunderstore |
| `cmake/` | Third-party dependencies at pinned versions |
| `tests/` | Test mods and how to check them |
| `prototypes/` | Earlier throwaway prototypes |
| `docs/adr/` | Architecture decision records |
| `CONTEXT.md` | Glossary of the project's terms |
| `.scratch/v1-loader-spec/research/` | Research notes linked from the issues |
| `docs/agents/` | Configuration for the AI agent skills used on this repo |

## Credits

- [Hell2Modding](https://github.com/SGG-Modding/Hell2Modding) and [ReturnOfModdingBase](https://github.com/xiaoxiao921/ReturnOfModdingBase) (MIT), the reference implementation.
- [frida-gum](https://github.com/frida/frida-gum) (wxWindows Library Licence), [lovely-lib](https://github.com/xiaoxiao921/lovely-lib) (MIT), [Dear ImGui](https://github.com/ocornut/imgui) (MIT), [SDL](https://github.com/libsdl-org/SDL) headers (zlib).
- Hades II is © Supergiant Games. This project is not affiliated with or endorsed by Supergiant Games.

## License

Not yet chosen.
