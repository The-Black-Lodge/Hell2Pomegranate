# Map every game symbol Hell2Modding needs onto the Mac binary

Type: task
Status: resolved
Blocked by: none

## Question

Hell2Modding resolves ~130 game symbols by name through `big::hades2_symbol_to_address` (PDB on Windows, `src/hades2/pdb_symbol_map.hpp`). On the Mac binary, a first `nm` pass finds all but 29 by name.

**Do these first** (they back the priority mods, see [priority mods](../research/priority-mods.md)): the `rom.data` file-redirection hooks `sgg::PlatformFile::CreateStream`, `CreateStreamWithRetry` and `PlatformOpenFile` (all missing by name; candidates on Mac include `FileStreamRead`, `sgg::PlatformFile::ReadAllBytes`, `FixupDataPaths` and The Forge's file layer); `sgg::Thing::ShiftLocation` for `rom.tethers`; and the symbols behind `rom.audio.load_bank`, `rom.data.get_hash_guid_from_string` and `rom.inputs`.

Already found ([asset compat](../research/mod-asset-compat.md)): `fsGetFilesWithExtension(ResourceDirectory, …)` exists as a local symbol at `0x100200e6c`.

Produce a table of every symbol Hell2Modding and ReturnOfModdingBase look up (name, what it's used for, Mac address/mangled name or "missing"). For each missing one, find out why: inlined, renamed, Windows-only (e.g. `PlatformAnalytics`, `ForgeRenderer`), moved into a framework, or stripped. Note any that would need pattern scanning instead.

This decides whether h2macos can resolve everything from the Mach-O symbol table, or needs signatures. Note from the [Lua compatibility research](../research/lua-abi.md): `sgg::` symbols are local, not exported, so `dlsym` won't find them; the table must be parsed directly (or via frida-gum). Known already ([ImGui research](../research/imgui-metal-sdl.md)): `sgg::ScriptManager::Update`, which Hell2Modding hooks to build ImGui frames (`src/gui/renderer.cpp:693`), is absent; candidate substitutes are `sgg::App::Update(float)`, `sgg::IrisApp::Update(float)` (local `t` symbols) or a swizzle of `-[GameController draw]`. Also `luaL_loadbufferx`, `lua_pcallk` and `lua_load` are exported but called directly by the game, so they need inline hooks ([lovely-lib research](../research/lovely-lib-macos.md)).

Also from the [hooking research](../research/arm64-hooking.md): Hell2Modding's ~20 mid hooks that extend static arrays should become patches of the ADRP+ADD pairs that address them on arm64 (found so far: 4 sites for `sHashes`, 3 for `sBuffer`, 4 for `sIndices`). Confirm the complete site list, including `sStringsBuffer` and `sTempStringsBuffer`, and check that no pointer to these arrays is stored anywhere else.

Output in `../research/mac-symbol-map.md`.

## Answer

101 of the 133 names Hell2Modding looks up resolve straight from the Mac symbol table, matched on demangled names with the code (`t`) hit preferred. The other 32 are inlined (12), renamed or replaced (7), compiled out or Windows-only (6), absent (`ScriptManager::Update`), or extras not chased down (6). None needs a byte-signature scan.
- **`rom.data`:** hook `FileStreamOpen` (0x10005a1d8, The Forge's `PlatformOpenFile`, with an extra leading `IFileSystem*`), `FileStreamRead` and `fsAppendPathComponent`. `CreateStream*` are inlined, but every open goes through `gSystemFileIO` (writable `__DATA`, `GetFileSize` still slot 7).
- **`rom.tethers`:** `Thing::ShiftLocation` is inlined as `vtbl[16]` (`SetLocation`) of `GetLocation() + delta`, so h2macos implements it.
- **`rom.audio`, `get_hash_guid_from_string`, `rom.inputs`:** symbols present, but `Lookup`, `LoadBank` and `RegisterDebugKey` need arm64 call shims.
- **Static arrays:** 15 ADRP+ADD sites in 5 functions, with `gStringBuffer` the only stored pointer (to `sBuffer`).

Findings: [mac-symbol-map.md](../research/mac-symbol-map.md)
