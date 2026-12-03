# Mod state in the probe log

Each game start writes machine-readable state lines so h2macmods can tell whether mods were on for that process. The line `rom: boot done` alone does not mean mods are on.

## Line shape

```
hell2pomegranate-state pid=12345 start_unix=1700000000 version=0.1.0-dev mods=off
```

| Field | Meaning |
|---|---|
| `pid` | Process ID of that game start |
| `start_unix` | Unix time when boot began |
| `version` | `HELL2POMEGRANATE_VERSION` |
| `mods` | `unknown`, `on`, `off`, or `failed` |

## Order

1. `mods=unknown` when boot starts
2. Final state after the mod system result is known: `off` (disabled), `on` (hooks installed), or `failed`
3. `rom: boot done` after a non-throwing boot (including when mods are off)
4. When disabled, the older line `rom: disabled by rom_enabled (environment or argument)` is still written for old readers

No saves, paths, or account data are included. If the probe log cannot be opened, these lines are skipped and the game still starts.
