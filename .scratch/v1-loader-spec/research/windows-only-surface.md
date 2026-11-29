> **Correction (2026-11-28):** `rom.path.copy_file` is defined in ReturnOfModdingBase at HEAD (`src/lua/bindings/path.cpp`). This file's statement that it's undefined came from the stale local `rom-src` checkout. See [priority-mods.md](priority-mods.md).

# Windows-only surface of Hell2Modding / ReturnOfModdingBase, and what replaces it on Mac

Gathered 2026-11-28 for ticket 11. Facts and options only, no decisions.

## Sources

- Hell2Modding checkout at a800697 (`src/`), ReturnOfModdingBase at `build/_deps/rom-src/src` (693360501a). Paths below starting `src/` are Hell2Modding; paths starting `rom:` are relative to `build/_deps/rom-src/src/`.
- Steam Mac build 1.143476: `Hades II.app/Contents/MacOS/Hades II` read with `nm | c++filt` and `otool -L` (read-only).
- Thunderstore Hades II community listing, `https://thunderstore.io/c/hades-ii/api/v1/package/` (fetched 2026-11-28; 240 packages, 193 not deprecated). Downloaded the latest version of every non-deprecated package under 30 MB (180 packages, r2modman excluded) and grepped the `.lua`/`.toml`/manifest files. Nothing was run.
- The 5 biggest packages skipped for size were read from their GitHub sources instead (shallow clone, `.lua` only): NikkelM/Hades-II-HadesBiomes (Zagreus Journey, about 35.9k downloads), Read-Em-And-Weep/Flip_the_Arcana_Mod, Tal-lev/UnderworldRites, NikkelM/Hades-II-UnlockHadesMusic, adi1998/H2-MainMenu. 7 more large asset-only packages (texture or portrait packs) were not read.

## 1. Full Lua binding inventory

The namespace is `rom` (`src/main.cpp:2795`, `rom::init("Hell2Modding", "Hades2.exe", "rom")`).

### ReturnOfModdingBase (`rom:lua/lua_manager.cpp:300-332`)

| Table | Members | Defined at | Windows-tied? |
|---|---|---|---|
| `rom.mods` | `loading_order`, `on_all_mods_loaded`, per-mod `mods[guid]` | `rom:lua/lua_manager.cpp:302-315` | No |
| `_PLUGIN` | `guid`, `version`, `dependencies`, `*_folder_path`, `this` | `rom:lua/lua_module.cpp:46-93` | No |
| `rom.toml` | `encode`, `encodeToFile`, `decode`, `decodeFromFile`, `toJSON`, `toYAML`, types `Int/Date/Time/DateTime/TimeOffset` | `rom:lua/bindings/toml/toml_lua.cpp:282-335` | No |
| `rom.config` | `config_file` usertype (`bind/remove/save/reload`, entries `get/set`), `config_files` | `rom:lua/bindings/toml_v2/toml_lua_v2.cpp:68-206` | No |
| `rom.gui` | `add_imgui`, `add_always_draw_imgui`, `add_to_menu_bar`, `is_open`, `toggle` | `rom:lua/bindings/gui.cpp:141-147` | API no; backend yes (section 2.1) |
| `rom.ImGui` + `ImGui*` enums | sol2 ImGui binding (~275 functions) | `rom:lua/bindings/imgui.hpp:3822` | No (pure ImGui) |
| `rom.log` | `info`, `warning`, `debug`, `error`, `refresh_filters`; overrides `print`; `_rom_tostring` | `rom:lua/bindings/log.cpp:86-96` | No |
| `rom.memory` | `pointer` usertype (get/set/patch byte..qword, `rip`, `rip_cmp`, `deref`), `patch`, `scan_pattern`, `allocate`, `free`, `dynamic_hook`, `dynamic_hook_mid`, `dynamic_call`, `resolve_pointer_to_type` | `rom:lua/bindings/memory.cpp:791-831` | **x86-64-tied** (section 2.9) |
| `rom.path` | `combine`, `get_parent`, `get_directories`, `get_files`, `filename`, `stem`, `create_directory`, `exists` | `rom:lua/bindings/path.cpp:221-230` | No (must accept `\`; see mod-template-deps) |
| `rom.paths` | `config`, `plugins_data`, `plugins` | `rom:lua/bindings/paths.cpp:46-49` | Root lookup is (section 2.10) |

### Hell2Modding (`src/lua_extensions/lua_manager_extension.cpp:399-447`)

| Table | Members | Defined at | Windows-tied? |
|---|---|---|---|
| `rom.on_import` | `pre`, `post` | `lua_manager_extension.cpp:401-433` | No |
| `rom.game` | the game's `_G` | `src/hades2/hades_lua.hpp:119` | No |
| `rom.audio` | `load_bank` (FMOD Studio bank via game) | `src/lua_extensions/bindings/hades/audio.cpp:147-148` | No (Mac ships `libfmodstudio.dylib`) |
| `rom.discord` | `start`, `set_activity` | `src/lua_extensions/bindings/discord.cpp:147-149` | **Yes**: named pipe (2.3) |
| `rom.data` | `on_sjson_read_as_string`, `reload_game_data`, `get_string_from_hash_guid`, `get_hash_guid_from_string`, `load_package_overrides_get/set`, `add_granny_file`, `add_package_file`, `SJSON_DATA_DIR_NAME`, `register_sjson_file`, `register_content_directory`, `register_file_redirect`, `register_plugin_file`; global `LoadPackages` | `src/lua_extensions/bindings/hades/data.cpp:532-709` | No (game symbols + file hooks) |
| `rom.data.draw_*` | `draw_set_visible`, `draw_dump_pool_stats`, `draw_populate_entry_textures`, `draw_set_mesh_visible`, `draw_swap_to_variant`, `draw_restore_stock` | `src/lua_extensions/bindings/hades/draw.cpp:537-824` | Partly: x86 byte scan at `draw.cpp:361`, Forge struct offsets |
| `rom.extent` | `toggle`, `are_drawn` | `src/lua_extensions/bindings/hades/extent.cpp:381-383` | Partly: x86 byte scan at `extent.cpp:355` |
| `rom.inputs` | `on_key_pressed`, `remove_on_key_pressed`, `let_game_input_go_through_gui_layer`, `enable_vanilla_debug_keybinds`; global `OnKeyPressed` | `src/lua_extensions/bindings/hades/inputs.cpp:491-533` | No: goes through game's `sgg::Debug::RegisterDebugKey` (present on Mac) |
| `rom.gpk` | `decompress_folder`, `decompress_file` | `src/lua_extensions/bindings/hades/gpk.cpp:169-171` | No (uses game `LZ4_decompress_safe`, exported on Mac) |
| `rom.tethers` | `add`, `remove`, `remove_all`, `clear_all` | `src/lua_extensions/bindings/hades/tethers.cpp:821-825` | No (game symbols) |
| `rom.tolk` | `screen_read`, `silence`, `output`, `on_button_hover`, `get_lines_from_thing` | `src/lua_extensions/bindings/tolk/tolk.cpp:238-244` | **Yes**: Tolk is Windows-only (2.2) |
| `rom.socket.core`, `rom.mime.core`, `require('socket')` | LuaSocket | `src/lua_extensions/bindings/luasocket/luasocket.cpp:22-39` | Build-time only: compiled from `wsocket.c` (`cmake_scripts/luasocket.cmake:25`); Mac uses `usocket.c` |
| `rom.lpeg`, `require('lpeg')` | LPeg | `src/lua_extensions/bindings/lpeg.cpp:15-22` | No |
| `rom.paths` (ext) | `Content`, `Ship`, `GameInstall` | `src/lua_extensions/bindings/paths_ext.cpp:179-181` | **Yes**: exe/Store layout (2.10) |
| `rom.gui` (ext) | `is_open`/`toggle` backing | `src/lua_extensions/bindings/gui_ext.cpp:22-26` | No |
| `_PLUGIN.sjson_data_path` | per-mod | `src/lua_extensions/lua_module_ext.hpp:68` | No |

Lua state setup also has Windows-only code. `io.open` and `luaL_loadfilex` are detoured to `_wfopen` for UTF-8 paths (`lua_manager_extension.cpp:209-216, 309, 389-391`). On Mac `fopen` already takes UTF-8, so these two hooks can go.

## 2. Native features tied to Windows (or to x86-64), with Mac equivalents

### 2.1 Window procedure, DX12 and the ImGui backend
- **What:** `renderer` hooks the DXGI swapchain and D3D12 command queue (`src/gui/renderer.cpp:18-36, 185`). It loads `d3d12`/`dxgi` with `LoadLibraryA`/`GetProcAddress` (`renderer.cpp:371-378`), subclasses the game window's WndProc (`renderer.cpp:260-300`) and feeds `ImGui_ImplWin32_WndProcHandler`. The GUI toggle key is matched on `WM_KEYUP` against a VK code (`src/gui/gui.cpp:39-42, 514-516`).
- **Mac:** the game renders with Metal through Forge (`-[ForgeMTLView metalLayer]`, `-[MetalKitApplication update]` in the binary) and imports `SDL_PollEvent` from SDL2. Use the ImGui Metal backend plus input from SDL events or an NSView/NSEvent hook. Tickets 08 and 10 own this. Only the backend changes. The Lua `rom.gui`/`rom.ImGui` API does not.

### 2.2 Tolk (screen readers)
- **What:** at bind time `rom.tolk` calls `Tolk_TrySAPI(true)`, `Tolk_Load`, `Tolk_DetectScreenReader` (`tolk.cpp:221-236`). `output`/`silence` wrap `Tolk_Output`/`Tolk_Silence` (`tolk.cpp:58-73`). `on_button_hover` and `get_lines_from_thing` are pure game-side: they hook `sgg::GUIComponentButton::OnSelected`, which exists in the Mac binary. Tolk only drives Windows screen readers (NVDA, JAWS and others) plus SAPI.
- **Mac:** `output(str)` maps to `NSAccessibilityPostNotificationWithUserInfo(element, NSAccessibilityAnnouncementRequestedNotification, {NSAccessibilityAnnouncementKey: str, NSAccessibilityPriorityKey: NSAccessibilityPriorityHigh})`, which VoiceOver speaks (https://developer.apple.com/documentation/appkit/nsaccessibility/notification/announcementrequested). The SAPI fallback maps to `AVSpeechSynthesizer` (`speak:`, `stopSpeakingAtBoundary:` for `silence`) (https://developer.apple.com/documentation/avfaudio/avspeechsynthesizer). VoiceOver has no public "stop speaking" call. A new high-priority announcement interrupts the current one, so `silence` can be a no-op under VoiceOver. `screen_read` is a Tolk detection helper: report VoiceOver via `NSWorkspace.shared.isVoiceOverEnabled`.

### 2.3 Discord Rich Presence IPC
- **What:** connects to `\\?\pipe\discord-ipc-0..9` with `CreateFileW`, overlapped I/O (`src/discord/discord_ipc.cpp:156-177`). Stopped on exit (`src/main.cpp:1493`), reset to menu (`src/hades2/hades_lua.hpp:225`).
- **Mac:** a Unix domain socket `discord-ipc-0..9` in the first set of `$XDG_RUNTIME_DIR`, `$TMPDIR`, `$TMP`, `$TEMP`, else `/tmp`. On macOS this is normally `$TMPDIR`, a per-user `/var/folders/...` path. The framing (opcode + length + JSON) is the same. Reference: discord-rpc `connection_unix.cpp` (https://github.com/discord/discord-rpc/blob/master/src/connection_unix.cpp). `discord_presence.cpp` only needs the transport swapped.

### 2.4 Symbols: PDB and Microsoft Store
- **What:** `read_game_pdb()` maps `Hades2.pdb` with raw_pdb (`src/main.cpp:2509-2743`). Microsoft Store builds use a baked offset table instead (`src/hades2/microsoft_store_symbols.hpp`, picked at `main.cpp:2800-2807`). Every hook looks up `big::hades2_symbol_to_address[...]`.
- **Mac:** the Mach-O has its own symbol table, about 6,900 `sgg::` symbols (map Notes). Ticket 03 covers it. The Microsoft Store path has no Mac equivalent and drops out (Mac App Store is out of scope). Several symbols Hell2Modding looks up **are not in the Mac binary by name**: `sgg::PlatformAnalytics::Start`, `sgg::DetectFreezeThread`, `sgg::BacktraceHandleException`, `sgg::LaunchBugReporter`, `backtrace::initializeCrashpad`, `sgg::ForgeRenderer::PrintErrorMessageAndAssert`, `sgg::IsContentFolderModified`, `sgg::IrisMainApp::Exit`, `sgg::Player::HandleInput`, `sgg::GameDataManager::ReadAllAnimationData`, `sgg::Granny3D::LoadAllModelAndAnimationData`, `sgg::OutlineSystem::FastRemove`, `addTexture`. Present: `Log::Write`, `fsAppendPathComponent`, `fsGetFilesWithExtension`, `sgg::ScriptManager::InitLua`, `sgg::Debug::RegisterDebugKey`, `sgg::DrawManager::DoDraw`, `sgg::HashGuid::StringIntern`, `sgg::ScriptAction::AddOutline`, `sgg::GUIComponentButton::OnSelected`, `sgg::App::Initialize`, `sgg::App::GetThreadFrameAllocator`, `sgg::Obstacle::IsObscuring`, `sgg::registerField<bool>`, `sgg::Localization::Lang`, `ParseLuaErrorMessageAndAssert`, `luaL_loadbufferx`, `l_malloc`, `LZ4_decompress_safe`.

### 2.5 SEH and crash handling
- **What:** `exception_handler` installs `SetUnhandledExceptionFilter` and detours that same API so nobody can replace it (`rom:logger/exception_handler.cpp:30-63`). Stack traces use dbghelp `SymInitialize`/`SymFromAddr` (`rom:logger/stack_trace.cpp:16-144`). Lua calls into the game are wrapped in `__try/__except` (`src/hades2/hades_lua.hpp:71`). `log_stacktrace_` writes to address 1 on purpose to get a trace (`src/main.cpp:953-962`). The game's own handlers are disabled: `sgg::BacktraceHandleException` returns false (`src/hades2/sgg_exception_handler/disable_sgg_handler.cpp:5-8`, hooked at `src/hades2/hooks.hpp:21-25`), and Crashpad init is skipped (`src/main.cpp:933-937`, hooked at `main.cpp:2887-2891`).
- **Mac:** use `sigaction` for SIGSEGV/SIGBUS/SIGILL/SIGABRT with `sigaltstack`, or a Mach exception port. Traces come from `backtrace()` + `dladdr()`, and the Mac binary has a symbol table, so names resolve offline with `atos`. The game links `@rpath/Backtrace.framework` (`+[Backtrace init]`, Crashpad inside), so "disable SGG's handler" means hooking `+[Backtrace init]` or leaving it alone, not hooking `BacktraceHandleException`. `__try/__except` around Lua calls has no Mac equivalent. A Lua error is already a `lua_pcall` status, and a native fault in a game call cannot be resumed safely. The map's "Crash handling" fog item owns the policy.

### 2.6 Bink
- **Redirecting `.bik` files:** looks up `bink2w64.dll` with `GetModuleHandleA`/`GetProcAddress("BinkOpen")` (`src/main.cpp:3166-3181`). The hook `chdir`s with `SetCurrentDirectoryW` and calls `BinkOpen(filename_only)` (`main.cpp:1848-1897`). **Mac:** the game imports `_BinkOpen` from `@rpath/libBink2MacArm64.dylib`, so rebind that import (fishhook-style, or `__interpose` when we are injected at launch) and use `chdir`. The logic ports as-is.
- **Bink rendering:** `bink_rendering.cpp` places safetyhook *mid-function* hooks inside `sgg::DrawManager::DoDraw` and `addTexture`. They read and write x86 registers `rdi/r13/r14/r15/rax/rbp` (`src/hades2/bink_rendering/bink_rendering.cpp:66-108`). Those sites only exist in the Windows binary. **Mac:** no equivalent without reverse-engineering the arm64 `DoDraw` again. `addTexture` is not even present by that name. Treat it as a v1 drop or a later feature.
- **Sprite outline** (`src/hades2/sprite_outline/sprite_outline.cpp`): hardcoded struct offsets plus game symbols (`AddOutline`, `RemoveOutline`, `OutlineSystem::FastRemove`, which is missing on Mac). Not OS-specific, but its offsets and symbols must be re-checked for arm64.

### 2.7 Analytics, freeze detector and bug reporter blocking
- **What:** `sgg::PlatformAnalytics::Start` becomes a no-op (`src/main.cpp:1633-1636`, hooked at `main.cpp:3110-3111`). So do `sgg::DetectFreezeThread` (`main.cpp:1638-1641`, `3115-3116`) and `sgg::ForgeRenderer::PrintErrorMessageAndAssert` (`src/hades2/disable_sgg_analytics/disable_sgg_analytics.cpp:3`, `hooks.hpp:27-29`). `sgg::LaunchBugReporter` is replaced by a `MessageBoxA` (`main.cpp:1643-1652`, hook at `main.cpp:3128-3135`).
- **Mac:** none of the first three exist by name in the Mac binary, so there may be nothing to block. Whether the Mac build sends analytics at all is unverified. The bug reporter is Objective-C/Swift on Mac (`-[AppDelegate launchBugReporter]`, `BugReporterInterface`, `sgg::App::CheckBugReport`). Block it by swizzling that method with `method_setImplementation`.

### 2.8 Import-table (IAT) hooks
- **What:** `init_import_hooks()` patches the game's IAT entries for `fmodstudio.dll!FMOD::Studio::System::getEvent` (custom VO/event resolution) and `api-ms-win-crt-locale-l1-1-0.dll!setlocale`, forcing `"C"` to `".utf8"` (`src/main.cpp:1704-1808`, called at `main.cpp:3120`). DllMain also calls `setlocale(LC_ALL, ".utf8")` (`main.cpp:2782`).
- **Mac:** the game imports `__ZNK4FMOD6Studio6System8getEventEPKcPPNS0_16EventDescriptionE` and `_setlocale` through dyld. Rebind the getEvent import with fishhook-style lazy/non-lazy pointer patching or `__interpose`. The setlocale fix is Windows-CRT-specific (`".utf8"` is not a valid macOS locale name, and macOS file APIs are already UTF-8), so drop it.

### 2.9 Code patching and JIT (x86-64, not OS)
- Byte patterns (`gmAddress::scan`) in `src/main.cpp` include the `GUIComponentTextBox` ctor, `ReadCSString`, two `GetThreadFrameAllocator` patches (`main.cpp:3084-3105`) and the vertex/index pool-size `mov [rsp+X], imm32` patches (`main.cpp:3262-3314`). Others are in `draw.cpp:361` and `extent.cpp:355`. All are x86 opcode signatures, so each needs an arm64 signature or a symbol.
- `rom.memory.dynamic_hook`/`dynamic_hook_mid`/`dynamic_call` JIT x86 thunks with asmjit (`rom:lua/bindings/memory.cpp:271, 332, 385`). Mid-hooks name x86 registers (`{"rax","rcx",...}`). `byte_patch` uses `VirtualProtect` (`rom:memory/byte_patch.cpp:14-16`). Mac: `mach_vm_protect` / `vm_protect` with `VM_PROT_COPY`, under the game's `allow-unsigned-executable-memory` entitlement (ticket 02). asmjit has an AArch64 backend, but mods' register names and byte signatures are x86, so the Lua API cannot be kept compatible in practice (see 3.3).

### 2.10 Paths, launch flags, console, dialogs, file watching, hotkeys, native plugin loading
| Feature | Windows code | Mac equivalent |
|---|---|---|
| Exe path / root folder | `GetModuleFileNameW`, `_wgetenv("rom_modding_root_folder")` (`rom:paths/paths.cpp:14-26`) | `_NSGetExecutablePath`/`dladdr`, `getenv` |
| Enable flag from args/env | `_wgetenv("rom_enabled")`, `CommandLineToArgvW(GetCommandLineW())` (`rom:rom/rom.cpp:55-110`) | `getenv`, `_NSGetArgc/_NSGetArgv` (Steam launch options pass through) |
| `rom.paths.Content/Ship/GameInstall` | exe dir, `exe/Content` or `exe/../Content`, WindowsApps detection (`src/lua_extensions/bindings/paths_ext.cpp:11-50, 145-181`) | Exe is `Contents/MacOS/Hades II`, Content is `Contents/Resources/Content`. Neither existing fallback (`exe/Content`, `exe/../Content`) finds it, so this needs its own Mac code. |
| Console | `AllocConsole`/`SetConsoleTitleA` (`rom:logger/logger.cpp:62-67`) | stdout/stderr (visible when launched from Terminal) plus the log file |
| Error dialogs + kill | `MessageBoxA/W` + `TerminateProcess` (`src/main.cpp:930, 1650, 3418-3421`) | `CFUserNotificationDisplayAlert` or `NSAlert` on the main thread, then `_exit` |
| Lua hot-reload watcher | `ReadDirectoryChangesW` (`rom:directory_watcher/directory_watcher.cpp:38,152`), used by `rom:lua/lua_manager.cpp:148-175` | FSEvents or kqueue `EVFILT_VNODE` |
| GUI/config hotkeys | VK name table + `GetAsyncKeyState` (`rom:input/hotkey.cpp:14+`, `rom:input/is_key_pressed.hpp:7`) | Keep the VK names in config for compatibility and map them to `kVK_*`/SDL scancodes. Poll via SDL key state or ImGui IO. |
| Proxy-DLL injection | `d3d12.dll` proxy (`src/dll_proxy/dll_proxy.cpp:34-72`, `d3d12_proxy.asm/.def`; `main.cpp:2786`) | `DYLD_INSERT_LIBRARIES` or an `LC_LOAD_DYLIB` patch (ticket 09) |
| `.asi` native plugin loader | `FindFirstFileW("*.asi")` + `LoadLibraryW` (`rom:asi_loader/asi_loader.cpp:57-72`). Allow-listed to **only** `TheNormalnijMods-Hades2ModExtension` (`src/main.cpp:3524-3537`) | `dlopen` of a `.dylib` is possible, but no Mac binaries exist (3.2) |
| Threads | `CreateThread` etc. (`rom:threads/util.cpp`) | `std::thread`/pthreads |
| `win_registry` | `rom:win_registry/win_registry.hpp` (not referenced by Hell2Modding) | n/a |

Everything else is portable C++ plus game symbols: lovely-lib integration (`src/main.cpp:1193-1229, 3485`; ticket 07), the SJSON overlay, file redirects (`fsAppendPathComponent`, `fsGetFilesWithExtension`), package/GPK/map/VO/bik registration (`main.cpp:3332-3420`), the zh-TW text hooks, and the `luaH_*`/`lua_*` sync detours. Note that the Mac binary exports the Lua C API, so the sync detours may not be needed at all (ticket 04).

## 3. What published mods actually call

171 of the 180 downloaded packages contain Lua. Excluding Hell2Modding itself and the core libs (ENVY ×2, ModUtil, Chalk, ReLoad, SJSON, DemonDaemon), counts are "packages using it". Raw outputs: `romscan.txt`/`romscan2.txt` in the session scratchpad (not kept).

### 3.1 The common core (beyond mod-template-deps)
`rom.mods` 163, `rom.game` 157, `rom.path.combine` 69, `rom.paths.Content` 59, `rom.gui.add_imgui` 36, `rom.ImGui.*` 35 (1,277 call sites; another 9 alias `local ImGui = rom.ImGui`), `rom.gui.add_to_menu_bar` 33, `rom.log.warning` 22 / `info` 14 / `error` 9 / `debug` 3, `rom.gui.add_always_draw_imgui` 10, `rom.gui.is_open` 9, `ImGuiCol` 10, `ImGuiCond` 8, `rom.paths.config` 8, `rom.on_import.post` 7, `ImGuiWindowFlags` 6, `rom.path.exists` 6, `rom.paths.plugins` 6, `rom.paths.plugins_data` 5, `rom.toml.decodeFromFile` 5, `rom.gui.toggle` 3, `rom.path.create_directory/get_directories/get_files/stem/filename/get_parent` 1–3 each, `rom.config.config_file` 1. Only 26 of 171 packages touch anything outside `mods/game/path/paths/gui/ImGui/log/on_import/config/toml`.

70 packages contain Lua string literals with backslashes, which backs up the mod-template-deps note that path functions must accept `\`.

**Correction to mod-template-deps:** SGG_Modding-SJSON (a core dep) does `require("lpeg")` (`SGG_Modding-SJSON/x/hsjson.lua:416`). The "pure Lua" stack therefore depends on the loader providing the **LPeg C library** (Hell2Modding: `src/lua_extensions/bindings/lpeg.cpp`). LPeg is portable C.

### 3.2 Windows-tied or arch-tied things that mods use
| Surface | Packages (downloads) | Mac outlook |
|---|---|---|
| `rom.tolk.*` | erumi321-Blind_Accessibility (2,790), erumi321-Hades_2_TOLk_Compatibility (2,188), Lirin-Blind_Accessibility (1,726), FlatArther-HadesIIAccess (1,111), Lirin-Hades_2_TOLk_Compatibility (834). They use `output`, `silence`, `on_button_hover`, `get_lines_from_thing` | Re-implement on NSAccessibility/AVSpeech (2.2). Small API, about 8.6k downloads total. |
| `rom.discord.*` | NikkelM-Discord_Rich_Presence (86) | Unix-socket transport (2.3) |
| Native Windows DLLs via the `.asi` loader | TheNormalnijMods-Hades2ModExtension (`HadesModNativeExtension.asi`, 1,137), which TheNormalnijMods-Coop (`HadesCoopGame.dll`, 1,005) and JakeyJakey-AGON (`plugins/AgonGame.dll`, 302) depend on | **Cannot run on Mac.** These are x86-64 PE binaries and no Wine is allowed. They would need Mac ports from their authors. |
| `rom.memory.scan_pattern` + `dynamic_hook(_mid)` with x86 signatures | zerp-WeaponFusion (10,956; `plugins/memory_patches.lua:2-54`, guarded by `ptr:is_valid()`), schmidtwmark-Hades_2_Competitive_Speedrunning (78; also reads `steam_api64.dll`/`kernel32.dll` exports, `identity.lua:97-127`) | Byte signatures cannot match an arm64 binary. If `scan_pattern` returns an invalid/null `pointer`, WeaponFusion skips its patches and still loads. |
| `require('socket')` / `rom.socket` | ARRAY-OnlineCoop (256), BrittisH39-Hades2RogueArchipelago (5,036), HadesSpeedrunning-SpeedrunTimer (381), schmidtwmark-…Speedrunning (78) | Portable: build LuaSocket with `usocket.c` |
| Windows env vars / external `.exe` | `USERPROFILE` (schmidtwmark `main.lua:142`), `TMP/TEMP/USERPROFILE` (ChaosTricks `SysUtils.lua:4-9`), `os.execute`/`io.popen` of bundled `.exe` (Enderclem-CG3HBuilder `runtime.lua:108` with `cg3h_builder.exe`, zerp-MelSkin `presets_reload.lua:83` with `colormap.exe`, CrazyPenguin-Argus python) | Mod-side problem. The loader should keep `os`/`io` unsandboxed but cannot fix these. |

### 3.3 Hades-specific bindings that mods use (portable, but need arm64 symbols)
- `rom.inputs.on_key_pressed` 10 (+`remove_on_key_pressed` 3, `enable_vanilla_debug_keybinds` 1 zannc-GodsAPI 24k): routes through `sgg::Debug::RegisterDebugKey`, present on Mac.
- `rom.data.*` 7 Thunderstore packages plus Zagreus Journey (35.9k, GitHub): `get_hash_guid_from_string`, `load_package_overrides_set/get`, `add_granny_file`, `register_plugin_file`, `register_sjson_file`, `on_sjson_read_as_string`, `reload_game_data` (PonyQOL2, 20.7k), and the `draw_*` family (CG3HBuilder, AspectYoungMel, WeaponFusion).
- `rom.audio.load_bank` 4 (Music_Maker_API, Extended_NPC_Encounters, Archipelago, HadesIIAccess) plus Zagreus Journey.
- `rom.tethers.add` (Zagreus Journey only), `rom.extent.toggle` (zerp-DebugDrawCompanion, 282). `rom.gpk` had no users in the sample.
- 12 packages ship lovely `[[patches]]` TOML (e.g. NikkelM-Cosmetics_API, zannc-KeepsakeExtender, zannc-Droppable_Gods, zerp-WeaponFusion), so lovely support matters (ticket 07).

### 3.4 Names mods reference that Hell2Modding does not define
`rom.path.copy_file` (Zagreus Journey `FileHandling.lua`), `rom.mod_settings.load` (H2-MainMenu), `rom.paths.Context` (WeaponFusion, likely a typo). They are probably optional or guarded. Worth checking in ticket 12 whether mods expect a missing function to be nil rather than an error.

## Summary table

| Item | Windows mechanism | Mac replacement | Mods using it |
|---|---|---|---|
| ImGui backend / input | DX12 swapchain + WndProc | Metal + SDL/NSEvent (tickets 08/10) | ~40 indirectly |
| Tolk | Tolk.dll / SAPI | NSAccessibility announcements, AVSpeechSynthesizer | 5 |
| Discord IPC | `\\?\pipe\discord-ipc-N` | `$TMPDIR/discord-ipc-N` Unix socket | 1 |
| Symbols | PDB / Store table | Mach-O symtab (ticket 03) | indirect |
| Crash handling | SEH, SetUnhandledExceptionFilter, dbghelp | sigaction/Mach ports, backtrace+dladdr; Backtrace.framework instead of Crashpad hooks | none |
| Bink file redirect | GetProcAddress on bink2w64.dll | rebind `_BinkOpen` import from libBink2MacArm64.dylib | asset mods |
| Bink rendering | x86 mid-hooks in DoDraw/addTexture | none without arm64 reverse-engineering | none directly |
| Analytics/freeze/bug reporter | sgg:: hooks | symbols absent on Mac; bug reporter is ObjC (`-[AppDelegate launchBugReporter]`) | none |
| IAT hooks (FMOD getEvent, setlocale) | IAT patch | dyld import rebinding; drop setlocale | VO mods |
| rom.memory / byte patches | x86 asmjit, VirtualProtect | vm_protect; Lua API is effectively x86-only | 2 |
| .asi native plugins | LoadLibraryW | none (no Mac binaries exist) | 3 (Hades2ModExtension, Coop, AGON) |
| LuaSocket | wsocket.c | usocket.c | 4 |
| Paths / args / console / dialogs / watcher / hotkeys / injection | Win32 APIs | POSIX/Cocoa equivalents (2.10) | all, indirectly |
