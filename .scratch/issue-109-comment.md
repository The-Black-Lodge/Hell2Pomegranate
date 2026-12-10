## Update from maintainer discussion (2026-12-09, part 2)

### Decision: dev mode makes a persisted copy of the installed data

A local mod that replaces an installed mod does not see the installed data in `plugins_data/<guid>`. This breaks mods like Zagreus_Journey, which copy game files into that folder.

Decision: when a local mod replaces an installed mod, Hell2Pomegranate copies the installed `plugins_data/<guid>` folder into a dev data folder under the mod root. The local mod reads and writes this copy. The installed folder stays untouched.

The copy lives at `~/Library/Application Support/Hell2Pomegranate/dev_data/<guid>/`. The name is `dev_data`. It needs a glossary entry in CONTEXT.md before implementation.

### When to copy

Copy only when the dev data folder does not exist. Do not overwrite or refresh an existing copy. The copy is the local mod's persistent writable state. This keeps mods like Zagreus_Journey from redoing first-time setup on every launch.

If the installed mod updates and adds new data, the copy can go stale. This is a known limit. To reset, the dev deletes the dev data folder.

### What to copy

Copy only `plugins_data/<guid>`. Do not copy the config folder. This matches the gap and avoids config conflicts.

### Cleanup

Do not delete a dev data folder automatically in the first version. When the local mod scan runs, the loader logs a warning for each dev data folder whose mod ID is not in the local mod scan. The dev deletes old folders by hand.

Automatic cleanup can come later. It must delete only folders the loader made. It must not follow links. It must log every deletion.

### Safety rules

The copy and any cleanup must follow the file safety rules in CLAUDE.md:

- Delete or replace only files the loader made and can identify.
- Do not follow links.
- Add tests for empty, incorrect, and linked paths.

### Scope

This decision stays in deferred #109. It is not part of the combined #107 and #108 PR. The `_PLUGIN` project folder write problem is also out of scope here. It stays deferred.
