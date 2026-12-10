## Update from maintainer discussion (2026-12-09, part 2)

Earlier decisions stay in force:

- The config settings, the scan rules, the in-memory manifest, the dependencies, and hot reload.
- A local mod replaces an installed mod with the same ID.
- `_PLUGIN.plugins_data_mod_folder_path` and `_PLUGIN.sjson_data_path` point to the project data folder.

New decisions:

1. The lovely log and the dump stay in the mod root, as today. No new folder and no placement code. The main folder passed to lovely-lib stays the installed `plugins` folder.
2. #107 and #108 ship as one combined PR.
3. Lovely patch discovery for local mods: see the update on #108.
4. Skip `plugins/<guid>/lovely` of an installed mod that a local mod replaces.
5. #109 (data folder paths): the approach is decided, a persisted copy under the mod root. The implementation stays in deferred #109 and is out of scope for this PR. The two `_PLUGIN` path decisions above are unchanged.
