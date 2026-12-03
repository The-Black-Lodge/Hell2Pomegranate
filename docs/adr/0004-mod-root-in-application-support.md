# 4. The mod root lives in ~/Library/Application Support/Hell2Pomegranate

Status: accepted (2026-11-29)

On Windows the mod root (`plugins/`, `plugins_data/`, `config/`, lovely's `lovely.log` and `lovely_dump/`) is a `ReturnOfModding` folder next to the game executable.

On Mac we put it at `~/Library/Application Support/Hell2Pomegranate/`. That folder holds `plugins/`, `plugins_data/` and `config/` directly. It sits outside the signed `.app` and outside Steam's folder. Steam's verify and game updates never touch mods.

lovely rewrites `lovely_dump/` next to `plugins/` on every launch, which rules out the bundle. It is also where Hell2Pomegranate's config already lives.

Mods reach these folders only through `rom.paths.*`. The location is not part of the rom API. The folder is hidden in Finder by default, so the README explains how to open it.

## Considered options

- **Next to the .app** (`steamapps/common/Hades II/ReturnOfModding`): the closest match to Windows, and easy to find through "Browse local files", but it lives inside Steam's managed folder.
- **Inside the .app** (`Contents/Resources/ReturnOfModding`): the most literal match to Windows, but updates may wipe it and lovely would write into the bundle on every launch.
