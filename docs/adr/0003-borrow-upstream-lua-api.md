# 3. Own core, borrowed upstream files for the rom API

Status: accepted (2026-11-29). Resolves issue #7. Terms are defined in [CONTEXT.md](../../CONTEXT.md).

## Context

Mods must run unchanged, so the rom API's exact behaviour is the contract. That includes config_file semantics, TOML decoding, ImGui signatures, load order, and GUID parsing.

ReturnOfModdingBase (MIT) holds about 11k lines of portable C++ behind that surface. It also reaches `<windows.h>` through a few headers, about 15 Win32 call sites, and x86-only `rom.memory` ([portability research](../../.scratch/v1-loader-spec/research/rom-base-portability.md)).

Hell2Modding adds a ~5.8k-line Lua layer (`src/lua_extensions/`, `hades2/hades_lua.hpp`). Its native halves sit on game hooks resolved through the Windows PDB.

Upstream moves slowly. ReturnOfModdingBase had 11 commits in the year to 2026-11-29, about half in `rom.memory`/asi code. A full rewrite would not be much smaller and would have to re-derive every quirk. A fork would carry upstream's Windows build and its `rom.memory` coupling.

## Decision

- **Own core plus Borrowed files.** Hell2Pomegranate owns its core (proxy loader, overlay, symbol table, Lua binding to the game's exported API per #5). Portable, behaviour-defining files are copied mostly verbatim under their MIT notices. Sources: ReturnOfModdingBase (`lua_manager`, `lua_module`, manifest and semver handling, the `path`/`paths`/`log`/`gui`/`toml`/`config` bindings, the ImGui binding) and Hell2Modding's Lua layer. Each Borrowed file records its upstream file and commit. In Hell2Modding's bindings the Lua-facing half stays verbatim. The native half is rewritten against the Mac symbol map and frida-gum.
- **Upstream-shaped Platform seams.** Borrowed files keep calling upstream's internal interfaces. Hell2Pomegranate implements them for macOS under the same paths, names and shapes: `logger/logger.hpp` (`LOG(...)`), `hooking::detour_hook_helper` (frida-gum), `big::hades2_symbol_to_address` (Mac symbol table), `directory_watcher` (mtime polling or FSEvents), `rom/rom.hpp`, thread IDs, and so on. Upstream diffs then apply almost cleanly.
- **Unsupported APIs stay present.** `rom.memory` keeps its table. Every function raises an error naming itself and saying it is not supported on macOS (x86-only). Its native members are cut from the Borrowed `lua_module`/`lua_manager`, so asmjit and PolyHook2 never enter the build. Other Windows-only parts follow the same pattern.
  - *Amended 2026-11-29 by the maintainer (#22):* `rom.memory.scan_pattern` returns a null pointer instead of raising. That matches upstream when a pattern does not match, so mods take their own fallback. The plan is a table of known Windows patterns mapped to Mac equivalents found by symbol name. `dynamic_hook` works on a mapped function. `dynamic_hook_mid` works only where the table holds a hand-written Mac patch. `pointer` reads and writes work in general. Everything else in `rom.memory` still raises.
- **Mod-visible Windows behaviour is kept:**
  - **Key codes:** `ImGui.Hotkey` takes and returns Windows virtual-key codes, translated from SDL keys.
  - **Mod paths:** every path a mod hands to the loader (`rom.path.*`, `io`, `os`, `loadfile`/`dofile`, `rom.toml`, `rom.config`) is treated as Windows-shaped, with `\` normalised to `/`. The game's file layer gets the same rule when `rom.data` lands.
  - **Platform accidents** are reproduced case by case, for example NTFS-like sorted `get_files`/`get_directories` and text-mode `\r` stripping. Case-sensitive volumes are unsupported, not emulated.
- **Loader identity is Hell2Modding's.** `g_project_name` is `Hell2Modding`, so the loader-dependency skip (`lua_manager.hpp:277-288` at `693360501a`) and mod checks work unchanged. The reported version is the Target upstream's. The skip accepts `Hell2Modding-Hell2Modding` only. There is no `hell2pomegranate-hell2pomegranate` package. People see the name Hell2Pomegranate (UI, logs, files, README).
- **One pinned Target upstream:** Hell2Modding `a800697` with ReturnOfModdingBase `693360501a`. The maintainer decides each bump from following the community. A bump is its own ticket: diff the Borrowed files between the old and new commits, port the changes, update the reported version. Hell2Modding PR #49 (`rom.mod_settings`) is adopted that way once it ships.
- **Library versions are the Target upstream's pins:** sol2 v3.3.0, toml++ v3.4.0, Dear ImGui 1.90.5, cpp-semver v0.3.2, magic_enum v0.9.5, nlohmann/json, unordered_dense, with minimal patches:
  - the known one-line sol2 fix for Apple clang 21 (`optional_implementation.hpp:2194`);
  - the floating-point `std::from_chars` calls (`toml_type_converter.hpp:223,230`) replaced by `strtof_l`/`strtod_l` with an explicit C locale, because the game imports `setlocale`.
  The minimum macOS is **13.3**. Borrowed code uses `std::format` throughout. Apple's libc++ only formats floating-point values from 13.3 (amended 2026-11-29 by the maintainer; the game itself runs on macOS 11+).
- **Every departure from a Borrowed file's upstream original is a recorded Divergence.**

## Considered options

- **Fork or vendor ReturnOfModdingBase whole:** cherry-picking upstream would be easier. We would inherit its MSVC build and Windows layout. We would also inherit the `rom.memory` coupling in core headers, for an upstream that changes a few times a year.
- **Reimplement the rom API:** we would own all of it, but would have to re-derive behaviour mods depend on, for little size saving.
- **hell2pomegranate-native seams:** a cleaner core, but every Borrowed file would diverge and every upstream change would need translating.
- **Newest library versions:** fewer patches, but silent behaviour drift (sol2 conversions, ImGui API).
- **Keep macOS 11 as the minimum:** would mean bundling a `std::format` replacement or rewriting float formatting across borrowed files, for a shrinking group of players.

## Consequences

- Upstream's internal names (`big::`, a string-keyed symbol map) live on in our core behind the seams. Code that is purely ours keeps its own style.
- Answering "what does Windows do?" means diffing a Borrowed file against the Target upstream.
- The build has to support C++23 for Borrowed files with clang/libc++ (no `clock_cast`: use `file_clock::to_sys`), alongside our C and ObjC++ code. That is the build-system item on the map.
