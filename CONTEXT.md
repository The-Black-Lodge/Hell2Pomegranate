# h2macos

A native macOS mod loader for Hades II that runs Hell2Modding mods unchanged. This glossary names the concepts used in code, tickets, and ADRs.

## Language

### Upstream and what we take from it

**Upstream**:
ReturnOfModdingBase and Hell2Modding. That Windows loader defines the mod-facing behaviour h2macos reproduces. h2macos takes code from it but is not a fork of it.
_Avoid_: parent project, base

**Target upstream**:
The single Hell2Modding commit, and the ReturnOfModdingBase commit it pins, whose rom API h2macos currently matches. It changes only by a deliberate bump.

**Borrowed file**:
A source file copied from Upstream into h2macos under its MIT notice. It records the upstream file and commit it came from. Later upstream changes can be reviewed as a diff.
_Avoid_: vendored file, ported file

**Platform seam**:
An internal interface that Borrowed files depend on (logging, hooking, symbol lookup, file watching, process bootstrap). h2macos implements each one for macOS under the same name and shape as Upstream's.
_Avoid_: shim, adapter

**Divergence**:
A deliberate, recorded difference between a Borrowed file and its upstream original.

### The mod-facing surface

**rom API**:
The Lua tables a mod sees under `rom.*` (plus `ImGui`), with Upstream's names, arguments, and behaviour as the contract.
_Avoid_: the API, bindings

**Loader identity**:
The name and version the loader presents to mods through the rom API. It is Hell2Modding's (`Hell2Modding-Hell2Modding`, and the Hell2Modding version whose rom API h2macos matches). Manifests and checks work unchanged. People see the name h2macos.
_Avoid_: project name

**Unsupported API**:
A part of the rom API that cannot work on macOS, or does not yet. It stays present. Each function raises an error that names the function and says it is not supported on macOS (or "not yet supported"). A name Upstream does not define at all is `nil`, as on Windows.
_Avoid_: stub, missing API

**v1 contract**:
The rom API parts that h2macos v1 matches to the Target upstream. It also names partly supported parts and Unsupported APIs that stay present (ADR 0005).

**Known pattern**:
A Windows byte pattern that a mod scans for with `rom.memory.scan_pattern`. The h2macos table maps it to the same Mac function by symbol name. Some entries include a Mac mid-function hook. Any other pattern finds nothing.
_Avoid_: signature, sig

**Known mod patch**:
A small text patch h2macos applies to one file of one mod as it loads. It covers a Windows-only check in the mod's own Lua (such as looking for an `.exe`). It applies only where its anchor text matches exactly once. Otherwise the file loads unchanged (ADR 0006).
_Avoid_: mod fix, hotfix

**Platform accident**:
A mod-visible behaviour that Windows produces only because of the operating system. Example: directory listings sorted by name. h2macos reproduces these where it is practical, each as a recorded Divergence.

**Mod path**:
A file path a mod hands to the loader (through `rom.*`, `io`, `os`, `loadfile`, and the like). It is treated as Windows-shaped, so `\` counts as a separator.

**Key code**:
The number a mod receives from or passes to `ImGui.Hotkey`. It is always a Windows virtual-key code, on Mac too.

### Mods and installing them

**Windows-native mod**:
A mod that ships Windows executable code (`.asi`, `.dll`, `.exe`), such as Hades2ModExtension, Coop, or AGON. That code cannot run on macOS. h2macos still loads the mod's Lua, as Windows would, and warns that parts of it will not work.
_Avoid_: native mod, DLL mod

**Mod installer**:
The Terminal app in its own repository that installs h2macos and Thunderstore packages with their dependencies. It skips the Hell2Modding dependency, because h2macos takes its place. It warns about Windows-native mods.
_Avoid_: mod manager, package manager
