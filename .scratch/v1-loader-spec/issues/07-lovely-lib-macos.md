# Does lovely-lib build and work on aarch64-apple-darwin?

Type: research
Status: resolved
Blocked by: none

## Question

Hell2Modding links lovely-lib (Rust, via corrosion; `cmake_scripts/lovely.cmake`, pinned 19f5a984) and calls `lovely_init` and `lovely_apply_buffer_patches` (`src/hades2/hades_lua.hpp`) to patch Lua chunks as they load. Can it build for `aarch64-apple-darwin` as a static library, does it carry Windows-specific code paths (paths, dumps, encodings), and what is its license? Also check how Hell2Modding wires it into `luaL_loadbufferx` and what changes for Mac paths.

Findings go in `../research/lovely-lib-macos.md`.

## Answer

- The pinned 19f5a98 (also upstream HEAD) **does not compile for aarch64-apple-darwin**: the non-Windows allocator is missing a `c_void` import (lib.rs:43). With a one-line fix it builds on stable Rust as an arm64 staticlib, and a C test harness confirmed init, pattern patching, vars, `.lovelyignore`, logs and dumps all work on macOS.
- The only Windows-specific code is the `cfg(windows)` HeapAlloc allocator and a `build.rs` that always links `userenv`/`ntdll`/`ws2_32`. Gate `build.rs` on Windows, or link the prebuilt `.a` plus `-liconv`. Paths are portable `std::path`. Everything must be UTF-8. License is MIT (Ethan Green).
- On Mac, `luaL_loadbufferx` is exported at `0x10002c478`, but the game calls it directly, so it needs an inline detour. `sgg::ScriptManager::Load` names chunks with `fsGetPathFileName`, which gives the bare file name, and lovely appends `.lua`, so Windows patch targets should match. Confirm this at runtime.
- lovely writes `lovely.log` and recreates `lovely_dump/` in `plugins/..`, so the parent of `plugins/` must be writable and outside the signed `.app`.
- Details: [research/lovely-lib-macos.md](../research/lovely-lib-macos.md)
