# 6. Known mod patches for Windows-only checks in mod Lua

Status: accepted (2026-11-29). Resolves issue #15. Terms are defined in [CONTEXT.md](../../CONTEXT.md).

## Context

Zagreus Journey (NikkelM-Zagreus_Journey 1.3.0) copies its Hades 1 assets from a Hades 1 install. Its detection, `mod.ConfirmHadesInstallation` in `Scripts/Meta/FileHandling.lua`, accepts a folder only if it holds `Hades.exe` or `x64\Hades.exe`. Its automatic search also never reaches `steamapps/common` from inside `Hades II.app`. Steam's Mac Hades 1 is `common/Hades/Game.macOS.app`: its content folder is `Contents/Resources` and its executable is `Contents/MacOS/Game.macOS`. Apart from that, its content matches what the mod copies. So detection is the only thing stopping the install. Everything after it is loader work: `rom.audio`, `rom.tethers`, the `register_*` file functions, map, voice and movie files, and the larger game tables Hell2Modding provides.

## Decision

- **Hell2Pomegranate carries a Known mod patch for it.** Hell2Pomegranate keeps a short table of text patches. Each one is tied to one file of one mod, and is applied when that file is loaded through `loadfile`. Zagreus Journey's entry inserts a Mac search before its Windows one. The search tries `common/Hades/Game.macOS.app/Contents/Resources`, plus the Mac app inside every folder the mod already tries, so its `hadesGameFolder` setting still works. It requires `MacOS/Game.macOS` next to the content folder.
- **A patch only applies where its anchor text matches exactly once.** If the mod file changes so the anchor no longer matches once, Hell2Pomegranate logs an error. It then loads the file unchanged, as Windows would.
- **`rom.paths.Content()` is the Mac game's content folder** (`Hades II.app/Contents/Resources/Content`), as ADR 0005 already states. The patch walks up from it to `steamapps/common`.

## Considered options

- **An upstream change to Zagreus Journey.** This remains the better long-term home. But it would have held Mac support behind someone else's release. The patch can be dropped once the mod finds Mac Hades 1 itself.
- **A loader-side fake `Hades.exe`, such as a path redirect or a stub file.** It would hide the problem without being visible in the mod's own code. It would also touch the user's Hades 1 install or lie to every mod that checks paths.
- **Documenting Zagreus Journey as unsupported.** That would leave the most-requested large mod out.

## Consequences

- `src/seams/hell2pomegranate/mod_patches.cpp` holds the table. Each entry names the mod version, the file and the reason.
- Each new entry is a deliberate addition for one mod. A mod update that moves the anchor text turns the patch off, with a log line, rather than corrupting the file.
- When Zagreus Journey detects Mac Hades 1 itself, its entry is removed.
