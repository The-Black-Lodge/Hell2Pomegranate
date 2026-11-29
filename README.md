# h2macos

> [!NOTE]
> **AI-generated.** Most of the code, research notes and docs in this repository were written by an AI coding assistant (Claude, by Anthropic) and reviewed and tested by a human. Expect rough edges, and check anything you depend on.

A native macOS mod loader for **Hades II**: the Mac counterpart of [Hell2Modding](https://github.com/SGG-Modding/Hell2Modding). The goal is to run existing Hell2Modding mods (Thunderstore packages built on the community mod template) unchanged on the Steam Mac build, with full Lua and ImGui support, and no Wine or CrossOver.

h2macos is an independent project, not a fork. Hell2Modding is used only as reference for how a working loader is built.

## Status

**Prototype.** Nothing here runs mods yet.

Verified in-game on 2026-11-28/29 (Steam build 1.143476, Apple Silicon):

- **Loading:** h2macos loads into the game as a proxy of a bundled library and the game runs normally ([ADR 0001](docs/adr/0001-load-via-proxy-dylib.md)).
- **Hooking:** game functions and SDL can be hooked with [frida-gum](https://github.com/frida/frida-gum) without the game being killed for code signing.
- **ImGui:** an ImGui overlay draws over the game's Metal frame, with mouse, keyboard and text input, toggled with F10 or Insert. Frames are built on the game's main thread, where Lua mods' callbacks will run, and only once a save is loaded, as on Windows ([ADR 0002](docs/adr/0002-imgui-overlay.md)). It has a main menu bar with a Mods menu, and always-draw windows stay visible while the overlay is closed.
- **Lua:** h2macos runs Lua inside the game's own Lua state through sol2, without loading a second copy of Lua. It also supplies the `io`, `os` and `package` libraries and the Lua API functions the game binary left out.
- **Console:** an optional log window follows the loader's log and the game's output.

Next: the minimal `rom.*` API and ImGui bindings, built from files borrowed from ReturnOfModdingBase and Hell2Modding ([ADR 0003](docs/adr/0003-borrow-upstream-lua-api.md)), aiming first at the Jowday mods.

Development is tracked in GitHub issues. The plan lives in the wayfinder map (issue #1) and its sub-issues, decisions are recorded under [docs/adr](docs/adr/), and research notes are in [.scratch/v1-loader-spec/research](.scratch/v1-loader-spec/research/).

## Trying the prototype

This section is for building from source. Requirements: an Apple Silicon Mac, Hades II from Steam, Xcode command line tools, CMake 3.24+ and `git`.

```sh
cmake -S . -B build     # fetches frida-gum, ImGui 1.90.5 and SDL 2.32.10 headers at pinned versions
cmake --build build
scripts/install.sh      # quit the game first
```

Then launch Hades II from Steam.

- **Overlay:** nothing shows at the main menu. Once a save is loaded, a small always-draw label appears in the bottom-right corner. F10 (or Fn+F10) or Insert opens the overlay: a menu bar (GUI, Mods → h2macos-demo), a demo window and the ImGui demo. While it's open, clicks and typing on ImGui windows don't reach the game.
- **Console:** a Terminal window titled "h2macos console" shows the log. Turn it off with `Console Enabled = false` under `[Logging]` in `~/Library/Application Support/h2macos/config/h2macos.cfg`. That location is provisional.
- **Log:** `~/Library/Logs/h2macos/probe.log`.

To remove it, run `scripts/uninstall.sh` or use Steam's *Verify integrity of game files*, which restores the original library. Your installation is changed in one place only: `install.sh` renames `Contents/Frameworks/libsdkencryptedappticket.dylib` to `libsdkencryptedappticket.orig.dylib` and puts the proxy in its place. It also keeps a backup copy in `~/Library/Application Support/h2macos/backup`.

## Repository layout

| Path | What |
|---|---|
| `src/core/` | The loader: proxy entry, hooks, ImGui overlay |
| `scripts/` | Install and uninstall scripts |
| `cmake/` | Third-party dependencies at pinned versions |
| `prototypes/` | Earlier throwaway prototypes |
| `docs/adr/` | Architecture decision records |
| `CONTEXT.md` | Glossary of the project's terms |
| `.scratch/v1-loader-spec/research/` | Research notes linked from the issues |
| `docs/agents/` | Configuration for the AI agent skills used on this repo |

## Credits

- [Hell2Modding](https://github.com/SGG-Modding/Hell2Modding) and [ReturnOfModdingBase](https://github.com/xiaoxiao921/ReturnOfModdingBase) (MIT), the reference implementation.
- [frida-gum](https://github.com/frida/frida-gum) (wxWindows Library Licence), [Dear ImGui](https://github.com/ocornut/imgui) (MIT), [SDL](https://github.com/libsdl-org/SDL) headers (zlib).
- Hades II is © Supergiant Games. This project is not affiliated with or endorsed by Supergiant Games.

## License

Not yet chosen.
