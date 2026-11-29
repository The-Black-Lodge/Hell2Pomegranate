# How portable is ReturnOfModdingBase to macOS?

Type: research
Status: resolved
Blocked by: none

## Question

Most of the `rom.*` API mods use (`rom.mods`, `rom.path`, `rom.paths`, `rom.log`, `rom.config`, `rom.toml`, `rom.gui`, `_PLUGIN`) lives in ReturnOfModdingBase (fetched at `~/repos/Hell2Modding/build/_deps/rom-src`, pinned at 693360501a). Inventory it:

- Its license and whether h2macos may reuse its code.
- Every Windows dependency (Win32 APIs, DX11/DX12 ImGui backends, wndproc, polyhook, SEH, `MAX_PATH`/wide strings, MSVC-only constructs) with file references.
- Which parts are platform-neutral (sol2 bindings, mod discovery, manifest/semver, config) and could compile on clang/arm64 as-is.
- A rough size of what a Mac port would touch vs a clean reimplementation of the same Lua surface.

Findings go in `../research/rom-base-portability.md`.

## Answer

ReturnOfModdingBase is MIT, so h2macos may reuse it with attribution. Most of it is portable: about 11k lines that back the `rom.*` surface the test bed uses (mod loader, manifest and semver, `_PLUGIN`, path/paths/log/gui, ImGui bindings, toml, config). It is plain C++23 on sol2, toml++ and nlohmann. What stops it compiling on Mac is a few `<windows.h>` include edges (`rom.hpp`, `logger.hpp`, `directory_watcher.hpp`), about 15 Win32 call sites, and some clang/libc++ problems: sol2 3.3.0 needs a patch, `clock_cast` is missing, and float `from_chars` needs macOS 26.
The Windows-only parts are `rom.memory` (about 4.6k lines; PolyHook2 and asmjit, x86-64-only, and the test bed doesn't use it but it's wired into `lua_module.hpp`), crash handling, thread suspension, the ASI loader, and roughly 600 lines of process, path and file-watcher glue. These get dropped or rewritten as about 500 new Darwin lines. ROM base contains no ImGui backend code.
A clean rewrite of the same Lua surface would not be much smaller than porting it, because the bulk (ImGui, toml and config bindings) is already portable and mods depend on exactly how it behaves. Note: `build/_deps/rom-src` is stale (`abed48d`, not the pinned `693360501a`).
Findings: [research/rom-base-portability.md](../research/rom-base-portability.md)
