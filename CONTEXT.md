# h2macos

A native macOS mod loader for Hades II that runs Hell2Modding mods unchanged. This glossary names the concepts the project's code, tickets and ADRs talk about.

## Language

### Upstream and what we take from it

**Upstream**:
ReturnOfModdingBase and Hell2Modding, the Windows loader whose mod-facing behaviour h2macos reproduces. h2macos takes code from it but isn't a fork of it.
_Avoid_: parent project, base

**Target upstream**:
The single Hell2Modding commit, and the ReturnOfModdingBase commit it pins, whose rom API h2macos currently matches. It changes only by a deliberate bump.

**Borrowed file**:
A source file copied from Upstream into h2macos under its MIT notice. It records the upstream file and commit it came from, so later upstream changes can be reviewed as a diff.
_Avoid_: vendored file, ported file

**Platform seam**:
An internal interface that Borrowed files depend on (logging, hooking, symbol lookup, file watching, process bootstrap). h2macos implements each one for macOS under the same name and shape as Upstream's.
_Avoid_: shim, adapter

**Divergence**:
A deliberate, recorded difference between a Borrowed file and its upstream original.

### The mod-facing surface

**rom API**:
The Lua tables a mod sees under `rom.*` (plus `ImGui`), with Upstream's names, arguments and behaviour as the contract.
_Avoid_: the API, bindings

**Loader identity**:
The name and version the loader presents to mods through the rom API. It's Hell2Modding's (`Hell2Modding-Hell2Modding`, and the Hell2Modding version whose rom API h2macos matches), so manifests and checks work unchanged. People see the name h2macos.
_Avoid_: project name

**Unsupported API**:
A part of the rom API that can't work on macOS, or doesn't yet. It stays present, and each function raises an error naming the function and saying it isn't supported on macOS (or "not yet supported"). A name Upstream doesn't define at all is `nil`, as on Windows.
_Avoid_: stub, missing API

**v1 contract**:
The parts of the rom API h2macos v1 guarantees to behave as the Target upstream's, the parts it supports only partly, and the Unsupported APIs it keeps present (ADR 0005).

**Known pattern**:
A Windows byte pattern that a specific mod scans for with `rom.memory.scan_pattern`, listed in h2macos's table with the same function in the Mac binary, found by symbol name. Some come with a hand-written Mac equivalent of the mod's mid-function hook. Any other pattern finds nothing.
_Avoid_: signature, sig

**Known mod patch**:
A small text patch h2macos applies to one file of one mod as it loads, for a Windows-only check in the mod's own Lua (such as looking for an `.exe`). It applies only where its anchor text matches exactly once; otherwise the file loads unchanged (ADR 0006).
_Avoid_: mod fix, hotfix

**Platform accident**:
A mod-visible behaviour that Windows produces only because of the operating system, such as directory listings coming back sorted by name. h2macos reproduces these where it's practical, each as a recorded Divergence.

**Mod path**:
A file path a mod hands to the loader (through `rom.*`, `io`, `os`, `loadfile` and the like). It's treated as Windows-shaped, so `\` counts as a separator.

**Key code**:
The number a mod receives from or passes to `ImGui.Hotkey`. It is always a Windows virtual-key code, on Mac too.

### Mods and installing them

**Windows-native mod**:
A mod that ships Windows executable code (`.asi`, `.dll`, `.exe`), such as Hades2ModExtension, Coop or AGON. That code can't run on macOS. h2macos still loads the mod's Lua, as Windows would, and warns that parts of it won't work.
_Avoid_: native mod, DLL mod

**Mod installer**:
The command-line tool, planned in its own repository, that installs h2macos and installs Thunderstore packages with their dependencies. It skips the Hell2Modding dependency, because h2macos takes its place, and it warns about Windows-native mods. `scripts/install-mod.sh` stands in for it until it exists.
_Avoid_: mod manager, package manager
