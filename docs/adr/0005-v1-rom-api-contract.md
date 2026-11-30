# 5. The v1 rom API contract

Status: accepted (2026-11-29). Resolves issue #13. Terms are defined in [CONTEXT.md](../../CONTEXT.md).

## Context

"Existing mods run unchanged" needs a concrete line for v1. ADR 0003 settles how the rom API is provided (Borrowed files behind Platform seams, Windows-visible behaviour kept, Unsupported APIs raising). It doesn't settle how much of the surface v1 commits to. The inputs: the Windows-only inventory (#12) found that 145 of 171 sampled Lua mods use only the core namespaces. The maintainer's own mods (Jowday) and the template core run today (#16). zerp-WeaponFusion has been made to run (#20-#23), and it showed what one popular non-core mod needs: lovely patches, SJSON overlay files, and x86 `rom.memory` patches. Zagreus Journey needs Hades 1 on Mac and is deferred (#15).

## Decision

- **Scope.** v1 is what runs now plus the core surface. Zagreus Journey's needs are a v1.x target.
- **Guaranteed (behaves as the Target upstream):**
  - The core namespaces: `rom.mods`, `rom.on_import`, `rom.game`, `rom.path`, `rom.paths`, `rom.log`, `rom.gui`, `rom.ImGui`, `rom.toml`, `rom.config`, `rom.inputs`, and the SJSON hooks (`rom.data.on_sjson_read_as_string`). `rom.paths.Content` points at the Mac content folder. `rom.inputs` takes Windows Key codes.
  - Upstream's `_PLUGIN` fields and folder layout: `plugins/<GUID>`, `plugins_data/<GUID>` (including `Hell2Modding-SJSON/`), `config/`, with the GUID taken from the folder name. The paths v1 gives mods are absolute macOS paths. Mod paths stay Windows-tolerant (`\` normalised). Mods that take loader-given paths apart by `\` aren't supported. None of the 13 mods checked does.
  - Lovely patches, mod `.pkg` packages and SJSON overlay files.
  - Lua libraries: the standard set, as upstream opens it, plus `lpeg`.
- **Partly supported, with stated limits:**
  - `rom.data`: `draw_set_mesh_visible`, plus (added 2026-11-29 for AspectYoungMel, #24) `add_granny_file`, `load_package_overrides_get`/`_set` and `get_hash_guid_from_string`/`get_string_from_hash_guid`, plus (added 2026-11-29 for Zagreus Journey, #15) the `register_*` file functions. The other draw functions, `reload_game_data` and `add_package_file` raise "not yet supported".
  - `rom.memory`, through the table of Known patterns (ADR 0003 as amended):
    - `scan_pattern` returns the Mac function for a known pattern, and null otherwise;
    - `dynamic_hook` works for integer and pointer signatures;
    - `dynamic_hook_mid` works only with a hand-written Mac equivalent. *Amended 2026-11-30 (#36):* the mod file and callback must also be exactly the same as in the test;
    - `pointer` reads and writes work;
    - the rest raises.
- **Present but raising "not yet supported on macOS"**: `rom.data.reload_game_data`, `draw_swap_to_variant` and `draw_restore_stock` (#30). On Mac the game functions upstream hooks for them are inlined; no sampled mod uses them.
- **Amended 2026-11-29 (#30-#32):** `rom.gpk`, `rom.extent` (the game's own extents; upstream's extra outlines, AI vectors and blast circles need functions the Mac build doesn't expose) and the rest of `rom.data` (`add_package_file`, `draw_set_visible`, `draw_dump_pool_stats`, `draw_populate_entry_textures`) are supported.
- **Amended 2026-11-29 (#25-#27):** `rom.socket` (LuaSocket), `rom.tolk` and `rom.discord` are now guaranteed. `rom.tolk` speaks through VoiceOver when it's running, and through `AVSpeechSynthesizer` otherwise, in place of Tolk's screen-reader drivers and SAPI fallback. `rom.discord` uses Discord's Unix socket in place of the Windows named pipe.
- **Amended 2026-11-29 (Zagreus Journey, #15):** `rom.audio` (#28) and `rom.tethers` (#29) are now guaranteed. They came in with what Zagreus Journey needs, along with mod map, voice and movie files, the larger game tables Hell2Modding provides, and Hades 1 detection through a Known mod patch (ADR 0006).
- **Undefined names are `nil`.** A name Hell2Modding doesn't define stays `nil`, as on Windows, and doesn't raise. zerp-WeaponFusion passes the misspelt `rom.paths.Context` to `rom.path.combine`, which skips the `nil`, and the mod works on Windows only because of that.
- **`rom.mod_settings` isn't in v1.** It comes from Hell2Modding PR #49 (open at the time of writing). When it merges, adopting it is a bump ticket in two parts: the config API first, the native mod menu second. Until then the name is `nil`, as on every released Hell2Modding.
- **Windows-native mods load, with warnings.** Mods that ship `.asi`/`.dll`/`.exe` files (Hades2ModExtension and the mods that depend on it, Coop and AGON, plus mods that run bundled `.exe` tools) still have their Lua loaded, as on Windows. h2macos states that their native parts can't run, in three places: a "Can't run on macOS" section in the README, a warning per mod in the boot log, and a warning at install time (`scripts/install-mod.sh` now, the Mod installer later).

## Considered options

- **Grow v1 to Zagreus Journey's surface:** that would hold v1 behind the Hades 1 question (#15) and `rom.tethers`.
- **Undefined names raise:** clearer errors, but it breaks mods that work on Windows by accident (WeaponFusion).
- **Port `rom.mod_settings` from the open PR now:** it risks building against an API that may still change before it merges.
- **Windows-shaped paths in `_PLUGIN`:** they'd match Windows text exactly, but every `io`/`os` call and every path into the game would need translating back, and macOS paths can contain `\`.
- **LuaSocket in v1:** it's only a build change and would unlock Archipelago and the speedrun timers. It stays a v1.x ticket to keep v1's scope.
- **Refuse to load Windows-native mods and their dependants:** clearer for players, but loading would then differ from Windows, which ADR 0003 avoids.

## Consequences

- The README's status section lists the contract's three groups (guaranteed, partly supported, not yet supported), and keeps a "Can't run on macOS" section.
- Every Unsupported API in the list above has its own v1.x ticket. Whichever lands next is the maintainer's call.
- New Known patterns are added mod by mod, each naming the mod and file it comes from. When a mod changes its pattern, the table entry goes stale and the mod gets its own fallback, as it would on Windows after a game update.
