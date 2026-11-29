# arm64 inline hooking for h2macos

Gathered 2026-11-28 for [ticket 02](https://github.com/The-Black-Lodge/h2macos/issues/3). Facts first, recommendation at the end.

## Sources

- Hell2Modding at a800697 and its `build/_deps/rom-src` (ReturnOfModdingBase), read only.
- Game binary: `Hades II.app/Contents/MacOS/Hades II`, Steam build 143476, inspected with `otool`, `nm`, `codesign`, `dyld_info` (read only, never launched).
- Dobby: https://github.com/jmpews/Dobby @ 5dfc854 (last commit 2024-03-14).
- frida-gum: https://github.com/frida/frida-gum @ 1d30a8e (release 17.28.1, 2026-11-27).
- safetyhook: https://github.com/cursey/safetyhook. PolyHook 2: https://github.com/stevemk14ebr/PolyHook_2_0.
- asmjit: https://github.com/asmjit/asmjit @ c5e044a.
- fishhook: https://github.com/facebook/fishhook @ aadc161 (last commit 2021-10-12).
- dyld: https://github.com/apple-oss-distributions/dyld @ fd8d0c4.
- Apple docs (fetched through the JSON form of developer.apple.com):
  - [allow-unsigned-executable-memory](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.cs.allow-unsigned-executable-memory)
  - [allow-jit](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.cs.allow-jit)
  - [disable-executable-page-protection](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.cs.disable-executable-page-protection)
  - [Porting just-in-time compilers to Apple silicon](https://developer.apple.com/documentation/apple-silicon/porting-just-in-time-compilers-to-apple-silicon)

## What Hell2Modding actually hooks

- **Function-entry detours, about 95 call sites.** All go through ReturnOfModdingBase's `detour_hook_helper::add<>` / `add_queue<>` / `add_now<>`. Under the hood that is `PLH::x64Detour` (`rom-src/src/hooks/detour_hook.cpp:54`), applied with every other thread suspended (`detour_hook.cpp:82-98`). Targets come from the PDB symbol map, e.g. `src/hades2/hooks.hpp:19-29` and `src/hades2/hades_lua.hpp:231-235`. On Windows, `src/gui/renderer.cpp:683-694` also detours D3D/DXGI vtable entries; that part has no Mac equivalent.
- **safetyhook mid-function hooks, about 20 sites.** These cover two things:
  - Extending the static arrays `sgg::sHashes`, `sIndices`, `sBuffer`, `sStringsBuffer` and `sTempStringsBuffer` (`src/main.cpp:232-330`, `388-569`). Capstone finds every x64 instruction that uses the array RIP-relative. A mid hook then emulates that instruction against a bigger buffer, sets `rflags` by hand and skips the original with `ctx.rip += 8`.
  - Bink shader hooks (`src/hades2/bink_rendering/bink_rendering.cpp:124,147`), which are D3D-specific.
- **Lua-facing runtime hooks.** `rom.memory.dynamic_hook` and `dynamic_hook_mid` (`rom-src/src/lua/bindings/memory.cpp:828-829`) JIT a per-signature x86 stub with asmjit (`rom-src/src/lua/bindings/runtime_func_t.hpp`) at runtime, while the game is running.

## Game binary facts that matter for hooking

- Thin `arm64`, not `arm64e`, so there is no pointer authentication in game code. `__TEXT` has maxprot `r-x`.
- Code signature: `flags=0x10002(adhoc,runtime)`. There is no `allow-jit` entitlement, only `allow-unsigned-executable-memory` (plus `disable-library-validation` and `allow-dyld-environment-variables`).
- Imports use classic `LC_DYLD_INFO_ONLY` binding (minos 11.0), not chained fixups. `_SDL_PollEvent` is a lazy bind in `__DATA,__la_symbol_ptr` at 0x1004988C0 (`dyld_info -fixups`).
- `sgg::ScriptManager::Load` and the other `sgg::` symbols are in the symbol table as `non-external`. `lua_pcallk` is exported.
- **Static arrays are reached through ADRP+ADD pairs, not one PC-relative operand per use.**
  - `sHashes` (0x10521f2a0) has 4 ADRP sites. `sBuffer` (0x10541f2a0) has 3. `sIndices` (0x10511f29c) has 4 ADRP+ADD `#0x29c` pairs.
  - The address is computed once into a register. Later loads and stores are register-relative, e.g. `0x1002b0c58: adrp x11,…; add x11,x11,#0x2a0; ldr x12,[x11,x12,lsl #3]`.

## Hardened runtime and W^X: what applies here

- Apple says `allow-unsigned-executable-memory` lets the app "create writable and executable memory without the restrictions imposed by using the `MAP_JIT` flag". It names "override or patch C code" as a use case. So patching `__TEXT` and running unsigned trampolines is within the granted entitlement. `disable-executable-page-protection` is not needed.
- `MAP_JIT` is **not available**. Apple: "If you don't have [allow-jit], calls using that flag return an error." Two things follow:
  - `pthread_jit_write_protect_np` and `pthread_jit_write_with_callback_np` don't apply. They only toggle `MAP_JIT` regions.
  - Any library that insists on `MAP_JIT` breaks.
- Apple silicon enforces that "a thread cannot write to a memory region and run instructions in that region at the same time". It applies to all apps. Practical consequence: write trampolines while they are RW, then `mprotect` them to RX. Patch `__TEXT` pages through a copy (`VM_PROT_COPY` or `mach_vm_remap`), never as RWX in place. frida-gum hard-codes `GUM_RWX_NONE` for Darwin non-x86 (`gum/gummemory.c:408-414`) for this reason.
- Because `__TEXT` maxprot is `r-x`, a plain `mprotect(RW)` on it should fail. Both libraries avoid that path:
  - Dobby uses `vm_protect(..., VM_PROT_READ|VM_PROT_WRITE|VM_PROT_COPY)`.
  - frida uses `mach_vm_remap` with `VM_FLAGS_OVERWRITE`.
  - *Verify in the injection prototype.*
- Every patch needs an icache flush (`sys_icache_invalidate` / `__builtin___clear_cache`). Both libraries do it.

## Candidates

### safetyhook / PolyHook 2: not options

safetyhook is "for Windows x86 and x86_64 systems" (README) and is built on Zydis. PolyHook 2 is an "x86/x64 Hooking Library" (README). Neither has an AArch64 backend.

### Dobby (Apache-2.0)

- **API.** C: `DobbyHook(addr, replacement, &orig)`, `DobbyInstrument(addr, pre_handler)`, `DobbyCodePatch`, `DobbySymbolResolver`, `DobbyImportTableReplace` (`include/dobby.h:119-148`). It is small and easy to wrap in C++.
- **Relocation.** It handles B/BL, LDR-literal, ADR, ADRP, B.cond, CBZ/CBNZ and TBZ/TBNZ (`source/InstructionRelocation/arm64/InstructionRelocationARM64.cc:82-310`). It has gaps:
  - The LDR-literal mask (`0x3B000000`) does not exclude the SIMD bit. A `ldr d0/s0, =lit` is re-emitted as a GPR load into `w`/`x` (`:193-210`), which silently corrupts the register.
  - `opc==0b10` (LDRSW-literal or 128-bit `q` literal) hits `UNIMPLEMENTED()` (`:209`).
  - PRFM-literal is not covered.
- **Code patching** (`source/Backend/UserMode/ExecMemory/code-patch-tool-darwin.cc:140-165`). The remap path is disabled (`if (0 && …)`, line 104). It falls back to `vm_protect(RW|COPY)`, then `memcpy`, then `vm_protect(RX)` on the live page. That leaves a window where the page is **not executable**, and no other threads are suspended. Any game thread that runs code on that 16 KB page during the patch faults.
- **Trampolines.** It uses plain `mmap` and `mprotect` RX, no `MAP_JIT` (`UnifiedInterface/platform-posix.cc:129-140`, `MemoryAllocator/MemoryAllocator.h:83-84`), so it is fine under this entitlement set.
- **Mid hooks.** The `DobbyInstrument` context holds x0–x28, fp, lr, sp and q0–q31, but **no `pc` and no `nzcv`** (`include/dobby.h:53-79`). A callback cannot skip an instruction or set flags.
- **Maintenance.** The last commit is 2024-03-14 and there are 100 open issues. The only release is tagged `latest` (2024-03).

### frida-gum (wxWindows Library Licence 3.1, with an exception that allows distributing linked binaries "under your own terms", per `COPYING`)

- **API.** C/GObject:
  - `gum_interceptor_replace` / `replace_fast` for detours that return a pointer to the original.
  - `gum_interceptor_attach` with a listener. The target "need not be a function entry". An `on_enter`-only listener is a probe at an arbitrary instruction (`gum/guminterceptor.c:566-580`).
  - `begin_transaction` / `end_transaction` batch changes.
- **Relocation.** The arm64 relocator is Capstone-based and covers LDR and LDRSW literal, ADR/ADRP, B, B.cond, BL, CBZ/CBNZ and TBZ/TBNZ (`gum/arch-arm64/gumarm64relocator.c:415-440`). Before choosing a redirect size it checks whether the bytes can be relocated (`gum_arm64_relocator_can_relocate_within`).
  - The full redirect is 16 bytes, i.e. 4 instructions (`gum/backend-arm64/guminterceptor-arm64.c:30`). The 4-byte near-`B` redirect is enabled only on Linux (`:710-731`).
  - So on macOS a hook overwrites 4 instructions. That is fine at function entry, but a tighter fit for arbitrary mid-function sites.
- **Code patching, thread safe while running.** On macOS arm64, `gum_memory_patch_code_pages` builds the patched page in scratch memory and marks it RX. It then swaps it over the target atomically with `mach_vm_remap(VM_FLAGS_FIXED|VM_FLAGS_OVERWRITE)` (`gum/gummemory.c:871`, `1155-1215`). The target never has a non-executable window. If the swap fails, it suspends all other threads, `mprotect`s, writes, and resumes (`:877-947`).
- **Mid-hook context.** `GumArm64CpuContext` holds pc, sp, nzcv, x0–x28, fp, lr and v0–v31 (`gum/gumdefs.h:360-374`). Register and NZCV edits are written back (`guminterceptor-arm64.c:1539-1578`).
  - **`pc` edits are not honoured.** The interceptor overwrites `cpu_context->pc` before listeners run (`guminterceptor.c:2505-2527`), then always continues to the relocated original or the replacement (`:2380-2404`).
  - So "emulate and skip" in safetyhook style is not possible. "Modify registers, then let the original run" is.
- **Extras h2macos would use:** `gum_module_find_export_by_name`, `gum_module_find_symbol_by_name` (which also finds non-exported `sgg::` symbols from the symbol table) and `gum_module_enumerate_imports` (`gum/gummodule.h:159-177`).
- **Distribution.** Frida publishes a prebuilt devkit, `frida-gum-devkit-17.28.1-macos-arm64.tar.xz` (9.3 MB compressed), with a static lib and a single header. It bundles GLib internally. Call `gum_init_embedded()` once.
- **Maintenance.** Very active: release 17.28.1 on 2026-11-27, commits daily.

### Hand-rolled trampoline

What it would have to replicate:
- An arm64 relocator for the PC-relative classes above. LDR-literal alone has GPR, SIMD, LDRSW and PRFM variants.
- Near allocation. `B` reaches ±128 MB and ADRP ±4 GB. Otherwise fall back to a 16-byte `ldr x16,#8; br x16; .quad`.
- An atomic page swap with `mach_vm_remap`, or thread suspension.
- The icache flush.

That is several hundred lines of subtle, test-heavy code, and it duplicates frida's well-exercised implementation. Its only real advantage is pc-editable mid hooks, and the array-extension case doesn't need them on arm64 (see below).

## Import interposition (SDL_PollEvent and friends)

- **No separate mechanism is required.** `SDL_PollEvent` is an exported function of `SDL2.framework`, which we can inline-hook directly with the same library: `gum_interceptor_replace(gum_module_find_export_by_name(sdl2, "SDL_PollEvent"))`. That catches every caller.
- **fishhook would work if wanted.** The game uses classic lazy binding (`__la_symbol_ptr`), which is what fishhook rebinds. fishhook has no chained-fixups support, but the game doesn't use chained fixups. It is BSD-3 but unmaintained since 2021.
- **dyld `__DATA,__interpose`** in our dylib is honoured only if AMFI grants `AMFI_DYLD_OUTPUT_ALLOW_LIBRARY_INTERPOSING` (`dyld/DyldProcessConfig.cpp:900`, `dyld/DyldRuntimeState.cpp:581-583`). Whether this hardened process with `allow-dyld-environment-variables` gets that flag is for ticket 01 to check empirically. It is not needed if we inline-hook.

## The array-extension hooks become plain code patches on arm64

Hell2Modding needs mid hooks because x64 addresses each array use RIP-relative. On arm64 the address is materialised once by an ADRP+ADD pair. To re-point an array:
1. Allocate the bigger buffer within ±4 GB of the code (e.g. `mach_vm_allocate` at a hint just past the image).
2. Rewrite the ADRP page delta and the ADD `#imm12` at each of the ~11 sites (4 for `sHashes`, 3 for `sBuffer`, 4 for `sIndices`).

That is an 8-byte patch per site, with no trampoline, no context struct and no flag emulation. Ticket 03 must confirm:
- the exact site list for every array, including `sStringsBuffer` and `sTempStringsBuffer`;
- that no pointer derived from the arrays escapes elsewhere, e.g. one stored in a global.

## Lua `dynamic_hook` / `dynamic_hook_mid`

- **asmjit has an AArch64 backend.** But on Apple arm64 its virtual-memory layer always requests `MAP_JIT` (`asmjit/core/virt_mem.cpp:1033-1100`), and `MAP_JIT` fails here without `allow-jit`.
- **Two ways to keep asmjit:** use `JitAllocator` with dual mapping, which avoids `MAP_JIT` (`virt_mem.cpp:1095-1131`, `1374`), or use asmjit only as an assembler into our own RW→RX pages.
- **Alternatively, drop JIT codegen.** frida's listener model already gives `on_enter`/`on_leave` with arguments by index (`gum_invocation_context_get_nth_argument`) and a full CPU context. Lua `dynamic_hook` can be built on that with no per-signature code generation. Whether v1 exposes these bindings at all is for ticket 12.

## Comparison

| | Dobby | frida-gum | Hand-rolled |
|---|---|---|---|
| arm64 relocation | Most classes. SIMD LDR-literal miscompiled, LDRSW/Q literal unimplemented | Capstone-based, broad, relocatability checked | Whatever we write |
| Works without `MAP_JIT` | Yes | Yes (RWX off on Darwin arm64) | Yes |
| `__TEXT` patch while threads run | Unsafe: page briefly non-executable, no suspension | Safe: atomic `mach_vm_remap` swap, suspend fallback | Must build it |
| Mid-function context | No pc, no nzcv | pc read-only, nzcv and registers writable | Full control |
| Patch size at the site | 12–16 B (4 B with near trampoline) | 16 B on macOS | 4 B with near alloc |
| License | Apache-2.0 | wxWindows 3.1 + binary exception | Ours |
| Maintenance | Dormant since 2024-03 | Very active | Us |
| C++ ergonomics | Simple C API, trivial to wrap | C/GObject, needs a thin RAII wrapper | Designed for it |
| Extras | Symbol resolver, import table replace | Module, export, symbol and import lookup, transactions | None |

## Recommendation

- **Use frida-gum, statically linked from the official macOS arm64 devkit.** Put it behind a small h2macos `hooking` module that mirrors ReturnOfModdingBase's `detour_hook_helper::add<Fn>(name, target)` / `get_original<Fn>()` shape, using `gum_interceptor_replace` inside one transaction.
- **Apply initial hooks from the dylib constructor**, before game threads start. Use the same API for later hooks, since frida's page swap makes them safe while running.
- **Do the static-array extension with direct ADRP+ADD re-pointing** (`gum_memory_patch_code`), not mid hooks.
- **Use no fishhook and no dyld interpose for `SDL_PollEvent`.** Inline-hook the SDL2 export.
- **Fallback if frida-gum's size or GLib dependency is unacceptable:** a hand-rolled minimal hooker, *not* Dobby. The only Dobby pieces worth borrowing are ideas, not code. Its live-patch race and relocation gaps are real defects for a game that is running.

## Open items to verify in a prototype

1. `mach_vm_remap` over game `__TEXT` and `vm_protect(VM_PROT_COPY)` both succeed in this process (ad-hoc, runtime, `allow-unsigned-executable-memory`) without a code-signing kill.
2. `mmap(MAP_JIT)` really fails here. This confirms the asmjit concern.
3. frida-gum devkit link size, and any symbol clash between its bundled GLib/Capstone and the game's libraries.
