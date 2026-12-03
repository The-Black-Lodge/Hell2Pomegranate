# rom.memory support file

Each Hell2Pomegranate release can publish a JSON file that lists which `rom.memory` functions and Windows patterns that build supports. h2macmods uses it for compatibility checks. It never assigns a whole mod a Works status.

## Format

| Field | Contents |
|---|---|
| `format` | Always `1` for this shape |
| `Hell2Pomegranate` | SemVer version of the build |
| `commit` | Git commit of the build |
| `functions` | Support rows for `rom.memory` APIs |
| `patterns` | Known Windows patterns and the Mac symbols they resolve to |
| `mid_hooks` | Mid-function replacements the loader will apply |

### `functions` entries

| Field | Contents |
|---|---|
| `name` | API name under `rom.memory` (or `pointer` for the usertype) |
| `status` | `fully_supported`, `partly_supported`, or `unsupported` |
| `limits` | What works on macOS |
| `errors` | What happens on failure or for unsupported use |

### `patterns` entries

| Field | Contents |
|---|---|
| `pattern` | Normalised IDA-style bytes (upper case, `??` wildcards, single spaces) |
| `match` | Always `exact_normalised` |
| `mac_symbol` | Symbol looked up in the Mac binary |
| `tested_with` | Human label for the mod file that was checked (not enforced by itself) |

### `mid_hooks` entries

| Field | Contents |
|---|---|
| `mac_symbol` | Function that must contain the site |
| `windows_offset` | Offset the mod adds on Windows |
| `enforced` | Exact mod, version, file, SHA-256, and callback lines the loader checks |
| `tested_with` | Same identity plus the game build used when writing the patch. Keep this separate from `enforced` |
| `patch_id` | Which hand-written Mac patch runs |

Matching rules match the loader: patterns compare after normalisation; mid-hooks require the Mac symbol address plus offset, the mod file path and SHA-256, and the callback line range. An unknown or unclear pattern is not treated as supported.

## Sample

See [data/hell2pomegranate-memory-support.sample.json](../data/hell2pomegranate-memory-support.sample.json). It is not a signed release file. The loader builds the same JSON from its tables (`known_patterns::support_document_json`).

## Signed release data

When a release publishes this file, put its SHA-256 in that release’s entry in the signed tested-versions list as `memory_support_sha256`. `scripts/make-release.sh` writes the file from the sample that the loader unit tests keep equal to `support_document_json`, with the release version and commit filled in.
