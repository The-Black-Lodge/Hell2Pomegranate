## Update from maintainer discussion (2026-12-09, part 2)

### Answer to Question 2: how does lovely-lib get the files?

Decision: extend `cmake/patches/lovely-lib-macos.patch`. lovely-lib reads project files only. A project path must never be the main folder of lovely-lib. lovely-lib deletes `<parent>/lovely_dump` with `remove_dir_all`.

New export:

`lovely_init_with_local_mods(main, local_dirs[], local_dirs_len, skip_names[], skip_names_len)`

- The arrays are C string arrays, like argv. A null array with length 0 means empty.
- `lovely_init` stays exported. It is a wrapper that delegates with empty lists.

Rules:

1. Skip name matching is ASCII case-insensitive.
2. Installed mods load first. Then local mods load in the given order. The loader sorts by mod ID. The priority sort in lovely-lib is stable. So local patches apply last at equal priority.
3. If a local folder is bad, log to `lovely.log`, skip that folder, and keep the rest of the table. The error behavior for installed folders does not change.

### Symlink hardening

At the `lovely_dump` and `lovely.log` paths:

1. Check the path with `symlink_metadata` first.
2. If the path is a symlink or a file, unlink it.
3. Run `remove_dir_all` only on a real directory.
4. Never write through a link.

### The `./lovely` source folder limit

A `./lovely` source folder that is not named `lovely` cannot be passed with this signature. Accept this limit. Log a warning at scan time. The mod loads without lovely patches. All 12 known packages use the name `lovely`.

### Hot reload

Rebuild the patch table only when a local mod folder changes `lovely.toml`, `lovely/*.toml`, or `.lovelyignore`. Use the existing module reload for `.lua` changes.

Run the rebuild on the game thread through the watcher queue. `PATCH_TABLE` is `static mut`. The watcher thread must only set a flag.

### Folded-in consequences

- The local scan also respects `.lovelyignore` in the local folder.
- `h2_init_lovely` always calls the new function. It passes empty lists when DevMode is off.
- The C++ side checks that the parent of the main folder equals the mod root before the call. If not, it logs an error and skips the init.
