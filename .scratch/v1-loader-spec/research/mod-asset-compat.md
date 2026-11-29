# Mod asset compatibility: do Windows-built mod assets load in the Mac build?

Gathered 2026-11-28 for [ticket 13](https://github.com/The-Black-Lodge/h2macos/issues/14). Static analysis only: no game was launched and nothing downloaded was executed. Mod packages are the Thunderstore downloads from [priority mods](priority-mods.md), treated as data. The parsing scripts live in the session scratchpad (`pkgscan/pkgscan.py`, `agg.py`, `bik.py`, `fsb.py`) and were run with `python3 -I`.

## Answer in one paragraph

Yes. Every asset type the priority mods ship is in the same format the Mac build already reads for its own content, because **the Mac build ships Windows-built assets**. Its packages carry texture names like `..\Temp\Win\Atlases\Achilles_AchillesGlint00` (all 180 packages), and its text files have CRLF line endings. Mac Hades 1 does the same (`bin\Win\Atlases\…`). Textures are BC7 (plus a few uncompressed BGRA8), the same as the mods. The Mac Bink library accepts both `KB2n` and the older `KB2j`. FMOD banks and FSB5 files are byte-format identical. `thing_bin` is `SGB1` v12 on both. No asset needs converting. Mac Hades II has **no platform folder** like Hades 1's `Content/macOS/`. Its content layout matches Windows, except that shaders sit under `Content/Shaders/Metal/`, and mods don't ship shaders. What remains is loader work (file redirection, paths), not asset work.

## 1. Packages (`.pkg` / `.pkg_manifest`)

Format per SGG-Modding/deppth (the `deppth2` package, commit `6f402628a8`, 2026-09-26): `deppth2/sggpio.py` (4-byte header: compressor byte, two zero bytes, version byte; 32 MiB chunks; `0xBE` end of chunk, `0xFF` end of file), `compression.py` (`0x20` = LZ4 block, `0x40` = LZF), `entries.py` (`0xAD` texture holding an `XNBw` blob, `0xAA` 3D texture, `0xDE` atlas, `0xEE` Bink atlas, `0xCC` include, `0xF0` spine). The XNB inner format codes come from `TextureEntry._get_image` (`entries.py`): 0 = BGRA8, 6 = BC3, 12 = A8, 27 = LA, 28 = BC7.

Scanned every entry. LZ4 was decoded with macOS `libcompression` (`COMPRESSION_LZ4_RAW`):

| Set | Files | Header | 2D textures (`0xAD`) | 3D (`0xAA`) | XNB flags |
|---|---|---|---|---|---|
| Mac Hades II `Packages/1080p` + `720p` `.pkg` | 180 | `20000007` (LZ4, v7) | 3,475 BC7, 2 BGRA8 | 154 BGRA8 | all 0 (no XNB compression) |
| Priority-mod `.pkg` (19 Zagreus Journey, Perfectoinist, SharedKeepsakePort) | 21 | `20000007` | 612 BC7, 1 BGRA8 (Perfectoinist) | none | all 0 |
| Mac Hades II `.pkg_manifest` | 170 | `00000007` (uncompressed, v7) | 2,253 atlases, all atlas v4 | | |
| Priority-mod `.pkg_manifest` | 21 | `00000007` | 613 atlases, all atlas v4 | | |
| Mac Hades 1 `Content/macOS/Packages` (comparison) | 46 | `20000007` | 1,234 BC7, 2 BGRA8 | 59 | |

- Every format the mods use (BC7, BGRA8) is also used by vanilla Mac packages, so the Mac renderer already decodes them. BC formats are supported on all Apple silicon Macs (Metal feature set tables, "BC texture compression formats", https://developer.apple.com/metal/Metal-Feature-Set-Tables.pdf; `MTLDevice.supportsBCTextureCompression`). No ASTC or other Mac-only format appears anywhere.
- Mac vanilla texture names are `..\Temp\Win\Atlases\…`, `..\Temp\Win\720p\Atlases\…` or `GR2\…_Color`. Mod names are `bin\Win\Atlases\…` (Hades-Texture-Packer/deppth convention). The Mac build packs its content with the Windows pipeline.
- The Mac binary only knows `.pkg` / `.pkg_manifest` and the directories `Content/Packages/1080p` and `Content/Packages/720p` (strings in `Contents/MacOS/Hades II`). There is no per-platform package folder.
- Hell2Modding's package validation (`src/lua_extensions/bindings/hades/data.cpp:709-805`) only checks file names and greps the manifest for the mod GUID. It's platform-neutral apart from `MessageBoxA` / `TerminateProcess`.

## 2. Bink 2 (`.bik` / `.bik_atlas`)

Headers (Bink 2 signature, then little-endian u32 fields; size + 8 equals the file size for every mod file):

| Set | Count | Signature | Flags | Audio tracks |
|---|---|---|---|---|
| Mac Hades II `Movies/1080p` + `720p` | 341 | `KB2n` | `0x140010` (339), `0x40010` (2) | 0 |
| Zagreus Journey (shipped) | 24 / 4 | `KB2n` / `KB2j` | `0x140010` / `0x100010` | 0 |
| Mac Hades 1 `Movies` (ZJ copies these at first launch) | 1,346 | `KB2j` | `0x100010` | 0 |

- `Contents/Frameworks/libBink2MacArm64.dylib` (thin arm64). Its open path calls a signature check at `0x26e08` and falls through to "Not a Bink file." (`0x8074`) when the check returns 0. Disassembly (`otool -tvV`) shows the check accepts `BIKf`–`BIKi` and `BIKk` (Bink 1), and `KB2f`, `KB2g`, `KB2h`. For `KB2i`–`KB2n` it looks up a table at `0x2bf14` = `[1,1,1,0,1,1]`, which accepts **i, j, k, m, n** and rejects only `l`. Both signatures the mods use, `KB2j` and `KB2n`, are accepted.
- The only revision restriction in the library is "BinkGPU is only supported for Bink 2.2 and later files". The game imports only CPU-path functions (`BinkOpen`, `BinkDoFrame`, `BinkNextFrame`, `BinkRegisterFrameBuffers`, `BinkGetFrameBuffersInfo`, `BinkGoto`, `BinkGetKeyFrame`, `BinkSetIOSize`, `BinkClose`, `BinkGetError`; `nm -u`), so it doesn't apply.
- `.bik_atlas` is a raw BinkAtlas record (deppth2 `BinkAtlasEntry` layout without the size prefix): BE version `3`, length-prefixed name, width, height, original size, float scale. All 342 Mac Hades II atlases, all 28 Zagreus Journey atlases and Mac Hades 1's `BoonGet.bik_atlas` are version 3.

## 3. Maps (`thing_bin` / `map_text`)

- Mac Hades II keeps them where Windows does: `Content/Maps/*.map_text` (287) and `Content/Maps/bin/*.thing_bin` (311). The binary's resource-directory strings list `Content/Maps` and `Content/Maps/bin`. There is no `macOS/Maps`.
- `thing_bin`: all 311 Mac files and all 123 Zagreus Journey files start `53 47 42 31 0c 00 00 00` (`SGB1`, version 12). Mac Hades 1's `Content/macOS/Maps/*.thing_bin` is a different, older format with no `SGB1` magic. Zagreus Journey ships its own `SGB1` converts and never reads Hades 1's `thing_bin` (it only copies `.map_text` from Hades 1: `Scripts/Meta/FirstTimeSetup.lua:633-645`).
- `map_text` is JSON on all three (Mac H2, the mod, Mac H1 `Content/Maps`), the same as on Windows.
- Hell2Modding's extension → content-folder table (`src/sjson_overlay.cpp:38-47`: `Maps`, `Maps/bin`, `Movies/1080p`, `Audio/Desktop/VO`, `Packages/1080p`) matches the Mac layout as-is.

## 4. Audio (FMOD `.bank`, `.fsb`)

- Bank `FMT ` chunk versions: Mac Hades II (45 banks) and the priority-mod banks (9) are all `142/140`. Mac Hades 1 `Content/Audio/FMOD/Build/Desktop` banks (copied by Zagreus Journey, `FirstTimeSetup.lua:651`) are `134/132`, the same older banks Zagreus Journey already feeds the Hades II runtime on Windows. FMOD's "Desktop" bank platform covers Windows, Mac and Linux alike.
- Embedded and loose FSB5: all are version 1, codec 15 = Vorbis. That covers 126 in Mac H2 banks and `VO/*.fsb`, 39 in the mod banks and VO, and 10 in Mac H1 banks. Vorbis is decoded in software by FMOD on every platform.
- Mac runtime: `libfmod.dylib` is universal (x86_64 + arm64). `System::getVersion` returns `0x00020233`, i.e. FMOD 2.02.33.

## 5. Platform folders and other cross-platform details

The Mac binary's Forge resource-directory table (strings, in order): `Content/Shaders/Metal/src/`, `Content/Shaders/Metal/bin/`, `Content/Audio/Desktop`, `Content/Game`, `…/Text`, `…/Animations`, `…/Animations/Model`, `Content/GR2/_Optimized`, `Content/GR2`, `Content/Game/{Weapons,Units,Projectiles,Obstacles}`, `Content/Scripts`, `Content/Maps`, `Content/Maps/bin`, `Content/Subtitles`, `Content/Fonts/bin`, `Content/Movies/{1080p,720p}`, `Content/Packages/{1080p,720p}`, with the root `Hades II.app/Contents/Resources/`.

- Only the shader directories are platform-specific. None of the priority mods ship shaders, fonts or `.gpk` models.
- Text: Mac vanilla `.sjson` (3,032), `.map_text` (287), `VO/*.txt` (82) and `Scripts/*.lua` (479) are **all CRLF**, which are Windows-authored files. The mod copies are LF and already load on Windows, so the parsers accept both.
- 720p selection: the Mac binary switches to 720p packages on `UseLowResAssets`, low resolution, or "totalRam < N mb" (strings near `Content/Packages/720p`). Mods that only ship 1080p rely on Hell2Modding's fallback in `src/hades2/plugin_file_registry.hpp:19-31`. That logic is the same on Mac, but low-RAM Macs may reach the 720p path more often.
- Case: APFS is case-insensitive by default. Zagreus Journey's file names and references are case-consistent (e.g. `Modsnikkelmhadesbiomespersephone.fsb` in `RequiredFileData.lua:30`), so a case-sensitive volume shouldn't break it either, though that wasn't exhaustively checked.

## Conversion

None needed. Every shipped asset type and every asset Zagreus Journey copies from Mac Hades 1 at first launch (`.bik` `KB2j`, `.bik_atlas` v3, `.map_text` JSON, Desktop `.bank` v134, subtitle `.csv`, `.sjson`) is accepted by the Mac build's own readers. If a future mod ever ships a `KB2l` Bink (rejected by the Mac library), RAD's Bink 2 tools could re-encode it.

## Not covered here (belongs to other tickets)

- Getting the engine to *open* mod files from `plugins_data` (`register_plugin_file`, `LoadPackages` with absolute paths, `.bik_atlas` enumeration via `fsGetFilesWithExtension`). These depend on Hell2Modding's hooks of `sgg::PlatformFile::CreateStream*` / `PlatformOpenFile`, which are missing by name on Mac ([priority mods](priority-mods.md)). On Mac, `fsGetFilesWithExtension(ResourceDirectory, …)` is present as a local symbol (`0x100200e6c`).
- Backslash paths built by mods (`rom.path.combine` with `\\`) and the Hades 1 install detection on Mac.

## Sources

- SGG-Modding/deppth @ `6f402628a8`: `deppth2/sggpio.py`, `compression.py`, `entries.py`, `utils.py`.
- Hell2Modding @ `a800697` (read-only): `src/lua_extensions/bindings/hades/data.cpp`, `src/sjson_overlay.cpp`, `src/hades2/plugin_file_registry.hpp`, `src/main.cpp:2016-2030`.
- Mac Hades II build 143476: `Contents/MacOS/Hades II` (strings, `nm`), `Contents/Frameworks/libBink2MacArm64.dylib` (`otool -tvV`, `xxd`), `Contents/Frameworks/libfmod.dylib`, `Contents/Resources/Content/**`.
- Mac Hades 1: `Game.macOS.app/Contents/Resources/Content/**`.
- NikkelM-Zagreus_Journey 1.3.0: `plugins/Scripts/Meta/FirstTimeSetup.lua`, `RequiredFileData.lua`, `plugins_data/Content/**`. Jowday-Perfectoinist and zannc-SharedKeepsakePort `plugins_data/*.pkg`.
- Apple, Metal Feature Set Tables (BC texture compression on Apple silicon).
