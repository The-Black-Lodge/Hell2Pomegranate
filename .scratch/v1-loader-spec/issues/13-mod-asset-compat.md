# Do Windows-built mod assets load in the Mac build?

Type: research
Status: open
Blocked by: none

## Question

Mods ship assets built on Windows. Zagreus Journey ships `.pkg`/`.pkg_manifest`, `.bik`/`.bik_atlas`, FMOD `.bank`/`.fsb`, `thing_bin` and `map_text`; Perfectoinist ships a `.pkg`. Can the Mac build of Hades II read them unchanged?

Spot checks so far ([priority mods](../research/priority-mods.md)): same `.pkg` container header (`20000007 0100`) and same FMOD desktop bank format. Still open:
- Texture compression formats inside packages. Compare entries in a Mac `Content/Packages/1080p/*.pkg` with Zagreus Journey's packages, and check whether the Mac renderer (The Forge on Metal, Apple Silicon) decodes every format they use.
- Bink 2: are Windows `.bik` files playable by `libBink2MacArm64`?
- `thing_bin` / `map_text`: does the Mac build expect a platform-specific variant (Mac Hades 1 keeps `thing_bin` under `Content/macOS/Maps`)? Where does Mac Hades II keep its own?
- Anything else the Mac build reads from a platform folder that mods would need to mirror.

Static analysis only. Findings go in `../research/mod-asset-compat.md`. If an asset type can't be read, say whether conversion is feasible.
