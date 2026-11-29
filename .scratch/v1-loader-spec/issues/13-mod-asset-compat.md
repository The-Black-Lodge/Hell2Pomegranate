# Do Windows-built mod assets load in the Mac build?

Type: research
Status: resolved
Blocked by: none

## Question

Mods ship assets built on Windows. Zagreus Journey ships `.pkg`/`.pkg_manifest`, `.bik`/`.bik_atlas`, FMOD `.bank`/`.fsb`, `thing_bin` and `map_text`; Perfectoinist ships a `.pkg`. Can the Mac build of Hades II read them unchanged?

Spot checks so far ([priority mods](../research/priority-mods.md)): same `.pkg` container header (`20000007 0100`) and same FMOD desktop bank format. Still open:
- Texture compression formats inside packages. Compare entries in a Mac `Content/Packages/1080p/*.pkg` with Zagreus Journey's packages, and check whether the Mac renderer (The Forge on Metal, Apple Silicon) decodes every format they use.
- Bink 2: are Windows `.bik` files playable by `libBink2MacArm64`?
- `thing_bin` / `map_text`: does the Mac build expect a platform-specific variant (Mac Hades 1 keeps `thing_bin` under `Content/macOS/Maps`)? Where does Mac Hades II keep its own?
- Anything else the Mac build reads from a platform folder that mods would need to mirror.

Static analysis only. Findings go in `../research/mod-asset-compat.md`. If an asset type can't be read, say whether conversion is feasible.

## Answer

Yes, unchanged. The Mac build itself ships Windows-built assets (package texture names are `..\Temp\Win\Atlases\…`, text files are CRLF), so mod assets are in the formats it already reads.
- Packages: the same LZ4 v7 container; textures are BC7, plus a few BGRA8 (the same set vanilla Mac uses); manifests are atlas v4 on both sides.
- Bink: `libBink2MacArm64` accepts `KB2j` and `KB2n` (it rejects only `KB2l`). FMOD banks (FMT 142) and FSB5 Vorbis are identical. `thing_bin` is `SGB1` v12 on both.
- Mac Hades II has no platform folder (only `Content/Shaders/Metal`). Its layout matches Windows (`Maps/bin`, `Packages/1080p`, `Movies/1080p`, `Audio/Desktop`). No conversion is needed. What remains is the loader's file redirection.

Details: [mod asset compat](../research/mod-asset-compat.md)
