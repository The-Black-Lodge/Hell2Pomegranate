# Signed list of tested game versions

h2macmods downloads this list for h2macos. The maintainer can update it without a new h2macos release. The file uses the [signed release data](https://github.com/The-Black-Lodge/h2macmods/blob/main/docs/release-data.md) format with `project` set to `h2macos` and the signature namespace `h2macos-release`.

## Extra JSON fields for h2macos

In addition to the usual `releases` list, the JSON can include:

| Field | Contents |
|---|---|
| `games` | Tested game files for each h2macos version |
| `originals` | Right original libraries by exact game IDs, even when h2macos was not tested with that game |

### `games` entries

| Field | Contents |
|---|---|
| `h2macos` | SemVer version of h2macos |
| `depot` | Mac depot ID, such as `1145355` |
| `manifest` | Manifest ID for those exact files |
| `build` | Steam build ID, for reference only |
| `game_version` | The game's own version string, for reference only |
| `result` | `works` or `does_not_work` |
| `reason` | Required when the result is `does_not_work` (maximum 500 characters) |
| `blocks_unmodded` | Optional. `true` if a known problem can stop an unmodded start |

A game version that is not listed is not tested.

### `originals` entries

| Field | Contents |
|---|---|
| `depot` | Mac depot ID |
| `manifest` | Manifest ID |
| `size` | Size of the right original library in bytes |
| `sha256` | SHA-256 of that library file |

Never invent data for an unknown game.

### `releases` extra fields for h2macos

| Field | Contents |
|---|---|
| `dylib_sha256` | SHA-256 of the published dylib |
| `min_h2macmods` | Oldest h2macmods SemVer that can install this release |
| `memory_support_sha256` | Optional. SHA-256 of that release’s `rom.memory` support JSON ([rom-memory-support.md](rom-memory-support.md)) |
| `blocks_unmodded` | Optional. Same meaning as above, for a bad or problem release |

## Sample

See [data/tested-versions.sample.json](../data/tested-versions.sample.json). It is not signed. Do not use it as a real list.
