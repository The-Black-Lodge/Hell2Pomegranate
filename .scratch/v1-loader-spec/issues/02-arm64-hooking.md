# Which arm64 inline-hooking library fits h2macos?

Type: research
Status: resolved
Blocked by: none

## Question

Hell2Modding detours game functions with safetyhook (x64 only), resolved from PDB addresses (`src/hades2/hooks.hpp`). ReturnOfModdingBase also uses polyhook. What's the best arm64 macOS replacement for inline (mid-function and function-entry) hooks?

Compare at least Dobby, frida-gum, and a hand-rolled trampoline on: arm64 correctness (PC-relative instruction relocation), behaviour under the hardened runtime with `allow-unsigned-executable-memory` (W^X, `MAP_JIT`, `pthread_jit_write_protect_np`, `vm_protect` on `__TEXT`), thread safety while the game is running, license, maintenance status, C++ ergonomics, and whether it also covers import interposition (or whether fishhook / dyld interpose are needed for `SDL_PollEvent` and friends).

Findings go in `../research/arm64-hooking.md`.

## Answer

Use **frida-gum** (official macOS arm64 devkit, static, wxWindows licence with binary exception) behind a thin `detour_hook_helper`-style C++ wrapper. Its macOS arm64 patcher swaps code pages in atomically via `mach_vm_remap`, which is safe while game threads run, and it needs no `MAP_JIT`. The game has no `allow-jit`, so `MAP_JIT` and `pthread_jit_*` are unavailable. Dobby is dormant since 2024-03. It patches `__TEXT` with a non-executable window and no thread suspension, and it mis-relocates SIMD LDR-literals. safetyhook and PolyHook are x86-only. Hell2Modding's array-extension mid hooks become plain ADRP+ADD re-pointing patches on arm64. No fishhook or dyld interpose is needed: inline-hook the `SDL_PollEvent` export in SDL2.framework.

Findings: [research/arm64-hooking.md](../research/arm64-hooking.md)
