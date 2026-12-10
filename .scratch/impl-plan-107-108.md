# Implementation plan: #107 and #108 combined PR

Status: done on branch `feat/107-108-109-local-mods`, opened as PR #110 (pushed after E1 on maintainer instruction; the "do NOT push" rule below was overridden for that step only). Gate passed: #107 has `ready-for-agent`. Review pass 1 addressed on top (commit below): skip-list case bug, lovely.toml-only mods, watcher folders, log_init guard, one scan per session, throw-safe directory read, plus docs and tests.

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
- [x] C2: C++ side (commit 0cb91be): `hades_lua.hpp` declares `lovely_init_with_local_mods`; `lovely.cpp h2_init_lovely` always calls it (empty lists when DevMode off); checks parent(plugins) == mod root before the call and logs an error + returns otherwise; skip_names = replaced installed mods (lowercase, matched inside lovely-lib). Added the missing `lowercase_ascii` definition to local_mods.cpp. `cmake --build build --target hell2pomegranate` green; `./run-tests` green (141 tests, 2279 checks, 0 failed).
- [x] D1: hot reload done. `src/seams/hell2pomegranate/lovely_rebuild.{hpp,cpp}`: atomic request/take rebuild flag. `init_local_mods_file_watcher` (lua_manager.cpp, started from `setup_file_watchers`): 500 ms thread snapshots each local scripts folder (name, size, mtime); a `.lua` change goes through the existing reload queue (`queue_module_file_change` + `try_process_file_watcher_queue`); a `lovely.toml`, `lovely/*.toml` or `.lovelyignore` change only sets the flag, because PATCH_TABLE is static mut inside lovely-lib and the game thread owns the rebuild. `h2_lovely_rebuild::rebuild_if_requested()` runs on the game thread from `process_file_watcher_queue` and calls `init_lovely_table` in lovely.cpp (split out of `h2_init_lovely`; re-runs the local scan each rebuild). Adds `tests/unit/lovely_rebuild_tests.cpp` (2 tests: one-request handoff, concurrent merge) and CMake registration. Build green; `./run-tests` green (143 tests, 2285 checks, 0 failed). `rebuild_if_requested` itself needs the game: manual test only.
- [x] E1: `cmake --build build` green (all targets: imgui, h2lua, AsyncLogger, lovely_build, h2rom, link_stub, hell2pomegranate); `./run-tests` green (143 tests, 2285 checks, 0 failed, 2026-12-10). Local commits only. NO release, NO push. Closing note below.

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
- C2 follow-up: the two declarations added with C2 (`hades_lua.hpp` extern for `lovely_init_with_local_mods`, `local_mods.hpp` `lowercase_ascii`) were left out of commit 0cb91be. They ship in a fixup commit before D1. The C2 plan line above was updated after the fact; the plan file update rides with the D1 commit.
- Lovely-lib patch refactor after C1: `PatchTable::load` split into `collect_patch_files` + `process_patch_files`; new `load_local` honors `.lovelyignore` for local folders and dedupes a folder reached through two patch locations (`seen_local_dirs`); `filename_cmp` moved out of `load`. Verified: recompiled `liblovely_lib.a` (newer than the patched source, `nm` shows `load_local` and `collect_patch_files`), dylib exports `_lovely_init` and `_lovely_init_with_local_mods`, `./run-tests` green.
- D1 test rule (CLAUDE.md "Add tests for each code change"): the rebuild flag seam got unit tests in `tests/unit/lovely_rebuild_tests.cpp`. The rebuild itself (PATCH_TABLE is static mut, game thread only) cannot run in `h2_tests`; it is a manual test, recorded here.

## Closing note (E1, 2026-12-10)

The combined #107/#108 work is complete on branch `feat/107-108-109-local-mods`, 9 work commits on top of `origin/main` (375a6fe), not pushed. A 10th commit carries this closing note:

1. `381b147` Add the local mod scan rules and their tests (#107, #108). Chunk A1/A2.
2. `b4dbf91` Bind the dev mode config settings (#107). Chunk B1.
3. `c1d94e0` Load the local mods like installed mods (#107). Chunks B2/B3.
4. `2cca1ee` Extend the lovely-lib patch: lovely_init_with_local_mods, skip names, symlink hardening (#108). Chunk C1.
5. `0cb91be` Call lovely_init_with_local_mods with the local mod folders (#108, C2).
6. `e8792d1` Declare the lovely export and the lowercase helper (#108 fixup).
7. `b78a281` Split the lovely patch loaders and dedupe local folders (#108).
8. `c0a0fcd` Watch the local mod folders and rebuild the lovely table (#107, #108, D1).
9. `0b5f77a` Record the issue decisions for #107, #108, and #109.

Final gates: `cmake --build build` green (all targets); `./run-tests` green (143 tests, 2285 checks, 0 failed, all groups: safety, unit, memory_support, text_core, text, scripts, build).

Manual tests for the maintainer (the game paths that `run-tests` cannot cover):

- Local mod replaces an installed mod with the same ID: the local `scripts/` and `lovely/` load; the installed `plugins/<guid>/lovely` is skipped; the log names the local folders in load order.
- `_PLUGIN.plugins_data_mod_folder_path` and `_PLUGIN.sjson_data_path` point to the local mod folder when it replaces an installed mod (Zagreus_Journey style mods write there).
- Hot reload: editing a `.lua` file in a local scripts folder reloads it; editing `lovely.toml`, a `lovely/*.toml`, or `.lovelyignore` rebuilds the lovely patch table without a restart (the rebuild runs on the game thread).
- DevMode off: the local scan does not run and the empty lists keep the old behavior.

Issue #109 stays deferred; the approach is in `.scratch/issue-109-comment.md`.

Update after E1: the maintainer asked for a pull request. The branch is pushed and PR #110 (https://github.com/The-Black-Lodge/Hell2Pomegranate/pull/110) is open against `main`, closing #107 and #108. No tag and no release were made. The manual game tests above still need to run and be recorded in `tests/README.md` before the merge.

## Review pass 1 (PR #110, 2026-12-10)

One commit on top of `dc23571`, addressing the PR review comments:

1. Skip-list case bug (blocker): the old code kept the local mod IDs in their toml case and matched them against the lowercase folder name, so the skip list stayed empty for every ID with a capital letter. New seam `replaced_installed_folder_names` lowercases the IDs, keeps the folder name, sorts the result. `hades2/lovely.cpp` uses the seam.
2. Lovely.toml-only mods (bug): `find_lovely_dirs` now passes the scripts folder when it holds a `lovely` subfolder OR a real `lovely.toml` file, because lovely-lib reads the toml from the folder it gets.
3. Watcher missed patch folders outside scripts: the watcher now watches the scripts folder plus every `mod.lovely_dirs` entry, deduped.
4. `log_init` ran again on every rebuild and dropped the logger: one-time guard (`LOG_DONE` AtomicBool) in the patched `lib.rs`; the patch file regenerated from the cloned source and verified to apply to the pristine tree (git worktree check).
5. Double scan and rebuild rescan: new seam `session_local_mods` scans once per session; `hades2/lovely.cpp` and `lua_manager::load_local_mods` share it; the rebuild reuses `m_local_mods` instead of walking the folders again.
6. `directory_iterator` could throw at boot: the seam uses the error_code overloads and never throws. `is_excluded` uses `path.lexically_relative` (the free `relative()` can follow links). The project detection uses `symlink_status`.
7. Wrong `seen_guids` comment fixed; it now says the replace rule lets the local mod win.
8. Missing trailing newlines added to the files the branch added (11 files).
9. Tests: the loader merge (`merge_local_mods_into_module_map`), the skip-list case rule, the unreadable plugins folder, the lovely.toml-only mod, the linked lovely.toml, the watch snapshot for a folder outside scripts, the session scan one-time rule, and the read-only test now asserts the folder listing did not change.
10. Docs: new `docs/details.md` section "Development: local mod projects".

Gates: `cmake --build build` green; `./run-tests` green (149 tests, 2303 checks, 0 failed). The manual game tests still need the maintainer; the review reply records that.

## Review pass 2 (PR #110, 2026-12-10)

The reviewer confirmed all 10 pass-1 items are done. Two follow-ups, one commit on top of `a5fc184`:

1. A root `lovely/` folder made the watcher read the full project (the zannc-Droppable_Gods layout: `find_lovely_dirs` location 2 stores the project root, so the snapshot walked `.git`, `node_modules`, and build output twice per second). New seam `watch_targets_for_mod` (`src/seams/hell2pomegranate/local_mods.{hpp,cpp}`) computes the watch targets: the scripts folder stays whole, and every other lovely folder contributes only `<dir>/lovely` (when it is a real directory) and `<dir>/lovely.toml` (when it is a real file). Links never join and the list is deduped. `snapshot_local_mod_watch` now also accepts a single file target for the toml. `init_local_mods_file_watcher` uses the seam; the inline dedupe loop and the `<algorithm>` include are gone from `lua_manager.cpp`. Tests: the outside-scripts test now goes through the seam; the new "the watch targets skip the rest of the project" test builds the zannc layout with `build/output.lua`, `node_modules`, and a stray `.txt` file, and checks that the snapshot holds only the three script/patch files, that changes outside the patch folders set no flags, and that both patch locations still rebuild.
2. Docs said too much about writes: the "Development: local mod projects" section now says a mod can still write into the project folder, because the `_PLUGIN` data paths point at the `./plugins_data` entry inside the project (the #109 warning).

Gates: `cmake --build build` green; `./run-tests` green (150 tests, 2313 checks, 0 failed, all groups). The reviewer's "For the game test" items are manual checklist entries for the maintainer; the PR reply records that. Results go into `tests/README.md` when the checklist runs.

Update 2026-12-10: the manual tests ran in the game and passed. The results are in `tests/README.md` ("Dev mode: local mods"). The test found two problems, fixed in `b9f0205` and `390041a`. The dev mode UI follow-up is #111.
