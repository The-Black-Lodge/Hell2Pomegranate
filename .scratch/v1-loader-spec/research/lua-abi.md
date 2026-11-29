> **Correction (2026-11-28, from [mac-symbol-https://github.com/The-Black-Lodge/h2macos/issues/1](mac-symbol-https://github.com/The-Black-Lodge/h2macos/issues/1)):** `sgg::LuaTableExtensions::Float` (0x1002b6240) and `::Bool` do exist on Mac.

# Lua ABI: the Mac game's Lua vs what Hell2Modding builds against

Gathered 2026-11-28 for [ticket 04](https://github.com/The-Black-Lodge/h2macos/issues/5). Facts only, no decisions.

## Sources

- Mac binary: `Hades II.app/Contents/MacOS/Hades II` (Steam build 1.143476, arm64). Static analysis only: `nm`, `dyld_info -exports/-fixups`, `objdump --macho -d` (Xcode llvm-objdump). Addresses below are unslid VM addresses from that build.
- Stock Lua 5.2.2 source tarball from lua.org (`lua-5.2.2.tar.gz`), used for diffing and for an `offsetof` program compiled for arm64 with clang.
- Hell2Modding at a800697 (paths relative to `~/repos/Hell2Modding`). Its Lua is `build/_deps/lua_static-src` (fork `xiaoxiao921/lua-fork-hades2` @ e2f0a33), ReturnOfModdingBase is `build/_deps/rom-src` @ 693360501a, sol2 v3.3.0.

## 1. Lua version and SGG modifications

**Version: stock Lua 5.2.2 layout, compiled as C++, errors via `setjmp`/`longjmp`.**

- `_VERSION` string is `"Lua 5.2"`. `lua_version` returns `G(L)->version` from `global_State+0x110` (`_lua_version` at 0x1000141f8). That offset is where stock 5.2.2 puts `version`.
- `LUA_REGISTRYINDEX` is `-1001000` (`mov w1,#0xb9d8; movk #0xfff0,lsl16`, e.g. in `_luaL_openlibs` at 0x10002cba4), so `LUAI_MAXSTACK = 1000000`, the stock 32-bit-int value.
- `luaS_hash(const char*, size_t, unsigned seed)` and `luaS_eqlngstr` exist. Both first appear in 5.2.1/5.2.2, so this is at least 5.2.2.
- The core is compiled as **C++**. The Lua C API (`lua_*`, `luaL_*`, `luaopen_*`) is `extern "C"`, but the internals are C++-mangled, e.g. `__Z12luaV_executeP9lua_State`, `__Z8luaH_newP9lua_State`, `__Z10luaD_throwP9lua_Statei`. Windows does the same: Hell2Modding's own comment quotes an `ltable.cpp` path from SGG's tree (`src/main.cpp:2931-2933`).
- Even though the core is C++, Lua errors **do not use C++ exceptions**. `luaD_throw` calls `_longjmp` (0x10001eec0) and `luaD_rawrunprotected` calls `_setjmp` (0x10001ef30). So C++ destructors in frames between a `lua_error` and its `pcall` are skipped, as with stock C Lua. Do not define `SOL_USING_CXX_LUA`.

**Struct layouts match stock 5.2.2 on LP64 exactly.** I compiled stock headers for arm64 and printed `offsetof`/`sizeof`, then checked them against the game's code:

| Item | Stock 5.2.2 arm64 | Game evidence |
|---|---|---|
| `sizeof(lua_State)` | 0xd0 | `lua_newthread` → `luaC_newobj(L, 8, 0xd0, …)` |
| `L->top / l_G / ci` | 0x10 / 0x18 / 0x20 | `lua_gettop`, `lua_settop`, `lua_newthread` |
| `L->stack/stacksize/nny` | 0x38 / 0x40 / 0x44 | `lua_newthread` stores `xzr, 0x1_0000_0000` at +0x38 |
| `L->hookmask/allowhook/basehookcount/hook` | 0x48 / 0x49 / 0x4c / 0x58 | `lua_newthread` |
| `L->errorJmp/errfunc/base_ci` | 0x70 / 0x78 / 0x80 | `lua_newthread` |
| `sizeof(LG)` = state + global_State | 0xd0 + 0x1f0 = 0x2c0 | `lua_newstate` allocates 0x2c0 |
| `G->GCdebt / strt / seed / version / mt[]` | 0x18 / 0x30 / 0x50 / 0x110 / 0x1a8 | `lua_newthread`, `lua_getfieldhash`, `lua_gethash`, `lua_version`, `lua_getmetatable` |
| `sizeof(TValue)`, tag | 16, `int tt_` at +8, `&0xf` | `lua_type`, `lua_pushinteger` (no NaN-tagging) |
| `sizeof(Table)` | 0x40 | `luaH_new` → `luaC_newobj(L, 5, 0x40, …)` |
| `TString.len`, `Udata` header | +0x10, 0x28 | `lua_rawlen`, `lua_newuserdata` returns `u+0x28` |
| `lua_Number` / `lua_Integer` | double / ptrdiff_t | `lua_pushinteger` does `scvtf d0, x1` |

**Compat flags are off.** There is no `loadstring` string in the binary, and `luaopen_table` (0x10002798c) only does `createtable` + `setfuncs` with no `setglobal("unpack")`. So `LUA_COMPAT_ALL` is not defined: no global `unpack`, `loadstring`, `table.maxn`, `math.log10` or `module`. `setfenv`/`getfenv` don't exist, as expected for 5.2. ENVY/ModUtil build them from `debug.*`.

**SGG additions:**

- `lua_gethash(L, str, len)` (0x10001d92c): returns `luaS_hash(str, len, G(L)->seed)` for 1 ≤ len ≤ 40 (short strings), otherwise 0.
- `lua_getfieldhash(L, idx, hash, str, len)` (0x10001d95c): looks up a field by a precomputed hash. It walks `G->strt` directly to find the interned string. It pairs with the ~hundreds of `sgg::LuaHashKeys::*` globals.
- Extra libraries: `luaopen_utf8` (a 5.3-style backport), `luaopen_luabins` plus `luabins_load/save/savebuffer`. Exported data: `luaO_nilobject_`, `luaT_typenames_`, `luaP_opmodes`, `luai_ctype_`, `luaO_log2`.
- No `LuaTableExtensions` symbol exists on Mac. The closest is `sgg::ScriptManager::Extensions` (bss data).
- **Allocator** (in `sgg::ScriptManager::InitLua`, 0x10033f318–0x10033f370): if `sgg::ConfigOptions::LuaMemoryPoolSize` (bss 0x1062ab670) is ≥ 1, the game `malloc`s `(size<<20)|0x1988` bytes, makes a TLSF pool (`tlsf_create_with_pool`) and uses `l_alloc` (0x100350394) on it. Otherwise it uses `l_malloc` (0x10035073c), which is plain `realloc`/`free`. Hell2Modding forces the pool size to 0 before the original `InitLua` runs (`src/main.cpp:1566-1574`). The same trick applies on Mac and yields the system allocator.
- The panic handler is `l_panic` (0x10035076c), which logs `"PANIC: LUA error (%s)"`. When `ConfigOptions::VerboseScriptLogging` (0x1062ab674) is set, the game also pushes `l_msghandler` as the pcall error handler.

**Hell2Modding's Lua fork = stock 5.2.2 plus two indirections.** `diff -r -I '\$Id:'` against lua.org's 5.2.2 shows only:

- `luaO_nilobject` becomes `(TValue*)luaO_nilobject_external_address` (`lua_static-src/lobject.h:588-589`, `lobject.c:27`)
- `dummynode` becomes `(Node*)dummynode_external_address` (`lua_static-src/ltable.c:67-68`, `ltable.h:20`)

It is built as C (`rom-src/cmake_scripts/lua.cmake:35`, `LUA_BUILD_AS_CXX OFF`) and pinned in `cmake_scripts/rom.cmake:3-7`. So the 5.2.2 headers Hell2Modding includes (`src/hades2/hades_lua.hpp:11-18`) describe the Mac game's structs correctly.

## 2. Which standard libraries the game's `lua_State` has

The game's `luaL_openlibs` (0x10002cb50) walks a `loadedlibs` table at `__DATA_CONST` 0x100489f98 (resolved via `dyld_info -fixups`):

| name | function |
|---|---|
| `_G` | `luaopen_base` |
| `coroutine` | `luaopen_coroutine` |
| `table` | `luaopen_table` |
| `string` | `luaopen_string` |
| `bit32` | `luaopen_bit32` |
| `math` | `luaopen_math` |
| `debug` | `luaopen_debug` |
| `luabins` | `luaopen_luabins` |
| `utf8` | `luaopen_utf8` |

`InitLua` calls `luaL_openlibs`. On the VerboseScriptLogging path it also calls `luaopen_debug` again (0x10033f3c4–0x10033f3d4). `package.preload` is set up afterwards (`luaL_getsubtable(…, "_PRELOAD")`).

- **debug: present and opened**, with the full library (`db_getinfo`, `db_getupvalue`, `db_upvaluejoin`, `db_upvalueid`, `db_sethook`, `db_getregistry`, `db_getlocal`/`setlocal`, `db_traceback`, …). The game itself reads `debug.getinfo` into `ScriptManager::DebugGetInfo`.
- **io, os, package: not opened and not in the binary at all.** There is no `luaopen_io/os/package` and no `io_*`, `os_*`, `ll_*` functions. They were dead-stripped. So `require`, `io.open` and `os.remove` don't exist in vanilla.
- **base:** `load`, `loadfile`, `dofile`, `print`, `xpcall` etc. are present (`luaB_*`). The game overrides `math.random` from Lua and adds globals such as `Import`, `randomint` and `utf8strlen` in `InitLua`.

Hell2Modding fills the gap from **its own** Lua copy: `state.open_libraries(sol::lib::package, os, debug, io)` (`src/lua_extensions/lua_manager_extension.cpp:360-364`). Then it sandboxes `os.execute`, `io.popen` and `package.loadlib`, except for allowlisted mods (`:132-161`). On Windows it also swaps `io.open` and `luaL_loadfilex` for `_wfopen` UTF-8 versions (`:209-218`, `:385-391`). That part is Windows-only and not needed on Mac. **So a Mac loader must supply io, os and package itself.** They're pure-API code (`liolib.c`, `loslib.c`, `loadlib.c`) and compile against the public C API.

## 3. How Hell2Modding gets the `lua_State` and when mod code runs

- On Mac, `sgg::ScriptManager::LuaInterface` is a `lua_State*` global at bss 0x10602b648. `InitLua` stores `lua_newstate`'s result there (0x10033f374).
- Mac call order inside `sgg::ScriptManager::InitLua()` (0x10033f1e0): `lua_close` of any old state → allocator choice → `lua_newstate` → `lua_atpanic` → `luaL_openlibs` (+ debug) → `lua_gc` tuning → register engine functions and `Lua::DoString` stubs → `Load("Main.lua")` (0x100341eb4) → `Load("RoomLogic.lua")` (0x100341ec0). `InitLua` is called from `sgg::App::Reset(bool)` (0x100329488). Later imports go through the `Import` global (`InitLua()::$_14`, which calls `Load` at 0x100345504).
- `sgg::ScriptManager::Load(const char*)` (0x1003459e4) reads the file, then calls `luaL_loadbufferx` (0x100345e98) and `lua_pcallk` (0x100345eb8) directly.
- Hell2Modding does this:
  1. Hooks `InitLua` only to zero `LuaMemoryPoolSize` (`src/main.cpp:1566-1574`, installed at `:3080`).
  2. Hooks `ScriptManager::Load`. When `scriptFile == "Main.lua"`, it reads `*LuaInterface` and calls `hook_in(L)` **before** the original `Load` runs (`src/hades2/hades_lua.hpp:172-181`). So all mods load after the state and the engine globals exist, but before any game script has run.
  3. `hook_in` captures the game's `luaO_nilobject_`/`dummynode` addresses (`hades_lua.hpp:97-104`) and builds `lua_manager` on the game's `L` (`:106-150`, `rom-src/src/lua/lua_manager.cpp:128-136`). It then calls `init<lua_module_ext>(true)` (`hades_lua.hpp:152`), which runs `init_lua_state()` and then `load_all_modules()`, executing every `plugins/**/main.lua` synchronously (`rom-src/src/lua/lua_manager.hpp:80-84, 196+`). Hell2Modding's extra libs and `rom.*` are installed inside `init_lua_api` (`lua_manager.cpp:334-336` → `lua_manager_extension.cpp:43-47`).
  4. For every `Load(scriptFile)`, it runs the mods' `rom.on_import.pre` callbacks first and `rom.on_import.post` callbacks after (`hades_lua.hpp:183-217`). An `_ENV` returned by a pre callback is applied by a `lua_pcallk` hook that calls `sol::set_environment` on the chunk at the top of the stack (`hades_lua.hpp:160-170`).
  5. It hooks `luaL_loadbufferx` to apply lovely patches (`src/main.cpp:1211-1235`, installed `:2928`). It also takes a global mutex around `lua_pcallk`, `luaV_execute`, `luaH_getn` and `l_malloc` (`main.cpp:965-970, 1027-1033, 1083-1112, 1132-1137`), which suggests the game touches Lua from more than one thread.
- **Mac consequence:** the game calls `luaL_loadbufferx`, `lua_pcallk` and `ScriptManager::Load` with direct `bl`s inside the executable, not through stubs. Dyld interposing cannot catch them. They need inline hooks.

## 4. Can sol2 bind to the game's exported Lua API on Mac, or do we get two copies?

**Windows today runs two copies, glued together.** The Windows game exports nothing, so Hell2Modding statically links its own `lua_static`. Its comment says so explicitly (`src/main.cpp:2895-2900`). It then detours 23 of **its own** Lua functions (`lua_callk`, `lua_pcallk`, `lua_load`, `lua_gc`, `lua_error`, `luaH_new/newkey/resize/getn/free/setint/resizearray`, `luaM_realloc_`, `luaV_execute`, `luaL_ref`, …) so they forward to the game's copies (`main.cpp:2902-2924`, wrappers `:965-1126`). It makes `luaL_checkversion_` a no-op (`:1128-1130`) and patches the two static sentinels (`nilobject`, `dummynode`) to point at the game's (`hades_lua.hpp:97-104`). Every other function runs Hell2Modding's copy of the code against the game's structs. That only works because the layouts match.

**On Mac, a single copy is possible.** The executable's export trie (`dyld_info -exports`, ~1,150 entries) holds:

- 139 C-named Lua symbols: the whole C API the game uses, all `luaopen_*` it links, `luaO_nilobject_`, `luaT_typenames_`, `luaP_opmodes`, `luai_ctype_`
- all the mangled internals (`luaH_*`, `luaV_*`, `luaD_*`, `luaC_*`, `luaS_*`, …)

Not exported, only present as local symbols in `LC_SYMTAB`: `index2addr` and `dummynode_` (both `static`), `l_malloc`, and **every `sgg::` symbol** (`ScriptManager::Load`, `InitLua`, `LuaInterface`, `ConfigOptions::LuaMemoryPoolSize`).

Comparing the C API declared by stock 5.2.2 `lua.h`/`lauxlib.h`/`lualib.h` with the game's exports, **22 functions are missing** (dead-stripped):

```
luaL_checkudata luaL_execresult luaL_fileresult luaL_gsub luaL_loadstring
luaL_newmetatable luaL_newstate luaL_openlib luaL_optnumber luaL_optunsigned
luaL_pushmodule luaL_setmetatable luaL_testudata lua_arith lua_isuserdata
lua_rawgetp lua_rawsetp lua_setallocf lua_tocfunction
luaopen_io luaopen_os luaopen_package
```

Users of the missing functions:

- sol2 v3.3.0 headers: `luaL_newmetatable`, `luaL_setmetatable`, `luaL_testudata`, `luaL_execresult`, `luaL_fileresult`, `luaL_optunsigned`, `lua_arith`, `lua_rawgetp/rawsetp`, `lua_tocfunction`
- ReturnOfModdingBase/Hell2Modding: `luaL_checkudata`, `luaL_fileresult`, `luaL_loadstring`, `luaL_setmetatable`, `lua_isuserdata`, `lua_tocfunction`
- lpeg/luasocket: `luaL_optnumber`, `luaL_testudata`, `luaL_newmetatable`

So binding sol2 to the game's exports works for the 139 present functions. The 22 missing ones have to come from the loader. They split into two groups:

- **Pure public-API code** that can be compiled from stock 5.2.2 into the loader and resolves everything else to the game: the `lauxlib.c` functions, `liolib.c`, `loslib.c`, `loadlib.c`.
- **Code that touches internals**: `lua_arith` (uses `luaO_arith`/`luaV_arith`), `lua_rawgetp`/`rawsetp` (`luaH_get`/`luaH_set` + barrier), `lua_tocfunction`, `lua_isuserdata` (`index2addr`). These need stock 5.2.2 headers plus calls into the game's mangled, exported internals. The shim must either be compiled as C++ or use asm labels so the names match. `index2addr` would be a local copy that compares against the game's exported `luaO_nilobject_`.

None of this needs `dummynode_`.

Linking options (not decided here): `-undefined dynamic_lookup` (flat lookup finds main-executable exports first), or resolving each symbol at startup with `dlsym(RTLD_MAIN_ONLY, …)` into a function table, which fails gracefully if a symbol disappears. Either way there is **one** Lua implementation, the game's, and none of the Windows forwarding hooks or sentinel patching is needed. The opposite choice, statically linking `lua_static` as Hell2Modding does, would recreate the two-copy problem. It would also need the nilobject/dummynode patch, using the address of the local `__ZL10dummynode_` (0x10039e400) from the symtab.

Caveats:

- `luaL_checkversion_` (exported): the game's version checks `lua_version(L) == lua_version(NULL)` and `sizeof(lua_Number)`. Both pass when only one copy is in the process. With two copies the address comparison fails, which is why Windows stubs it out.
- sol2 config in ROM is `SOL_ALL_SAFETIES_ON 1`, `SOL_NO_CHECK_NUMBER_PRECISION 1` (`rom-src/src/lua/sol_include.hpp:3-7`). Lua 5.2 ⇒ `SOL_LUA_VERSION 502`, and errors are longjmp-based (see §1).
