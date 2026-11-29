# Map: h2macos v1 loader spec

Label: wayfinder:map

## Destination

A written spec for h2macos v1: a Mac-native loader for the Steam Mac build of Hades II that runs existing Hell2Modding mods unchanged. The spec settles how the loader gets into the process, the Lua runtime and `rom.*` API, the ImGui overlay, and the on-disk mod layout, so it can be broken into implementation tickets.

## Notes

- **Hell2Modding is reference only.** Read `~/repos/Hell2Modding` (and its fetched deps under `build/_deps/`). **Warning:** the local `build/_deps/rom-src` is stale (`abed48d`, 92 commits behind). Upstream ReturnOfModdingBase `master` is `693360501a` (2026-08-25), identical to Hell2Modding's pin, so read a fresh clone of upstream `master`. Hell2Modding's own `master` (`a800697`) matches its remote but never edit, build, commit to or file issues on it. Cite the file and line when a decision borrows from it.
- **Hard constraints:** no Wine/CrossOver; the game binary is arm64-only; v1 targets the Steam Mac build only; install is manual (no mod manager).
- **Compat target:** existing mods run as-is. In priority order:
  1. **NikkelM-Zagreus_Journey** and its dependency tree (Cosmetics_API, SharedKeepsakePort, KeepsakeExtender, GodsAPI, Hades OST for the Music Maker, Music_Maker_API). This is the mod the user is most worried about.
  2. **Jowday mods** (the user's own: DamageMeter, BoonBuddy, Perfectoinist, BanManager, ItsComplicated, Scyllaphonia).
  3. The template core: ENVY, ModUtil, Chalk, ReLoad, SJSON.
  When trade-offs come up, decide in that order. See [priority mods](research/priority-mods.md) and [mod template and core deps](research/mod-template-deps.md).
- **Upstream to track:** Hell2Modding PR #49 (`rom.mod_settings` native config API and mod menu, by Zagreus Journey's author, open) is likely to become part of the API mods use. Zagreus Journey already prepares for it.
- **Game facts (Steam build 1.143476, CFBundleVersion 143476):** ad-hoc signed, hardened runtime, entitlements `allow-dyld-environment-variables`, `disable-library-validation`, `allow-unsigned-executable-memory`. Loads its dylibs via `@rpath` (`@executable_path/../Frameworks` then `@executable_path`). Exports 139 Lua 5.2.2 C API functions (22 stripped). The ~6,900 `sgg::` symbols are **local** symbols, not exports: present in the symbol table but invisible to `dlsym`, so the loader must parse the symbol table (or use frida-gum's `gum_module_find_symbol_by_name`). Built on The Forge (ConfettiFX): `ForgeMTLView` over a raw `CAMetalLayer`, frames presented from a `RenderThread` (optional via `DisableRenderThread`). Input via SDL 2.32.10 (imports `SDL_PollEvent` etc.). Imports use classic binds (`LC_DYLD_INFO_ONLY`, no chained fixups), so fishhook works (`__interpose` also depends on AMFI allowing library interposing). Thin arm64, not arm64e (no pointer authentication). `__TEXT` max protection is r-x, and there's no `allow-jit` entitlement, but in the real process `MAP_JIT` and anonymous RW→RX memory **both work** (observed 2026-11-28), so generated code is possible; patching existing `__TEXT` still has to go through remapped or copied pages.
- **Skills:** `/grilling` + `/domain-modeling` for grilling tickets, `/research` for research tickets, `/prototype` for prototypes. Record each locked decision as an ADR in `docs/adr/`.
- **Research output location:** h2macos has no commits yet, so research findings go in `.scratch/v1-loader-spec/research/<name>.md` (not a `research/<name>` branch). Each research ticket links to its file.

## Decisions so far

<!-- one line per resolved ticket: [title](issues/NN-slug.md) — gist -->

- [Which injection mechanism does h2macos v1 use?](issues/09-injection-choice.md) — a proxy `libsdkencryptedappticket.dylib` that re-exports the renamed original; proven in the real game via Steam (loads, runs, no crash). [ADR 0001](../../docs/adr/0001-load-via-proxy-dylib.md).
- [Do Windows-built mod assets load in the Mac build?](issues/13-mod-asset-compat.md) — yes, unchanged: the Mac build itself ships Windows-built assets (same pkg container, BC7 textures, Bink 2 revisions, FMOD bank versions, `thing_bin` SGB1 v12) and uses the Windows content folder layout; only shaders are Mac-specific. Asset formats are off the risk list.
- [Map every game symbol Hell2Modding needs onto the Mac binary](issues/03-mac-symbol-map.md) — 101 of 133 resolve by name from the symbol table, no byte signatures needed; `rom.data` redirection becomes one hook on `FileStreamOpen` (or pointer swaps in the writable `gSystemFileIO` table) plus `FileStreamRead`/`fsAppendPathComponent`; `Thing::ShiftLocation` is inlined and reimplemented via `SetLocation`; `HashGuid::Lookup`, `AudioManager::LoadBank` and `RegisterDebugKey` need arm64 call shims.

- [What does macOS allow for loading a dylib into the Steam Hades II build?](issues/01-injection-facts.md) — dyld will load any ad-hoc-signed dylib via `DYLD_INSERT_LIBRARIES` or an `@rpath` proxy; the bundle's signature already fails verification as shipped, so adding files breaks nothing; best proxy candidate is `libsdkencryptedappticket.dylib` (0 imported symbols, 12 exports, unchanged by the last update); Steam launch options are unproven; patching the main binary is worst.

- [Does lovely-lib build and work on aarch64-apple-darwin?](issues/07-lovely-lib-macos.md) — yes, after a 2-line patch (missing `c_void` import; Windows-only link flags in `build.rs`); MIT; builds on stable Rust and links as a static `.a` plus `-liconv`; Hell2Modding's chunk-name handling carries over.
- [Where can h2macos draw ImGui and capture input in the Mac build?](issues/08-imgui-metal-sdl.md) — the game uses The Forge on a raw `CAMetalLayer` and presents from a render thread; draw by swizzling `presentDrawable:` on the command buffer; build frames on the main thread after `-[GameController draw]`; take input by rebinding the SDL imports (`SDL_PollEvent`, `SDL_GetMouseState`, `SDL_CreateWindowFrom`); no `__TEXT` patching needed.
- [Which arm64 inline-hooking library fits h2macos?](issues/02-arm64-hooking.md) — frida-gum, statically linked from the official devkit (wxWindows licence, linking exception), behind a thin `detour_hook_helper`-shaped C++ wrapper; it patches by remapping a copied page so the game keeps running; Dobby rejected; a hand-written hooker only as fallback.
- [Does the game's Lua on Mac match what Hell2Modding compiles against?](issues/04-lua-abi.md) — yes: stock Lua 5.2.2 (built as C++, errors via longjmp), with struct layouts matching Hell2Modding's headers; bind sol2 to the game's single Lua copy plus a shim for 22 stripped API functions; the game opens no io/os/package, so the loader supplies them; mods load by hooking `ScriptManager::Load("Main.lua")`.
- [How portable is ReturnOfModdingBase to macOS?](issues/05-rom-base-portability.md) — MIT, mostly portable C++23: ~11.1k lines back the core `rom.*` surface; blockers are `<windows.h>` reaching almost every file through a few core headers plus ~15 Win32 call sites; `rom.memory` (x86 JIT/PolyHook2, ~4.6k lines) and the crash handling would be cut; a rewrite wouldn't be much smaller.
- [Which parts of Hell2Modding's rom.* surface are Windows-only, and what replaces them?](issues/11-windows-only-surface.md) — most have Mac replacements (Metal/SDL ImGui, VoiceOver for Tolk, Unix-socket Discord IPC, symbol table for PDB, `sigaction` crash handling, import rebinding for Bink/FMOD); no equivalent for the `.asi` native-plugin loader, x86 byte patches, or `rom.memory` x86 signatures; 145 of 171 Lua mods sampled use only the core namespaces.

## Not yet specified

- **Build system and toolchain.** Known obstacles: sol2 v3.3.0 doesn't compile with Apple clang 21 (patch or bump); libc++ lacks `std::chrono::clock_cast`; floating-point `std::from_chars` needs a macOS 26 deployment target, while the game's minimum is macOS 11 (choose a minimum macOS for h2macos or replace the call). CMake vs Xcode vs SwiftPM, how Rust (lovely-lib, prebuilt `.a`) and C++ deps (frida-gum devkit: prebuilt static lib bundling GLib and Capstone) are built and linked for arm64. Hangs on the ReturnOfModdingBase port decision and the hooking library choice.
- **On-disk layout on Mac.** `rom.paths.Content` needs Mac-specific code (content is at `Contents/Resources/Content`; neither of Hell2Modding's fallbacks finds it). Where `plugins/`, `plugins_data/`, `config/` and logs live (inside the `.app`, next to it, or `~/Library/Application Support`), and how that interacts with Steam updates and file verification. lovely writes `lovely.log` and recreates `lovely_dump/` in the folder above `plugins/` on every launch, which argues against putting `plugins/` inside the signed `.app` ([lovely-lib findings](research/lovely-lib-macos.md)).
- **Shipping our dylib.** Signing, Gatekeeper and the quarantine flag on a downloaded dylib (expect `xattr -d com.apple.quarantine`), whether App Management prompts when copying into the bundle, and what the user has to do on first launch. Steam's verify restores the proxied file and leaves extra files alone (observed 2026-11-28), so users reinstall after a verify; still to observe whether game updates touch `libsdkencryptedappticket.dylib`. Verify also does not remove extra content folders (old modimporter `Mods/` etc.). `DYLD_INSERT_LIBRARIES` via Steam launch options is an untested fallback.
- **Upstream changes to priority mods.** Zagreus Journey (and possibly others) may need small Mac-aware changes upstream; how those are coordinated with NikkelM and other authors graduates once the Hades 1 and asset-compat tickets are resolved.
- **Prototype-level checks from the symbol map:** the `RegisterDebugKey` call shim, the `ShiftLocation` equivalence, and a once-only guard on `AnimationData::Read`. They graduate into tickets once the port-or-rewrite decision says where that code lives. The `StringIntern` hook must be installed from the dylib constructor, because it runs from static initialisers before `main`.
- **Lua threading.** Hell2Modding wraps `lua_pcallk`, `luaV_execute`, `luaH_getn` and `l_malloc` in a mutex, which suggests the game touches Lua from more than one thread. Unverified on Mac; matters for when ImGui callbacks and hooks may call into Lua.
- **Crash handling.** Hell2Modding replaces SGG's exception handler. On Mac the game ships Backtrace.framework/Crashpad. What a Lua panic or native crash should do and log.
- **Surviving game updates.** How symbol lookups fail safely when the binary changes, and whether h2macos checks the game version.
- **ImGui polish.** Retina/HiDPI scaling, fonts, keyboard and controller focus handling between ImGui and the game, cursor lock and mouse warping while the overlay is open. Note: Hell2Modding on Windows never blocks game input, so blocking is an improvement, not parity.
- **Hell2Modding extras outside the core API:** sprite outline, Bink rendering, analytics blocking, luasocket, lpeg, GPK and other Hades bindings. Graduates once the Windows-only inventory and the v1 API contract are settled.

## Out of scope

- r2modman / Thunderstore mod-manager integration (manual install only in v1).
- Non-Steam Mac builds (Epic, Mac App Store).
- Wine, CrossOver or any Windows-binary path.
- Old-format (modimporter-style) mods that patch files in `Content/` directly. Only Hell2Modding-style plugin mods are supported (user decision, 2026-11-28).
