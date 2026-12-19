# Borrowed files

Source files copied from upstream under their MIT licences (ADR 0003; terms in `h2-workspace notes/hell2pomegranate/CONTEXT.md`).

- `rom/`: ReturnOfModdingBase `src/` at `693360501a`, at the same relative paths so their includes resolve unchanged. Licence: `rom/LICENSE`.
- `h2m/`: Hell2Modding `src/` at `a800697` (its Lua layer and Lua bootstrap), same convention. Licence: `h2m/LICENSE`.

**Exception (hell2pomegranate-owned, same include paths):** `rom/file_manager/`, `rom/logger/`, `rom/bits/bits.hpp`, `rom/string/string.hpp`, and `rom/gui/widgets/imgui_hotkey.hpp`. Other files under `rom/string/` remain borrowed. Removed unused helpers: `threads/thread_pool`, `file_manager/cache_file`, and `gui/widgets/imgui_bitfield.hpp`.

Each borrowed file starts with a provenance line naming its upstream path and commit. Every deliberate difference from the upstream original (a Divergence) is marked with an `Hell2Pomegranate:` comment. To review an upstream change, diff the upstream file between the old and new target commits and port the change.

The platform seams these files call (logging console, paths, file watching, process bootstrap, thread IDs, hooking on frida-gum, the game's symbol map, `rom.memory`, Win32 key codes, Mod path normalisation) live in `src/seams/` under the same paths and names as upstream's Windows versions. `src/seams/common.hpp` is the precompiled prelude standing in for Hell2Modding's `common.hpp`.
