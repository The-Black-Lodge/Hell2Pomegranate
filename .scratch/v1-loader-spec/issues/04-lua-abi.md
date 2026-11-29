# Does the game's Lua on Mac match what Hell2Modding compiles against?

Type: research
Status: resolved
Blocked by: none

## Question

Hell2Modding links against the game's Lua and also includes Lua internals (`ldo.h`, `lobject.h`, `ltable.h`, calls `luaV_execute`, `luaH_*`, `index2addr`; `src/hades2/hades_lua.hpp`). ReturnOfModdingBase brings `lua_static` and sol2.

Find out:
- The exact Lua version in the Mac binary and any SGG modifications (e.g. `sgg::LuaTableExtensions`, custom allocator `l_malloc`, `LuaMemoryPoolSize`), and whether internal struct layouts match stock 5.2 headers.
- Whether the game's `lua_State` has the full debug, io, os and package libraries opened, since ENVY/ModUtil depend on them (see `../research/mod-template-deps.md`).
- How Hell2Modding gets hold of the game's `lua_State` and where it runs mod code relative to `sgg::ScriptManager::InitLua` / `Load`.
- Whether sol2 can bind to the game's exported Lua C API on Mac, or whether two Lua copies would end up in the process.

Findings go in `../research/lua-abi.md`.

## Answer

- The Mac game runs stock Lua 5.2.2 compiled as C++ but with `setjmp`/`longjmp` errors. Struct layouts match the stock 5.2.2 headers byte for byte on arm64. SGG added `lua_gethash`/`lua_getfieldhash`, `utf8` and `luabins`, and an optional TLSF pool that turns off when `LuaMemoryPoolSize` is 0. Compat flags are off (no global `unpack` or `loadstring`).
- The game's state opens base, coroutine, table, string, bit32, math, **debug**, luabins and utf8. **io, os and package are not in the binary at all**, so the loader has to supply them, as Hell2Modding does from its own Lua copy.
- Hell2Modding reads `sgg::ScriptManager::LuaInterface` in a `ScriptManager::Load("Main.lua")` hook and loads every mod before Main.lua runs. On Mac, `InitLua` calls `Load("Main.lua")` directly.
- On Windows there are two Lua copies glued together with forwarding hooks. On Mac the game exports 139 C API functions plus all the internals, so sol2 can bind to the game's single copy. 22 API functions were dead-stripped (e.g. `luaL_newmetatable`, `luaL_testudata`, `lua_rawgetp`, `luaopen_io`) and need a small shim built from stock 5.2.2 source.
- Full findings: [research/lua-abi.md](../research/lua-abi.md)
