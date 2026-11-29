> **Correction (2026-11-28, from [mac-symbol-https://github.com/The-Black-Lodge/h2macos/issues/1](mac-symbol-https://github.com/The-Black-Lodge/h2macos/issues/1)):** `PlatformOpenFile` is present on Mac as `FileStreamOpen` (0x10005a1d8, extra leading `IFileSystem*`). `CreateStream`/`CreateStreamWithRetry` are inlined, but one hook on `FileStreamOpen` covers them.

# Priority mods: Zagreus Journey and Jowday mods

Gathered 2026-11-28 at the user's request. Facts only, no decisions. Downloaded from Thunderstore (latest versions) into the session scratchpad and only grepped/inspected; nothing was executed.

## Upstream freshness (checked first)

- ReturnOfModdingBase upstream `master` is `693360501a` (2026-08-25), the same commit Hell2Modding pins. There is nothing newer. The local `Hell2Modding/build/_deps/rom-src` is stale (`abed48d`); research that grepped it can be wrong.
- Hell2Modding local `master` = remote `master` = `a800697` (also the `nightly` release, 2026-11-23).
- **Correction:** `rom.path.copy_file` *does* exist in ReturnOfModdingBase at HEAD (`src/lua/bindings/path.cpp`). [windows-only-surface.md](windows-only-surface.md) listed it as undefined because it searched the stale checkout.
- **Upcoming API:** Hell2Modding PR #49 "Add native mod menu, native config API" (NikkelM, open since 2026-08-13, +8,098 lines, 11 files, mostly `src/hades2/mod_settings/`). It adds `rom.mod_settings.load "config.lua"` as a drop-in Chalk replacement and a native in-game mod menu built by hooking SGG's Options GUI (new PDB symbols). Zagreus Journey already carries `mod_settings` annotations and migration code but still calls `chalk.auto` today.
- NikkelM has ~20 more unmerged `nikkelm/*` branches on Hell2Modding (map-injection, sjson-injection, tethers, bink fixes…). Zagreus Journey's needs tend to land in Hell2Modding first.

## Zagreus Journey (NikkelM-Zagreus_Journey 1.3.0, ~35.9k downloads)

Dependency tree (besides the five core libs and Hell2Modding): NikkelM-Cosmetics_API, zannc-SharedKeepsakePort → zannc-KeepsakeExtender, zannc-GodsAPI; NikkelM-Hades_OST_for_the_Music_Maker → NikkelM-Music_Maker_API. No package in the tree ships native code. Two (Cosmetics_API, KeepsakeExtender) ship lovely patches.

Size: 1.28 GB, 233 Lua files (~192k lines). Assets: `.pkg`/`.pkg_manifest` (20), `.bik`/`.bik_atlas` (28), FMOD `.bank`/`.fsb`, `thing_bin` (123), `map_text`, SJSON overlays under `plugins_data/Hell2Modding-SJSON/`.

`rom.*` used across the tree:

| Call | Count | Notes |
|---|---|---|
| `rom.path.combine` | 159 | always with `\\` separators |
| `rom.paths.Content` | 85 | |
| `rom.log.*` | 41 | |
| `rom.path.exists` | 18 | |
| `rom.data.get_hash_guid_from_string` | 13 | `sgg::HashGuid::Lookup` |
| `rom.paths.plugins_data` | 10 | |
| `rom.data.load_package_overrides_set` | 8 | |
| `rom.data.register_plugin_file` | 5 | file redirection, see below |
| `rom.data.register_sjson_file` | 5 | |
| `rom.audio.load_bank` | 5 | `sgg::AudioManager::LoadBank` |
| `rom.tethers.add` | 3 | |
| `rom.inputs.enable_vanilla_debug_keybinds` | 2 | |
| `rom.path.get_parent`, `rom.path.copy_file`, `rom.config.config_files`, `rom.paths.config` | 1–4 | |

`_PLUGIN` fields: `guid`, `plugins_data_mod_folder_path`, `sjson_data_path`, `version`. Lua stdlib: `io.open`, `os.clock`, `os.remove`.

### Native symbols under those bindings that are missing by name on Mac

From the first `nm` pass (to be confirmed by the symbol-map ticket):

- `rom.data` file redirection (`data.cpp:501-512`) hooks `sgg::PlatformFile::CreateStream`, `sgg::PlatformFile::CreateStreamWithRetry` and `PlatformOpenFile`: **all three missing.** Present on Mac: `FileStreamRead`, `sgg::PlatformFile::ReadAllBytes`, `FixupDataPaths`, `DirectoryGetFiles`. This is what `register_plugin_file`, package loading from `plugins_data` and SJSON injection rely on, so it's the single biggest risk for Zagreus Journey.
- `rom.tethers` (`tethers.cpp:749`) needs `sgg::Thing::ShiftLocation`: **missing** (`sgg::Obstacle::ShiftLocationWithChildren` exists).
- `rom.audio.load_bank` (`LoadBank`, `fsAppendPathComponent`) and `rom.data.get_hash_guid_from_string` (`HashGuid::Lookup`, `gStringBuffer`): present.

### Hades 1 dependency: broken on Mac today

Zagreus Journey needs Hades 1 installed and copies ~5 GB from it on first launch (`Scripts/Meta/FirstTimeSetup.lua`, `rom.path.copy_file`).

`Scripts/Meta/FileHandling.lua:1-45` (`mod.ConfirmHadesInstallation`) can't succeed on Mac:
- It only accepts a folder containing `x64\Hades.exe` or `Hades.exe`. On Mac, Hades 1 is `steamapps/common/Hades/Game.macOS.app` (x86_64 binary `Contents/MacOS/Game.macOS`, runs under Rosetta).
- Auto-detect starts from `get_parent(get_parent(rom.paths.Content()))`, which on Mac is `Hades II.app/Contents`, and walks up three levels to `common/Hades II`. It never reaches `common/`, where `Hades` lives.
- Setting `hadesGameFolder` doesn't help, because the `.exe` check still fails.

Mac Hades 1 content (`Game.macOS.app/Contents/Resources/Content`) otherwise matches what Zagreus Journey reads (`Content\Game\…`, `Content\Scripts`, `Content\Maps\*.map_text`, `Content\Movies\*.bik` at the root plus `720p/`, `Content\Audio\FMOD\Build\Desktop`, `Content\Subtitles`). Platform-specific files sit under `Content/macOS/` (`Packages`, `Maps/*.thing_bin`, `Fonts`, `EffectsForgeMetal`). Zagreus Journey ships its own `.pkg` and `thing_bin`, so it doesn't seem to read those.

The user's Hades 1 install has Hades 1 mods installed (`Content/Mods`: JowdayDPS, ModUtil, StyxScribe…). Zagreus Journey's README requires removing them first.

### Asset format spot checks

- `.pkg` header: Mac Hades II `20000007 0100…`; Zagreus Journey `20000007 0100…`; Mac Hades 1 `20000007 0100…`. Same container version.
- FMOD banks: both `RIFF…FEV FMT` and both in an `Audio/Desktop` folder.
- Not yet checked: texture compression inside packages, Bink 2 compatibility, `thing_bin`/`map_text` platform differences.

## Jowday mods (The-Black-Lodge)

Active packages: DamageMeter (32.9k downloads), BoonBuddy (20.2k), Perfectoinist (16.6k, depends on BoonBuddy), ItsComplicated, BanManager, Scyllaphonia. Pure Lua (~4.8k lines), no native code, no lovely patches.

- Depend on **`SGG_Modding-ENVY`**, a 10-line deprecated shim that forwards to `LuaENVY-ENVY` (pulled in via ModUtil), not the template's `LuaENVY-ENVY`.
- **ImGui-heavy:** 218 calls to 37 distinct functions across DamageMeter (93), BanManager (68), BoonBuddy (52) and Perfectoinist (5). Includes `Begin/End`, `BeginMenu/EndMenu`, `CollapsingHeader`, `Checkbox`, `SliderInt/Float`, `InputText`, `InputTextMultiline`, `InputInt`, `RadioButton`, `BeginCombo/EndCombo`, `Selectable`, `ColorEdit`, `BeginDisabled/EndDisabled`, `PushStyleColor` with `ImGuiCol.*`, `PushItemWidth`, `SetCursorPosX`, `GetContentRegionAvail`, **`ImGui.Hotkey`** (uses Windows key codes; see [rom-base-portability.md](rom-base-portability.md)).
- `rom.gui.add_imgui`, `rom.gui.add_to_menu_bar`, `rom.inputs.on_key_pressed` / `remove_on_key_pressed` (`inputs.cpp:413-480`, uses `sgg::Debug::RegisterDebugKey`, present on Mac).
- Use `rom.path.combine`, `rom.paths.Content`, `_PLUGIN.guid`, `_PLUGIN.plugins_data_mod_folder_path`. Perfectoinist ships a `.pkg`. One mod probes `mods['NikkelM-Zagreus_Journey']`.

## Existing Mac modding

The SGG-Modding wiki Mac guide (`docs/installing-mods/mac.md`) says Hell2Modding has no native Mac support. The only known route is CrossOver with DXVK, r2modman 3.2.18 and DLL overrides, and it warns that ImGui mods crash and Lua memory corruption shows up at startup. Zagreus Journey's README links that guide for Mac users.
