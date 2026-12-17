# Tests

## Automatic tests

Before you commit a code change, run this command from the main folder:

```sh
./run-tests
```

The command builds and runs all automatic tests. It fails if a test fails. It does not build or change the Hell2Pomegranate library. The first build can download the dependencies. The tests do not use the internet.

| File | Tests |
|---|---|
| `safety.pl` | The safety rules |
| `unit/` | Start options, paths, settings, GUI settings and the overlay key, the release of keys after the overlay frames stop, known patterns, mod state, mod patches, TOML options, TOML text errors, probe logs, crash reports, the obstacle guard, the sort score stack patch, sprite outline requests, Bink flashes and outlines, the dev data folder rules, the local data folders and the data path redirect, full mod paths and the model file list, the project folder write warning, the thread frame allocator size, the Lua allocator lock, the log flush, the lovely patch table lock, the text buffers, the instruction search of the mesh hide, and the text of the console files |
| `memory_support.pl` | The `rom.memory` support JSON sample (core Perl only) |
| `text_core.pl` | Em dashes and contractions in `src/core` and `src/seams/hell2pomegranate` string literals; protected log markers |
| `text.pl` | Writing-style checks on README, glossary, ADRs, and agent docs (em dashes, contractions, long sentences, links, warnings) |
| `scripts.sh` | `install.sh` and `uninstall.sh`, with invented files |
| `build.sh` | The checks of build inputs, tools, the game library, private paths, notices, release package scripts, the release data list, `make-release`, and the LGPL source package |

Each group of tests uses new temporary folders, which include its home folder. macOS uses the rules in `sandbox.sb` to stop these actions:

- Use of the network
- Changes to files out of the test folder
- Access to the usual folders for Steam, saves, mods, and Hell2Pomegranate logs
- Use of `open`

Do not use recursive deletion in a script. Use `scripts/with-temp-folder.pl` for temporary folders. It deletes only the folder that it made. If that folder changed, it does not delete it. Do not delete or replace a file unless the code can identify it. Do not follow links. `build.sh` examines the scripts and the loader code for unsafe deletion.

Add tests for each code change. If the code needs the game or Steam, test it manually. Do not add that test to `run-tests`. The release script must not run manual tests. The maintainer must record the results of manual tests.

## Manual tests

- `mods/`: test mods. Copy one into `~/Library/Application Support/Hell2Pomegranate/plugins/` and check the log.
  - `Hell2Pomegranate-LuaErrorTest`: Lua errors from the `rom.toml` binding (#19). Every call fails with a normal Lua error, and once a save is loaded the log must not contain the warning about a C++ exception still marked as caught.
  - `Hell2Pomegranate-DrawTest`: the `rom.data` draw functions and `rom.gpk` (#21, #30, #32). Its "DrawTest" overlay window works on Melinoe's staff by default. With the staff equipped: Hide/Show mesh (`draw_set_mesh_visible`) and Hide/Show entry (`draw_set_visible`) must remove and restore it; Pool stats (`draw_dump_pool_stats`) and Populate textures (`draw_populate_entry_textures`) log their results; Decompress gpk (`rom.gpk.decompress_file`) writes the game's DiscoBall model as `.gr2` files under `plugins_data/Hell2Pomegranate-DrawTest/gpk`.
  - `Hell2Pomegranate-SocketTest`: LuaSocket (#25). Start `nc -l 127.0.0.1 47123` before launching the game; once the mods load, nc prints "Hell2Pomegranate SocketTest: LuaSocket 3.1.0, time ...", and the log shows each `require` succeeding.

### Dev mode: local mods (#107, #108)

Results of the manual test for PR #110, on 2026-12-10, with commit `390041a` installed by `scripts/install.sh`.

Setup: `DevMode = true`. `AutoImportLocalModsFromPaths` had a folder of test projects and a clone of JowdayDamageMeter. `AutoImportLocalModsExcludePaths` had one subfolder of the test projects. The test projects were:

- a new local mod with a `./plugins_data` entry;
- a local copy of an installed mod with lovely patches (NikkelM-Cosmetics_API 3.0.2);
- a project with `lovely/` and `lovely.toml` at the project root (the zannc-Droppable_Gods layout);
- a project with only `lovely.toml` in the scripts folder;
- bad projects: no `main.lua`, a broken toml file, no `package.name`;
- a second project with a mod ID that was already loaded;
- a project in the excluded folder, and a link to it in the search folder.

Results. All steps passed.

1. The new local mod loaded. `_PLUGIN.plugins_data_mod_folder_path` and `_PLUGIN.sjson_data_path` pointed to the data folder of the project.
2. The local JowdayDamageMeter and the local Cosmetics_API replaced the installed mods. The log said so. JowdayDamageMeter worked in the game.
3. `lovely.log` skipped the patch folders of the two replaced installed mods. The local Cosmetics_API patches applied one time.
4. The patches from the root `lovely/`, the root `lovely.toml`, and the scripts folder `lovely.toml` applied. `lovely_dump` showed them.
5. Each bad project and the second project with the same mod ID were skipped with a log line. The excluded project and the link did not load.
6. A `.lua` change reloaded the mod one time, without a restart.
7. A change to a lovely patch file rebuilt the patch table one time. `lovely.log` continued to get lines after the rebuild.
8. Changes to other files in the project (a `.txt` file and a `.lua` file in `build/`) did nothing.
9. When the root `lovely.toml` was removed, the patch table was rebuilt one time, with no warning. The `.lua` reload continued to work. When the file was put back, the patch table was rebuilt one time and the file loaded again.
10. With `DevMode = false`, no local mod loaded, and no dev mode line was in the log. The installed mods and their lovely patches loaded as usual.

The test found two problems, and both were fixed before this record. A missing patch file stopped the watcher (fixed in `b9f0205`). Each change was handled two times, because the game makes its Lua manager two times and each one started a watcher (fixed in `390041a`).

A rebuilt patch table applies only to the scripts that the game loads after the rebuild. To see a patch change in scripts that are already loaded, restart the game.

### Dev mode: project folder write warning (#116)

Results of the manual test on 2026-12-11, with commit `8880991` installed by `scripts/install.sh`.

Setup: `DevMode = true`, with the test projects from the #107 test. A new test project, `DevTest-WriteLocal`, has a `./plugins_data` entry. Its `main.lua` reads one file from the data folder of the project. Then it writes a file with `io.open`, makes a folder with `rom.path.create_directory`, renames the file with `os.rename`, and removes the renamed file with `os.remove`.

Results. All steps passed.

1. The first write (`io.open`) gave one warning with the mod ID and the path.
2. The later writes gave debug lines only: `rom.path.create_directory`, `os.rename` (one line for the old name and one for the new name), and `os.remove`.
3. The read gave no line.
4. After a save load, the Lua state reload ran the mod again. The same writes gave debug lines only, with no second warning.
5. The other local mods gave no line.

The first test, with commit `c7ac880`, found one problem: the warning came again after a save load. Commit `8880991` fixed it.

### Dev mode: local data folders (#117)

Results of the manual test on 2026-12-11, with commit `bbe5472` installed by `scripts/install.sh`.

Setup: `DevMode = true`, with the test projects from the #107, #109, and #116 tests:

- the local JowdayDamageMeter, with a `./plugins_data` entry (`./packages`), which replaces the installed mod;
- the local Jowday-Perfectoinist, with no data entry, which replaces the installed mod and has a dev data folder;
- `DevTest-WriteLocal`, a new local mod with a `./plugins_data` entry. It reads and writes a file through `rom.paths.plugins_data()/<guid>`, and its data folder has one SJSON overlay file.

Results. All steps passed.

1. The loader decided the data folders one time, at the start, and wrote one redirect line for each local mod with a data folder. A save load did not repeat them.
2. The startup scan skipped the installed data folders of Jowday-DamageMeter and Jowday-Perfectoinist, and scanned the local data folders.
3. The game loaded the packages of both mods from the local data folders. Perfectoinist worked, and its graphic showed in the game.
4. The SJSON overlay scan added the overlay file from the data folder of `DevTest-WriteLocal`. There was no error.
5. The read through `rom.paths.plugins_data()/<guid>` found the file in the data folder of the project. The write through it went into the same folder, with the #116 debug line. The installed `plugins_data` folder got no `DevTest-WriteLocal` folder.

Not tested: the #33 absolute path rule for a local data folder. No test mod opens a model or a package by its absolute path.

### Full mod paths and model files (#144, #145)

Results of the test on 2026-12-14, with a build of the changes for #144 and #145 installed by `scripts/install.sh`. The game build was 25481925.

Setup: an automatic start-up test started the game and loaded a save, one time for each set of mods: no mods, JarlUlsfark-AspectYoungMel 1.0.13, the two SW_ZY mods together (handsomer_portrait_replacement 1.0.1 and more_comfortable_cloth 1.0.4), and NikkelM-Zagreus_Journey 1.3.0.

Results. The save loaded with each set, and the loader log had no errors.

1. With AspectYoungMel, `Hades II.log` had no `Failed to insert existing ModelFile` lines, no `Ran out of static vertex buffer memory` lines, and no temporary models. Version 0.3.0 gave 41, 5, and 5 of these lines.
2. The loader found the packages of the two SW_ZY mods in their nested folders. `Hades II.log` had no `.pkg` error for them.
3. With Zagreus_Journey, the only new lines were for `.bank` files that do not exist. The game also writes these lines for its own packages.

Not tested: nobody looked at the portraits, the weapon models, or the enemies in the game. No dev mode local mod with a package was in the test.
