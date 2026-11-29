# ReturnOfModdingBase: portability to macOS (arm64, clang)

Researched 2026-11-28 for [ticket 05](https://github.com/The-Black-Lodge/h2macos/issues/6). Facts only. The port-or-rewrite decision belongs to ticket 06.

## Sources and version

- **Pinned commit.** `~/repos/Hell2Modding/cmake_scripts/rom.cmake:16` pins `GIT_TAG 693360501a0b5309e302956fca1c5aaf528da441`, committed 2026-08-25 ("fix(directory_watcher): fix use-after-free…").
- **The local checkout is stale.** `~/repos/Hell2Modding/build/_deps/rom-src` is checked out at `abed48d` (2025-02-21), 92 commits behind the pin, with 59 files and about 1.9k lines different. Line numbers taken from `build/_deps/rom-src` will not match the pin. Everything below was read from a fresh clone of upstream at the pinned commit (`git fetch --depth 1 origin 693360501a0b5309e302956fca1c5aaf528da441` from https://github.com/xiaoxiao921/ReturnOfModdingBase). All paths are relative to that repo root.
- **Dependency pins** come from `cmake_scripts/*.cmake` at the pinned commit.
- **Compile probe.** Every `src/**/*.cpp` was syntax-checked with Apple clang 21.0.0: `-std=c++23 -arch arm64 -fsyntax-only`. Headers came from Hell2Modding's fetched deps (read only), plus `unordered_dense@73f3cbb` fetched into the scratchpad. Where noted, a std-header prelude stood in for Hell2Modding's PCH (`Hell2Modding/CMakeLists.txt:61` `target_precompile_headers(... common.hpp)`).

## 1. License

- **ReturnOfModdingBase is MIT.** See `LICENSE:1-21`. The file has no `Copyright (c)` line, so attribute it to "ReturnOfModdingBase contributors (xiaoxiao921)" and ship the MIT text. h2macos may copy, modify and relicense-compatibly as long as the notice is kept.
- **`src/lua/bindings/toml/toml_lua.cpp:1-20`** is a vendored copy of LebJe/toml.lua 0.4.0, also MIT (© 2024 Jeff Lebrun). Its notice must be kept too.
- **All fetched deps are MIT.** That covers sol2 v3.3.0, toml++ v3.4.0, nlohmann/json, cpp-semver v0.3.2, magic_enum v0.9.5, unordered_dense, pugixml, Dear ImGui, PolyHook2 and AsyncLogger (© 2023 Yimura). Hell2Modding itself is also MIT (`Hell2Modding/LICENSE`).
- **No licensing obstacle to reuse.**

## 2. Build system: Windows/MSVC-only

| Where | What |
|---|---|
| `CMakeLists.txt:5` | `CMAKE_MSVC_RUNTIME_LIBRARY` (MSVC static CRT) |
| `CMakeLists.txt:7` | `project(... CXX C ASM_MASM)`: MASM language is required even though no `.asm` files exist at this commit |
| `CMakeLists.txt:37` | `add_compile_options(/bigobj)`: MSVC flag, unconditional |
| `CMakeLists.txt:70` | links `dbghelp` and `PolyHook_2` |
| `CMakeLists.txt:72-78` | `COMPILE_WARNING_AS_ERROR ON`, `WIN32_LEAN_AND_MEAN`, `NOMINMAX`, `_CRT_SECURE_NO_WARNINGS` |
| `cmake_scripts/imgui.cmake:14-18` | compiles `imgui_impl_win32.cpp`, `imgui_impl_dx12.cpp` and `imgui_impl_dx11.cpp` into the `imgui` target |
| `cmake_scripts/lua.cmake` | builds its own static Lua. Hell2Modding overrides this to a Hades 2 Lua fork (`Hell2Modding/cmake_scripts/rom.cmake:3-7`: `lua-fork-hades2@e2f0a33`, `LUA_USE_LUAJIT false`) |

- **No ImGui render or window backend code lives in ROM base `src/`.** `grep ImGui_Impl|WndProc|D3D` finds nothing. The DX11/DX12/Win32 backends are only compiled by the CMake script, and driving them is Hell2Modding's job. ROM base's GUI layer (`src/lua/bindings/gui.cpp`) only stores Lua callbacks per mod, so it is backend-neutral.
- **The Lua runtime cannot be reused as-is.** On Mac, ROM base must not link its own Lua when the game exports the Lua 5.2 C API (map Notes), so the `lua.cmake` path is replaced, not ported (see ticket 04).

## 3. Windows dependencies in source, by subsystem

Lines counted with `wc -l` over `.cpp/.hpp/.h`. The total for `src/` is 23,344 lines, of which 5,172 are the embedded font blobs in `src/fonts/`.

### 3a. Native memory, hooking and JIT (x86-64-only, not just Windows): ~4.6k lines

This is the `rom.memory` Lua table: `memory/*`, `hooks/*`, `lua/bindings/memory.*`, `runtime_func_t.*`, `asmjit_helper.*`, `type_info_t.*` and `lua_patch.*`.

- **PolyHook2 detours.** `src/hooks/detour_hook.hpp:4,57-59` and `detour_hook.cpp:55-57` use `PLH::x64Detour`/`x86Detour`. PolyHook2 is x86/x64 only.
- **asmjit x86 code generation.** `src/lua/bindings/runtime_func_t.cpp:57-260` (`asmjit::x86::Compiler`, Gp/Xmm registers, Windows x64 arg registers) and `:338-400` (mid-hook stub pushing `rax, rcx, rdx, r8, r9, r10, r11`). Calling conventions in `asmjit_helper.cpp:43-51` (`kCDecl`, `kStdCall`, …). `dynamic_call` JIT is at `memory.cpp:829`.
- **`VirtualProtect`/`VirtualAlloc`.** `memory/rw.hpp:11-13`, `memory/byte_patch.cpp:14-25`, `runtime_func_t.cpp:278,591`, `memory.cpp:807`, `hooks/call_hook.cpp:16`.
- **PE parsing.** `memory/module.cpp:22,80` (`IMAGE_EXPORT_DIRECTORY`, `GetModuleHandleA`), `memory/module.hpp:71` (import table, `stricmp`), `memory/gm_address.hpp:25` (`GetModuleInformation`), `memory/range.hpp:7`.
- **MSVC type names.** `asmjit_helper.cpp:88-89` (`__int64`).
- **Exposed Lua functions** (`memory.cpp:981-1009`): `get_module_base_address`, `scan_pattern[_from_module]`, `allocate`, `free`, `dynamic_hook[_mid|_enable|_disable]`, `dynamic_call`, `resolve_pointer_to_type`, `pointer`, `patch`, `value_wrapper`, `get_usertype_pointer`, `get_table_pointer`. **None of these appear in the template + core-deps call list** ([mod-template-deps](mod-template-deps.md)).
- **This is the most important coupling: the core Lua types depend on this subsystem.**
  - `src/lua/lua_module.hpp:4` includes `runtime_func_t.hpp`, which pulls in `asmjit/asmjit.h` and `hooks/detour_hook.hpp` (PolyHook).
  - `lua_module_data` holds `m_dynamic_hooks`, `m_dynamic_hook_*_callbacks` and `m_dynamic_call_jit_functions` (`lua_module.hpp:38-49`).
  - `lua_manager.hpp:2,53,347-352` and `lua_manager.cpp:455,564-706` carry the dynamic-hook dispatch.
  - So `rom.mods` cannot compile without the memory/hook headers unless those members are cut out.
  - In the probe, asmjit and PolyHook *headers* do parse on arm64 (the probe got past them once their include paths were added), but the x86 code they generate cannot run on an arm64-only binary.

### 3b. Crash handling: 646 lines

- **`src/logger/exception_handler.cpp`.**
  - `SetUnhandledExceptionFilter` (`:52`), with a PolyHook detour on it to stop the game removing the handler (`:63`).
  - `MiniDumpWriteDump` via `DbgHelp` (`:87-114`) and `MessageBoxA`.
- **`src/logger/stack_trace.cpp`.** `SymInitialize` (`:24`), SEH `__try` (`:279`), `StackWalk64` (`:334`), `IMAGE_FILE_MACHINE_*`, `CONTEXT`/`EXCEPTION_POINTERS`, and `<winternl.h>` (`:9`).
- **Mac equivalent:** signal handlers or Mach exception ports, plus `backtrace()`/`dladdr`. Rewrite, not port.

### 3c. Threads: 338 lines

- **`src/threads/util.hpp:3-20` and `util.cpp`.** `CreateToolhelp32Snapshot`/`Thread32First|Next`, `OpenThread`, `SuspendThread`/`ResumeThread`, and `NtQueryInformationThread` via `GetProcAddress(ntdll)` (`util.cpp:23-32`).
- **`g_rom_thread_ids` is a `set<DWORD>`** (`util.hpp:14`) filled with `GetCurrentThreadId()` from the file-watcher threads (`lua_manager.cpp:170`, `lua/bindings/path.cpp:303`). Used to suspend all threads during hooking.

### 3d. File watching (hot reload and `path.add_file_watcher`): 219 lines

- **`src/directory_watcher/directory_watcher.cpp:20,38`** uses `CreateFileW(FILE_FLAG_OVERLAPPED)` and `ReadDirectoryChangesW`, with a `std::wstring` and `HANDLE` interface (`directory_watcher.hpp:7`).
- **Mac equivalent:** FSEvents, kqueue, or mtime polling. The callers already poll every 500 ms (`lua_manager.cpp:226-227`, `path.cpp:341-342`), so a `last_write_time` polling watcher is a drop-in.

### 3e. Process and path bootstrap (`rom/`, `paths/`): 409 lines

- **`src/rom/rom.hpp:6-8`** includes `<windows.h>` and `<shellapi.h>`. Every file that includes `rom/rom.hpp` therefore fails on Mac, and that is most of the Lua layer (see §5).
- **`src/rom/rom.cpp:59-150`** decides whether modding is enabled. It reads `_wgetenv(L"rom_enabled")` and the `CommandLineToArgvW(GetCommandLineW())` args `rom_enabled` and `rom_modding_root_folder`, then calls `LocalFree`.
- **`src/rom/rom.cpp:183-185`** gets the instance ID from `CreateMutexA("Global\\ReturnOfModdingInstanceID{i}")` plus `ERROR_ALREADY_EXISTS`.
- **`src/paths/paths.cpp:12-16`** finds the game folder with `GetModuleFileNameW` and a `MAX_PATH*4` `wchar_t` buffer.
- **`src/paths/paths.cpp:23-87`** finds the root folder from the env var or command-line arg (the same Win32 calls as `rom.cpp`), defaulting to `<game exe dir>/ReturnOfModding`.
- **Mac equivalent:** `getenv`, `_NSGetArgv`/`_NSGetArgc` or `NSProcessInfo`, `_NSGetExecutablePath` or `dladdr`, and a named POSIX semaphore or `flock` file for the instance ID. About 100 lines of new code. Where the root folder lives is the "On-disk layout" fog item.

### 3f. Logger console: in 451 lines of `logger/logger.*`

- **`src/logger/logger.hpp:6,18-20,63-64`** includes `<Windows.h>` and uses `DWORD64`, `GetModuleHandle(0)` in the `HEX_TO_UPPER_OFFSET` macro, `DWORD` and `HANDLE`.
- **`src/logger/logger.cpp:61-80,122`** uses `AttachConsole`, `AllocConsole`, `GetStdHandle`, `SetConsoleTitleA`, `SetConsoleOutputCP` and `SetConsoleMode`.
- **`src/logger/logger.cpp:144,158`** uses `std::wstring` for backup file names.
- **The rest is portable:** file logging, AsyncLogger, ANSI colours and backups. Its headers parsed under clang in the probe.

### 3g. Hotkeys and input: within 743 lines of `asi_loader/`, `win_registry/`, `input/`

- **`src/input/is_key_pressed.hpp:7`** uses `GetAsyncKeyState`.
- **`src/input/hotkey.cpp:14+`** is a `VK_*` name table.
- **`src/gui/widgets/imgui_hotkey.hpp`** has a `VK_*` table (`:7`), scans `io.KeysDown[VK_BACK..VK_RMENU]` (`:95-100`; `KeysDown` is the legacy ImGui key API, still present in the pinned ImGui 1.90.5), and calls `strcpy_s` (`:126,130,266,270`).
  - This header is pulled into the ImGui Lua binding (`lua/bindings/imgui.hpp:5`) to back `ImGui.Hotkey` (`imgui.hpp:4353`).

### 3h. Other Windows-only files

- **`src/asi_loader/asi_loader.cpp:72-90`**: `LoadLibraryW`, `MessageBoxW`, `GetModuleFileNameW`. Loads `.asi` DLLs. On Mac this would become a `dlopen` plugin loader, or be dropped.
- **`src/win_registry/win_registry.hpp`**: `HKEY`, `RegGet*`. Not needed.
- **`src/string/string_conversions.hpp:10-14`**: UTF-16 to UTF-8 via `WideCharToMultiByte`/`MultiByteToWideChar`. Only needed by the wide-string Win32 callers above. On Mac everything is UTF-8 already.
- **`src/lua/lua_manager.cpp:518-522`**: the "Open Mod Folder" ImGui button runs `_wsystem(L"explorer " + path)`. Mac equivalent: `open <path>`.
- **`src/main.cpp.test`**: a `DllMain` sample, not built.

### 3i. Clang/libc++ breakages found by the probe (not Win32, but they block a Mac build)

1. **sol2 v3.3.0 fails on Apple clang 21.** `sol/optional_implementation.hpp:2194` reports `no member named 'construct' in 'optional<T &>'`. This is the known sol2 3.3.0 bug that newer clang and gcc reject. Every TU that includes sol2 fails until sol2 is patched or bumped. A one-line local patch made them all parse.
2. **`std::chrono::clock_cast` is missing in Apple libc++.** Hit at `src/lua/bindings/path.cpp:335` and `src/lua/bindings/toml/toml_lua.cpp:198`. Replace with `std::chrono::file_clock::to_sys`.
3. **Floating-point `std::from_chars` is marked unavailable before macOS 26.0.** Hit at `src/toml_v2/toml_type_converter.hpp:223,230` (float and double). This header is reached by every TU that includes `lua_module.hpp` (through `toml_v2/config_file.hpp`). The game's `LSMinimumSystemVersion` is 11.0, so either h2macos requires macOS 26 or these two lambdas switch to `strtof`/`strtod`.
4. **Warnings that are fatal under `COMPILE_WARNING_AS_ERROR`** (`CMakeLists.txt:72`):
   - `#pragma once` in 10 `.cpp` files (`-Wpragma-once-outside-header`): `logger/logger.cpp`, `config/config.cpp`, `paths/paths.cpp`, `lua/bindings/{log,path,paths,runtime_func_t,asmjit_helper}.cpp`, `lua/bindings/toml_v2/toml_lua_v2.cpp`, `threads/util.cpp`.
   - `delete[]` of `void*` in `src/lua/lua_module.cpp:112-114` (`-Wdelete-incomplete`).
5. **Missing includes hidden by MSVC's transitive includes and Hell2Modding's PCH.**
   - `hooks/detour_hook.hpp:16` (std::string), `hooks/vmt_hook.cpp:27` (`std::copy_n`), `threads/thread_pool.hpp:26` (`std::thread`), `toml_lua_v2.cpp:103,119` (`sol::nil` needs a full sol include).
   - A std-header prelude fixed all but the last.
6. **`stricmp`** (`memory/module.hpp:71`) and **`strcpy_s`** (`imgui_hotkey.hpp`) are MSVC CRT names.

## 4. Behaviour differences a straight port would introduce

- **`rom.path.combine` (`src/lua/bindings/path.cpp:28-50`) is `std::filesystem::path::operator/=`.** On Windows `\` is a separator. On POSIX it is an ordinary filename character. The template's `"Game\\Animations\\GUI_Portraits_VFX.sjson"` would become one filename that contains backslashes. The Mac build must normalise `\` to `/` in `combine`, and probably in every `rom.path.*` and `rom.toml.decodeFromFile` input.
- **`get_parent`, `filename` and `stem` (`path.cpp:65-185`)** have the same separator issue.
- **Paths returned to Lua** (`_PLUGIN.*_folder_path` in `lua_module.cpp:70-88`, and `rom.paths.*` in `lua/bindings/paths.cpp:19-42`) will use `/` on Mac. That is fine as long as mods build paths only through `rom.path.combine`.
- **The case-sensitive volumes caveat:** APFS is case-insensitive by default, so `manifest.json` and `main.lua` lookups (`lua_manager.cpp:23,215`) behave as on Windows, but a user on a case-sensitive volume would see different results.

## 5. What is platform-neutral

Read and probe results for the code that backs the `rom.*` surface the test bed uses:

| Component | Files (lines) | Win32/MSVC use | Probe result on clang/arm64 |
|---|---|---|---|
| Mod discovery, manifest, semver, topo sort, dependency skip, `_PLUGIN`, `mods.on_all_mods_loaded`, hot-reload queue | `lua/lua_manager.{hpp,cpp}`, `lua/lua_module.{hpp,cpp}`, `module_info.hpp`, `thunderstore/v1/manifest.hpp` (1,534) | `_wsystem` (`lua_manager.cpp:520-521`), `GetCurrentThreadId` (`:170`), `wstring` dedupe set (`lua_manager.hpp:32`, `lua_manager.cpp:193-194`). Coupled to `rom.hpp` and to the 3a memory/hook types | Fails only on `rom/rom.hpp:6` `<windows.h>` once asmjit include paths and the sol2/from_chars fixes are in. Logic is pure std, nlohmann, cpp-semver and sol2 |
| `rom.path` | `lua/bindings/path.cpp` (≈370) | `GetCurrentThreadId` (`:303`), `directory_watcher` (3d), `clock_cast` (`:335`) | Fails on `directory_watcher.hpp` `<Windows.h>` |
| `rom.paths` | `lua/bindings/paths.cpp` (51) | Stray `#include <windows.h>` (`:6`), unused | Fails on `rom.hpp` only |
| `rom.log`, `print` override | `lua/bindings/log.cpp` (133) | None directly. Pulls `logger.hpp` (3f) | Fails on `logger.hpp:6` |
| `rom.gui` | `lua/bindings/gui.cpp`, `gui_element.hpp`, `raw_imgui_callback.*` (≈190) | None | **Parses clean** |
| ImGui Lua bindings (`ImGui.*` table) | `lua/bindings/imgui.hpp` (4,397) and `imgui_window.hpp` | Only through `imgui_hotkey.hpp` (3g). 481 `ImGui::` calls tied to ImGui 1.90.5 | Not reached (included from `lua_manager.cpp`) |
| `rom.toml` | `lua/bindings/toml/**` (1,638) | None | `toml/{decoding,encoding,utilities,DataTypes}` **parse clean**. `toml_lua.cpp` fails only on `clock_cast` (`:198`) |
| `rom.config` (`config_file`, entries, definitions) | `lua/bindings/toml_v2/*`, `toml_v2/*` (1,117) | None | Fails only on `from_chars` (<macOS 26) and missing `sol::nil` include |
| File manager, ROM base config, string utils | `file_manager/*`, `config/*`, `string/*` (715) | `string_conversions.hpp` only | `file_manager/*` **parse clean** |
| `memory/pattern.cpp`, `hooks/vtable_hook.cpp`, `hooks/vmt_hook.cpp`, fonts | | None | Parse clean |

In short, the Lua-facing logic is portable C++23 on std, sol2, toml++, nlohmann, cpp-semver and unordered_dense. What blocks it on Mac is a handful of include edges and about 15 call sites:

- `rom.hpp`, `logger.hpp` and `directory_watcher.hpp` pull in `<windows.h>`.
- `lua_module.hpp`/`lua_manager.hpp` pull in the x86 hook/JIT types.
- Plus the libc++ and sol2 issues in §3i.

## 6. Rough size: port vs reimplementation

| Bucket | Lines | On Mac |
|---|---|---|
| Lua surface the test bed needs (lua core, path/paths/log/gui, ImGui bindings, toml, config, file_manager/config/string, logger) | ~11,100 | **Keep.** About 15 to 25 targeted edits: the §3i fixes, `\` normalisation, `_wsystem`→`open`, `wstring`→`string`, thread-ID type, logger console code, and stubbing the hotkey widget's VK table |
| Platform glue to write new (enable flag and args, root and exe paths, instance ID, file watcher, logger console, thread IDs) | ~628 Win32 lines (rom/paths, directory_watcher, part of threads) | **Rewrite** in POSIX/Darwin. Estimated 300 to 500 new lines |
| Native memory/hook/JIT (`rom.memory`) | ~4,600 | **Drop or replace** for v1. x86-64-only by design. Not used by the test bed. It must be cut out of `lua_module.hpp`/`lua_manager.*` (about 200 lines of fields and dispatch), or kept as header-only stubs |
| Crash handling (exception_handler, stack_trace) | 646 | **Rewrite** (signals, Mach exceptions). That is the "Crash handling" fog item |
| ASI loader, registry, thread suspend | ~1,080 | **Drop** (or a `dlopen` loader later) |
| Fonts (embedded TTF data) | 5,172 | Portable data. Keep if the overlay wants the same fonts |

- **A clean reimplementation of the same Lua surface would not be much smaller.** The bulk is the ImGui binding (4.4k lines), the toml and config bindings (2.7k) and the mod loader (1.5k). All of it is already portable, and all of it defines exact behaviour that mods depend on: `config_file` semantics, toml decoding, ImGui function signatures, load order and folder-name GUID parsing. Rewriting them adds compat risk without removing any platform work.
- **The platform work is the same either way.** About 500 new lines of Darwin glue, plus whatever replaces `rom.memory` and crash handling.
- **The realistic options are therefore:**
  - **(a) Vendor a fork of ROM base at the pin.** Delete 3a, 3b and 3h. Rewrite 3c to 3g. Apply §3i.
  - **(b) Write a new h2macos core that copies the portable binding files verbatim** under MIT attribution.
  - The difference is mostly about tracking upstream, not effort. That is ticket 06's call.

## Facts that affect other tickets

- **The local rom-src checkout is stale.** `build/_deps/rom-src` is at `abed48d`, not the pinned `693360501a`. Any ticket citing rom-src line numbers should read the pinned commit instead.
- **sol2 v3.3.0 needs a patch or a version bump to build with Apple clang 21** (`optional_implementation.hpp:2194`). Affects ticket 04 and the build-system fog item.
- **Floating-point `std::from_chars` needs a macOS 26.0 deployment target.** The game's minimum is macOS 11.0. Either set a deployment-target floor or replace the call. Build-system fog item.
- **ROM base builds its own static Lua.** Hell2Modding points it at `lua-fork-hades2@e2f0a33`. On Mac, h2macos must link against the game's exported Lua 5.2 API instead of linking a second copy (ticket 04).
- **ROM base contains no ImGui backend code.** Only the CMake script compiles Win32/DX11/DX12 backends. The pinned ImGui is 1.90.5, and the Lua ImGui bindings are tied to that API version. ImGui 1.90.5's `backends/` already include `imgui_impl_metal.mm`, `imgui_impl_osx.mm` and `imgui_impl_sdl2.cpp` (ticket 08).
- **`rom.memory` (dynamic hooks and dynamic call) is x86-64-only** (PolyHook2, asmjit x86). It is unused by the test bed. Keeping it for v1 would need an arm64 hooking library plus an arm64 JIT (tickets 02, 11, 12).
- **`rom.path.combine` must normalise backslashes on Mac** (`path.cpp:28-50`). Ticket 12 API contract.
