# lovely-lib on aarch64-apple-darwin

Ticket: [07 — Does lovely-lib build and work on aarch64-apple-darwin?](https://github.com/The-Black-Lodge/h2macos/issues/8)

Sources: lovely-lib at `19f5a98430bd09a6a0e337cd9e62d189b9c43f6a` (https://github.com/xiaoxiao921/lovely-lib, cloned 2026-11-28; this commit is also upstream `master` HEAD, so the pin is current). Hell2Modding at `a800697`. Steam Mac game binary build 143476. "lib.rs" below means `crates/lovely-lib/src/lib.rs` in lovely-lib.

## Short answer

- **It does not compile for macOS as pinned. A one-line fix makes it build.** The non-Windows allocator uses `c_void` without importing it. With the fix, `cargo +stable build --release --target aarch64-apple-darwin` produces an arm64 `liblovely_lib.a` (about 25 MB) that exports `_lovely_init` and `_lovely_apply_buffer_patches`.
- **It works on macOS once fixed.** A C test harness linked against the `.a` (needs only `-liconv`) loaded a `plugins/<Mod>/lovely/*.toml`, applied a pattern patch with var interpolation, honoured `.lovelyignore`, and wrote `lovely.log` and `lovely_dump/`.
- **Few Windows code paths.** There are two: a `#[cfg(windows)]` allocator (HeapAlloc), and a `build.rs` that always emits `-luserenv -lntdll -lws2_32`. Paths go through `std::path`, so they are portable. There is no encoding conversion: chunk names, paths and buffers must all be UTF-8.
- **License: MIT**, "Copyright (c) 2024 Ethan Green". The fork inherits it from lovely-injector.

## 1. Build for aarch64-apple-darwin

Crate facts (`crates/lovely-lib/Cargo.toml`): package `lovely-lib` 0.8.0, edition 2021, `crate-type = ["staticlib"]`. All dependencies are pure Rust: tracing, tracing-appender, tracing-subscriber (`fmt`, `local-time`), toml, serde, serde_ignored, walkdir, wildmatch, regex-cursor, regex-lite, chrono, itertools, crop, dirs. `dirs`, `walkdir` and `chrono` are declared but never used in `src/`. `rust-toolchain.toml` pins `channel = "nightly"`. `.gitmodules` names a Dobby submodule (`crates/dobby-sys/dobby`), but no gitlink exists in the tree (`git ls-tree -r HEAD | grep -i dobby` is empty), so a recursive FetchContent clone fetches nothing extra.

**Blocking compile error (verified).** `cargo +stable check --target aarch64-apple-darwin` (rustc 1.93.1) fails:

```
error[E0425]: cannot find type `c_void` in this scope
  --> crates/lovely-lib/src/lib.rs:45:40
45 |         fn malloc(size: usize) -> *mut c_void;
```

The `#[cfg(not(windows))] mod sys_alloc` (lib.rs:41-51) does `use super::*;`, but the crate root never imports `c_void`. Upstream has evidently never built this path. Fix: replace line 43 with `use std::ffi::c_void;`. That one-line change was the only edit needed. The build then succeeds with one warning (`static_mut_refs` on `PATCH_TABLE`, lib.rs:202).

**Link flags (verified).** `cargo rustc ... -- --print native-static-libs` reports:

```
-liconv -lSystem -lc -lm -luserenv -lntdll -lws2_32
```

The last three come from `build.rs`, which prints them unconditionally ("link against the required Windows libs"). They don't exist on macOS. Static archives don't record link deps, so linking the `.a` by hand works: the test harness linked with `clang -arch arm64 t.c liblovely_lib.a -liconv`. A build system that copies native-static-libs into the final link line will fail on `-luserenv`. Hell2Modding uses corrosion v0.6 (`cmake_scripts/lovely.cmake:32-45`). Whether corrosion passes these crate-specific flags through was not verified. The safe fix is to gate `build.rs` on `CARGO_CFG_TARGET_OS == "windows"`, or to link the prebuilt `.a` directly.

**Toolchain.** The pinned `nightly` channel is unnecessary: stable 1.93.1 builds it. h2macos can vendor or patch it and override the toolchain.

**Recommendation.** Carry a small patch, or a fork commit, with two changes: the `c_void` import, and a Windows-gated `build.rs`. Hell2Modding already has a prebuilt-`.lib` path before it falls back to FetchContent (`cmake_scripts/lovely.cmake:1-15`), so prebuilding `liblovely_lib.a` with cargo and linking it directly is the simplest route. The archive is about 25 MB before dead-stripping, but the final dylib only pulls in what it references.

## 2. Windows-specific code paths

| Area | What the code does | Mac impact |
|---|---|---|
| Allocator (lib.rs:22-51) | Windows: `HeapAlloc(GetProcessHeap())`. Other platforms: `malloc` | Uses `malloc` on Mac, so the caller's `free()` is correct. The `LovelyApplyBufferPatchesResult` struct is `Box`-allocated (lib.rs:164) and freed by the C++ caller with `free()`. On macOS, Rust's `System` allocator uses `malloc` for small-align types, so this matches |
| `build.rs` | Always links userenv, ntdll, ws2_32 | See §1. Gate it |
| Path handling | `std::path` everywhere: `Path::join`, `parent`, `strip_prefix`, `read_dir` | Portable |
| `{{lovely_hack:patch_dir}}` (lib.rs:412-414) | Replaces it with the mod dir, escaping `\` as `\\` | Does nothing on Mac. Paths with `/` work |
| Dump-name length guard (lib.rs:226-227) | Skips the dump if the name is over 100 chars ("path length / wine issue") | Harmless |
| Encoding | `CStr::to_str()` on paths and chunk names. `str::from_utf8` on the buffer | UTF-8 only. A non-UTF-8 plugins path makes `lovely_init` **panic** (`expect("Invalid UTF-8 in path")`, lib.rs:55). The panic can't unwind across `extern "C"`, so the process aborts. A non-UTF-8 Lua buffer returns `ByteBufferInvalid`, and the caller then loads the original buffer. macOS paths are UTF-8, so this is fine in practice |
| Case | Targets and chunk names are lowercased (`normalize_target_name`, lib.rs:303-310). Only the sort order uses lowercased file names | Matching doesn't depend on filesystem case. Copy-patch `sources` paths go to the filesystem as written. A miscased path works on NTFS but would fail on a case-sensitive APFS volume. Default APFS is case-insensitive, so this rarely matters |

Other behaviour to know (the same on every OS):
- `lovely_init(plugins)` writes `lovely.log` and `lovely_dump/` into **`plugins/..`**. It deletes and recreates `lovely_dump/` on every start (lib.rs:90-123). `lovely_apply_buffer_patches` also derives the dump dir from `plugins_directory_path.parent()` (lib.rs:220-224).
- Patch discovery: `plugins/*/lovely.toml` and `plugins/*/lovely/*.toml`. Directories containing `.lovelyignore` are skipped. Order is case-insensitive by name (lib.rs:317-380). A TOML parse error skips that file. An unreadable mod dir fails the whole load.
- `PATCH_TABLE` is a `static mut` with no locking. Concurrent `luaL_loadbufferx` calls only read it after init, so this is fine provided `lovely_init` runs before any hooked load.
- Timestamps: `tracing-subscriber` `LocalTime` → `time` 0.3.44, which calls `localtime_r` on macOS without a single-thread check (`time-0.3.44/src/sys/local_offset_at/unix.rs`). Local times work in the multi-threaded game.
- `tracing_subscriber::registry().init()` (lib.rs:79) installs a **global** tracing subscriber. It panics, and so aborts, if another Rust component in the same process has already set one. That only matters if h2macos links other Rust code that uses tracing.

## 3. Verified run on macOS

Harness (scratchpad, not part of the repo): a C program linked against the fixed `liblovely_lib.a`. One mod `TestMod/lovely/a.toml` with a pattern patch targeting `RoomLogic.lua` plus a `[vars]` entry. One `Ignored/` mod with `.lovelyignore`.

| Chunk name passed | Result |
|---|---|
| `@RoomLogic.lua` | `Ok` (0), patched, var interpolated |
| `@roomlogic.lua` | `Ok` (0) |
| `@Content/Scripts/RoomLogic.lua` | `NoFreeNeededUseOriginalBuffer` (4), not patched |
| `@Scripts/RoomLogic.lua` | 4, not patched |

`lovely_init` returned 0. `lovely.log` had RFC 3339 local timestamps. `lovely_dump/roomlogic.lua` and `roomlogic.txt` were written. Target matching is exact string equality after lowercasing, stripping `@` and appending `.lua` (`patch/pattern.rs:37`, `patch/regex.rs:51`, `patch/copy.rs:29`). So **the chunk name is the whole contract**, and any directory prefix breaks it. That is why Hell2Modding strips `@Content/Scripts/` (below).

## 4. How Hell2Modding wires it

- FFI declarations: `src/hades2/hades_lua.hpp:20-56`. Enums match lib.rs:134-145 and 284-294. The result struct `{char* data_ptr; size_t data_len; int32 status}` matches lib.rs:147-152.
- Init: `src/main.cpp:3485`. `lovely_init(g_file_manager.get_project_folder("plugins").get_path().u8string().c_str())` runs at startup, after the SJSON overlay scan and before the game loads scripts.
- Hook: `src/main.cpp:2927-2929` detours the game's `luaL_loadbufferx` (address from `hades2_symbol_to_address["luaL_loadbufferx"]`, PDB-derived). It also hooks `lua_pcallk`, but only to take `lua_manager_extension::g_manager_mutex` (`main.cpp:1139-1168`), not for lovely.
- Hook body: `src/main.cpp:1193-1236`.
  1. `canonicalize_lovely_chunk_name` strips a leading `@Content/Scripts/`. That prefix is added by Hades2ModExtension (commit a800697, "Fix lovely paths from Hades2ModExtension").
  2. It calls `lovely_apply_buffer_patches(buf, size, name, plugins_path)`.
  3. It calls the original with `result->data_ptr` / `data_len`.
  4. It `free()`s `data_ptr` only when the status is `Ok`. In every other status, `data_ptr` is the original buffer.
  5. It always `free()`s the result struct.
- Link: `CMakeLists.txt:18` includes `lovely.cmake`, and `CMakeLists.txt:78` links `${LOVELY_LIB}` alongside `userenv`/`ntdll` (already needed on Windows).

## 5. What changes on Mac

**Hook target exists and is exported.** `nm -gU "Hades II"` shows `_luaL_loadbufferx` at `0x10002c478`, alongside `_lua_load` and `_lua_pcallk`. No symbol map is needed for it. There are four internal call sites (`otool -tvV`):

| Caller | Chunk name |
|---|---|
| `sgg::ScriptManager::Load(const char*)` (`0x100345e98`) | Game scripts. The name is built by `fsGetPathFileName(path, buf)` (`0x100345cd4`), i.e. The Forge's file-name-only helper. No directory, no `@`, very likely no extension (e.g. `RoomLogic`) |
| `Lua::DoString(const char*, const char*)` (`0x100350800`) | Literal `"chunk"` |
| `luaB_load` (`0x10001cd90`) | Lua `load()` from mods |
| `db_debug` (`0x10001de9c`) | Debug console |

The game calls `luaL_loadbufferx` directly (`bl _luaL_loadbufferx`), so dyld interposition won't catch these calls. It needs an **inline detour** on the function, the same as Hell2Modding (feeds ticket 02). lovely's `normalize_target_name` appends `.lua` when missing, which fits a bare file name. So patches written for Windows (`target = "RoomLogic.lua"`) should match unchanged. **Still to confirm at runtime:** log the `name` argument once in the first hook prototype. This was inferred from disassembly, not observed.

**Hades2ModExtension prefix.** Keep `canonicalize_lovely_chunk_name` as is. It runs on the chunk name string, not on a filesystem path, and that string uses `/` on both platforms.

**Paths.** Pass a UTF-8 absolute POSIX path for `plugins` (on Mac `std::filesystem::path::u8string()` is just `string()`). Watch two things.
- Hell2Modding calls `.u8string().c_str()` on a temporary inside the call expression. That is safe in C++ (the temporary lives to the end of the full-expression), but don't store the pointer.
- **lovely writes into `plugins/..`**: it creates `lovely.log` and recreates `lovely_dump/` on every launch. If the on-disk-layout decision puts `plugins/` inside `Hades II.app/Contents/...`, lovely writes into the signed bundle and adds files under the sealed resources. Pick a `plugins/` whose parent is a writable, non-bundle directory, or patch lovely to take a separate dump/log dir (feeds the "On-disk layout on Mac" fog and ticket 05/06).

**Memory ownership.** The contract is unchanged. On macOS both the patched buffer (`malloc`) and the result struct (Rust `System` → `malloc`) can go to `free()`. Hell2Modding's free logic carries over as is.

**Build.** Link `liblovely_lib.a` plus `-liconv` (and the system libs, which clang adds automatically). Drop `userenv`/`ntdll`/`ws2_32`.

## Open items

- Confirm the Mac `ScriptManager::Load` chunk name at runtime (expected: bare file name such as `RoomLogic`).
- Decide whether h2macos carries the two-line patch locally or upstreams it to xiaoxiao921/lovely-lib. Upstreaming isn't allowed under the Hell2Modding read-only rule, but lovely-lib is a separate repo, so the user decides.
