# Mod template and core dependencies: what mods actually touch

Gathered 2026-11-28 while charting the map. Facts only, no decisions.

## Sources

- SGG-Modding/Hades2ModTemplate (GitHub, shallow clone of default branch)
- Thunderstore latest at time of reading: LuaENVY-ENVY 1.2.1, SGG_Modding-Chalk 2.1.2, SGG_Modding-ReLoad 1.0.3, SGG_Modding-SJSON 1.0.3, SGG_Modding-ModUtil 4.0.1
- Hell2Modding checkout at a800697, ReturnOfModdingBase at 693360501a (from `cmake_scripts/rom.cmake`)

## Template dependencies (`src/thunderstore.toml`)

Hell2Modding-Hell2Modding 1.0.112, LuaENVY-ENVY 1.2.0, SGG_Modding-Chalk 2.1.2, SGG_Modding-ReLoad 1.0.3, SGG_Modding-SJSON 1.0.2, SGG_Modding-ModUtil 4.0.1.

All five library packages are pure Lua (~8.6k lines total) and ship no native code. **Correction (from [Windows-only surface research](windows-only-surface.md)):** SJSON does `require("lpeg")` (`hsjson.lua:416`), so the loader must also provide the LPeg C library, as Hell2Modding does.

## `rom.*` surface used by the template + core deps

| Call | Count | Defined in |
|---|---|---|
| `rom.path.combine` | 8 | ReturnOfModdingBase |
| `rom.mods` (+ `mods.on_all_mods_loaded`) | 6 | ReturnOfModdingBase (`src/lua/lua_manager.cpp`) |
| `rom.paths.Content` | 4 | Hell2Modding |
| `rom.on_import.pre` / `.post` | 5 | Hell2Modding (`src/lua_extensions/lua_manager_extension.cpp`) |
| `rom.game` (+ `rom.game.OnAnyLoad`) | 4 | Hell2Modding (game Lua globals) |
| `rom.paths.config` | 2 | ReturnOfModdingBase |
| `rom.log.warning` / `.debug` | 3 | ReturnOfModdingBase |
| `rom.config.config_file` | 2 | ReturnOfModdingBase |
| `rom.toml.decodeFromFile` | 1 | ReturnOfModdingBase (`src/lua/bindings/toml/toml_lua.cpp`) |
| `rom.path.get_parent` / `.create_directory` | 2 | ReturnOfModdingBase |
| `rom.gui.add_always_draw_imgui` | 1 | ReturnOfModdingBase (`src/lua/bindings/gui.cpp`) |
| `rom.data.on_sjson_read_as_string` | 1 | Hell2Modding (`src/lua_extensions/bindings/hades/data.cpp`) |

Plugin globals used: `_PLUGIN.guid`, `_PLUGIN.plugins_mod_folder_path` (ReturnOfModdingBase `src/lua/lua_module.cpp`).

Note: the template passes Windows-style paths (`"Game\\Animations\\GUI_Portraits_VFX.sjson"`) to `rom.path.combine`, so the Mac path functions must accept backslashes.

## Lua stdlib features the core deps rely on

- debug library, used heavily: `getinfo` 38, `getupvalue` 31, `upvaluejoin` 11, `setupvalue` 7, `upvalueid` 6, `getmetatable` 4, `traceback` 3, `getlocal`/`setlocal`, `sethook`/`gethook`, `getregistry`
- `load` (43 uses, with custom environments), `loadfile`, `require`
- `setfenv` / `getfenv` (46 uses). These don't exist in Lua 5.2, so ENVY/ModUtil must build them from the debug library. Worth confirming nothing expects the loader to supply them.
- `io.open`, `io.output`, `io.stdout`, `io.flush`, `os.remove`

So v1 must expose Lua 5.2 with the full debug, io and os libraries in the game's own `lua_State`.

**Correction (from [Lua compatibility research](lua-abi.md)):** the game already opens the full debug library. io, os and package are absent from the Mac binary and must be supplied by the loader, as Hell2Modding does on Windows. Hell2Modding's environment is not fully unsandboxed: it blocks `os.execute`, `io.popen` and `package.loadlib`.

## ImGui touchpoint

ModUtil calls `rom.gui.add_always_draw_imgui`, so even a "Lua-only" mod stack expects the ImGui layer to exist.
