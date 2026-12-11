# Hell2Pomegranate

A native macOS mod loader for Hades II that runs Hell2Modding mods unchanged. This glossary names the concepts used in code, tickets, and ADRs.

## Language

### Upstream and what we take from it

**Upstream**:
ReturnOfModdingBase and Hell2Modding. That Windows loader defines the mod-facing behaviour Hell2Pomegranate reproduces. Hell2Pomegranate takes code from it but is not a fork of it.
_Avoid_: parent project, base

**Target upstream**:
The single Hell2Modding commit, and the ReturnOfModdingBase commit it pins, whose rom API Hell2Pomegranate currently matches. It changes only by a deliberate bump.

**Borrowed file**:
A source file copied from Upstream into Hell2Pomegranate under its MIT notice. It records the upstream file and commit it came from. Later upstream changes can be reviewed as a diff.
_Avoid_: vendored file, ported file

**Platform seam**:
An internal interface that Borrowed files depend on (logging, hooking, symbol lookup, file watching, process bootstrap). Hell2Pomegranate implements each one for macOS under the same name and shape as Upstream's.
_Avoid_: shim, adapter

**Divergence**:
A deliberate, recorded difference between a Borrowed file and its upstream original.

### The mod-facing surface

**rom API**:
The Lua tables a mod sees under `rom.*` (plus `ImGui`), with Upstream's names, arguments, and behaviour as the contract.
_Avoid_: the API, bindings

**Loader identity**:
The name and version the loader presents to mods through the rom API. It is Hell2Modding's (`Hell2Modding-Hell2Modding`, and the Hell2Modding version whose rom API Hell2Pomegranate matches). Manifests and checks work unchanged. People see the name Hell2Pomegranate.
_Avoid_: project name

**Unsupported API**:
A part of the rom API that cannot work on macOS, or does not yet. It stays present. Each function raises an error that names the function and says it is not supported on macOS (or "not yet supported"). A name Upstream does not define at all is `nil`, as on Windows.
_Avoid_: stub, missing API

**v1 contract**:
The rom API parts that Hell2Pomegranate v1 matches to the Target upstream. It also names partly supported parts and Unsupported APIs that stay present (ADR 0005).

**Known pattern**:
A Windows byte pattern that a mod scans for with `rom.memory.scan_pattern`. The Hell2Pomegranate table maps it to the same Mac function by symbol name. Some entries include a Mac mid-function hook. Any other pattern finds nothing.
_Avoid_: signature, sig

**Known mod patch**:
A small text patch Hell2Pomegranate applies to one file of one mod as it loads. It covers a Windows-only check in the mod's own Lua (such as looking for an `.exe`). It applies only where its anchor text matches exactly once. Otherwise the file loads unchanged (ADR 0006).
_Avoid_: mod fix, hotfix

**Platform accident**:
A mod-visible behaviour that Windows produces only because of the operating system. Example: directory listings sorted by name. Hell2Pomegranate reproduces these where it is practical, each as a recorded Divergence.

**Mod path**:
A file path a mod hands to the loader (through `rom.*`, `io`, `os`, `loadfile`, and the like). It is treated as Windows-shaped, so `\` counts as a separator.

**Key code**:
The number a mod receives from or passes to `ImGui.Hotkey`. It is always a Windows virtual-key code, on Mac too.

### Mods and installing them

**Windows-native mod**:
A mod that ships Windows executable code (`.asi`, `.dll`, `.exe`), such as Hades2ModExtension, Coop, or AGON. That code cannot run on macOS. Hell2Pomegranate still loads the mod's Lua, as Windows would, and warns that parts of it will not work.
_Avoid_: native mod, DLL mod

**Mod installer**:
The Terminal app in its own repository that installs Hell2Pomegranate from its GitHub release, and Thunderstore mods with their dependencies. Hell2Pomegranate takes the place of the Hell2Modding dependency. It warns about Windows-native mods.
_Avoid_: mod manager, package manager

**Dev data folder**:
A persistent writable copy that Hell2Pomegranate makes for a local mod that replaces an installed mod. It sits at `dev_data/<guid>` under the Hell2Pomegranate application support folder. The loader copies the installed `plugins_data/<guid>` folder into it, one time. The local mod reads and writes the copy. The installed folder stays untouched.
_Avoid_: cache, dev folder

**Local data folder**:
The data folder of a local mod in dev mode: the `./plugins_data` entry of its project, its dev data folder, or `plugins_data/<guid>`. The `_PLUGIN` data paths, Lua paths in `plugins_data/<guid>`, and the startup scans all use it.
_Avoid_: project data, mod data root

### When the game stops

**Crash report**:
A text file that Hell2Pomegranate writes when the game crashes or stops because of an error. Its name is `crash-YYYYMMDD-HHMMSS-<pid>.txt`, and it is in the mod folder. There is one report for each game start that crashes. Hell2Pomegranate never removes or changes a report.
_Avoid_: dump, crash log
