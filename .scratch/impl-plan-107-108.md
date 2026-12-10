# Implementation plan: #107 and #108 combined PR

Status: in progress on branch `feat/107-108-109-local-mods`. Gate passed: #107 has `ready-for-agent`.

**Rules for this work (from the user):**

- Do NOT push anything. Do NOT release, tag, or run make-release. Local commits only; the user reviews in the morning.
- Work in small chunks. Update the "Chunk status" list below at the end of every chunk so a new context can resume.
- Do not ask the user questions; decide and record the decision here.

## Chunk status (update this list as work lands)

- [x] A1: finish `src/seams/hell2pomegranate/local_mods.{hpp,cpp}` (scan_local_mods, watch snapshot/compare, is_valid_mod_guid; fix hpp include order and `lua/module_info.hpp` include).
- [x] A2: add `local_mods.cpp` + `tests/unit/local_mods_tests.cpp` to the `h2_tests` target in CMakeLists.txt; unit tests written; `./run-tests` green (141 tests, 2279 checks, 0 failed, 2026-12-10).
- [x] B1: bind `DevMode`, `AutoImportLocalModsFromPaths`, `AutoImportLocalModsExcludePaths` (commit b4dbf91; `src/seams/hell2pomegranate/dev_mode.{hpp,cpp}`, `h2_dev_mode::init` called from rom_glue.cpp after general config).
- [x] B2: `load_local_mods` in `lua_manager.{hpp,cpp}` (commit c1d94e0): merges the scan into the installed map before the dependency sort and missing-dep check; replace rule by guid overwrite; the installed-mod scan and `get_module_info` unchanged.
- [x] B3: `module_info.m_data_folder_path` (new field); `_PLUGIN.plugins_data_mod_folder_path` (lua_module.cpp) and `_PLUGIN.sjson_data_path` (lua_module_ext.hpp) use it when set (commit c1d94e0).
- [x] C1: extend `cmake/patches/lovely-lib-macos.patch`: `lovely_init_with_local_mods(main, local_dirs[], len, skip_names[], len)`; `lovely_init` becomes a wrapper; ASCII case-insensitive skip names; per-local-folder error log+skip; symlink hardening at `lovely_dump`/`lovely.log` (symlink_metadata, unlink links, remove_dir_all only on a real dir). Done: lib.rs reworked (load() appends into shared tables, is_skipped, Debug on PatchTableLoadResult, try_init so repeated init does not panic); patch regenerated from the pinned source's git diff; re-fetched + patched from scratch; `lovely_build` green; `nm` shows `_lovely_init` and `_lovely_init_with_local_mods`.
- [ ] C2: C++ side (`hades_lua.hpp` extern decl, `src/borrowed/h2m/hades2/lovely.cpp`): always call the new function (empty lists when DevMode off); check parent(main) == mod root before the call; skip_names = replaced installed mods (skip `plugins/<guid>/lovely` too).
- [ ] D1: hot reload: watch local scripts folders (snapshot/compare seam); `.lua` changes route through init_file_watcher/process_file_watcher_queue; lovely toml/`.lovelyignore` changes set a flag, rebuild on the game thread.
- [ ] E1: full `./run-tests` green; `cmake --build build` green; local commit(s); final note in this file. NO release, NO push.

## Key facts for resuming

- Branch: `feat/107-108-109-local-mods` in `/Users/jen/repos/h2macos` (NOT Hell2Modding).
- Issue texts + comments: `/tmp/issue107.md`, `/tmp/issue107-comments.md`, `/tmp/issue108-comments.md`, `/tmp/issue109-comments.md` (regenerate with `gh issue view N --repo The-Black-Lodge/Hell2Pomegranate --json body/comments -q ...` if gone).
- `local_mods.hpp` currently includes `"module_info.hpp"` — must be `"lua/module_info.hpp"` (file lives in src/borrowed/rom/lua/).
- `local_mod` uses `copy_entry` before its declaration — move `copy_entry` above `local_mod` in the hpp.
- `module_info` fields: `m_path, m_folder_path, m_guid, m_guid_with_version, m_manifest{name, version_number, version(semver), description, dependencies, dependencies_no_version_number, rom_soft_deps, rom_soft_deps_no_version_number}`.
- Installed-mod load path: `lua_manager::load_all_modules<T>` (lua_manager.hpp:204) scans plugins folder recursively (follows symlinks), `get_module_info` (lua_manager.cpp:24-58) needs manifest.json, guid = folder name `AuthorName-ModName`.
- lovely-lib pinned source in `build/_deps/lovely_lib-src`; `lovely_init` at crates/lovely-lib/src/lib.rs:83; `PATCH_TABLE` is `static mut`; dump = `<parent(plugins)>/lovely_dump` removed with `remove_dir_all` at init.
- Config: `big::config::general->bind("General", "DevMode", false, ...)`; file `config/Hell2Pomegranate-General.cfg`; parser skips `#` lines; lists are one string split on `;` (issue rule).
- Tests: add source files to the `h2_tests` target in CMakeLists.txt (explicit list, no glob); run `./run-tests`; test helpers `h2test::new_folder/write/read`, macros in `tests/unit/test.hpp`.
- Style: no em dashes or contractions in src/seams/hell2pomegranate string literals (text_core.pl); borrowed files need `Hell2Pomegranate:` divergence comments.

## Scope

One combined PR for #107 (load in-development mods) and #108 (lovely patches from local mods).

#109 (data folder paths) is deferred. Its approach is decided: a persisted copy of the installed data under the mod root, at `dev_data/<guid>/`. The implementation is not in this PR. See `.scratch/issue-109-comment.md`.

## Work items

1. Config: bind `DevMode`, `AutoImportLocalModsFromPaths`, `AutoImportLocalModsExcludePaths` in `[General]`.
2. Local scanner: expand `~`, search include paths minus exclude paths, find `thunderstore.toml`, read `[package]` and `[package.dependencies]`, resolve `[[build.copy]]` targets, require `main.lua`, keep an in-memory manifest.
3. Loader: load local mods like installed mods. A local mod replaces an installed mod with the same ID. Skip `plugins/<guid>/lovely` of a replaced mod. Point `_PLUGIN` data paths at the project data folder when present.
4. lovely-lib patch: add `lovely_init_with_local_mods`. Keep `lovely_init` as a wrapper. ASCII case-insensitive skip names. Stable priority sort. Log and skip a bad local folder. Symlink hardening at the `lovely_dump` and `lovely.log` paths.
5. C++ side: `h2_init_lovely` always calls the new function with empty lists when DevMode is off. Check that the parent of the main folder equals the mod root.
6. Hot reload: watch local scripts folders. Rebuild the patch table only on changes to `lovely.toml`, `lovely/*.toml`, or `.lovelyignore`. `.lua` changes use the existing module reload. Run the rebuild on the game thread.
7. No writes to project folders: audit every code path that could write, move, or delete a file in a scanned folder.
8. Tests: unit tests for the scanner, path expansion, skip matching, and symlink cases. Run `./run-tests` before the commit. The text tests enforce the writing style.

## Out of scope for this PR

- #109 persisted copy of the installed data (deferred, approach decided).
- The `_PLUGIN` project folder write problem (deferred).

## Decisions recorded (2026-12-09)

- Lovely log and dump stay in the mod root. No new folder and no placement code.
- #107 and #108 ship as one combined PR.
- Lovely patch discovery for local mods: see `.scratch/issue-108-comment.md`.
- Skip `plugins/<guid>/lovely` of an installed mod that a local mod replaces.
- #109 approach: persisted copy under the mod root. Implementation deferred. See `.scratch/issue-109-comment.md`.