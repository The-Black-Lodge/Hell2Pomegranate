# Mac symbol map: every game symbol Hell2Modding looks up

Gathered 2026-11-28 for [ticket 03](https://github.com/The-Black-Lodge/h2macos/issues/4). Static analysis only. Nothing was launched, built or modified.

## Sources

- Hell2Modding at `a800697`, read only. Paths below are relative to `~/repos/Hell2Modding/src/`. The symbol list is the union of every `hades2_symbol_to_address["…"]` key in `src/`, the five array names passed to `array_extender` (`main.cpp:2814-2845`), and the 131-entry Microsoft Store address list (`hades2/microsoft_store_symbols.hpp:14`). That gives 133 names.
- ReturnOfModdingBase: fresh clone of upstream `master` @ `693360501a`. **It looks up no game symbols.** Its only `sgg::` reference is in `src/main.cpp.test`, which is not compiled. Its pattern scanner (`memory/`) is generic.
- Game: `Hades II.app/Contents/MacOS/Hades II`, Steam build 143476, arm64. Tools: `nm`, `nm | c++filt`, `otool -l`, Xcode `llvm-objdump --macho -d`, `strings`, `xxd`. Addresses are unslid VM addresses. File offset = VM address − `0x100000000`. They will move between builds.
- Cross-references come from an ADRP+ADD/LDR/STR and BL/B scan over the full disassembly (scripts in the session scratchpad, not kept).

## Answer in brief

- **101 of 133 names resolve straight from the Mach-O symbol table** (`LC_SYMTAB`, mostly local `t`/`b` symbols). Two of those need matching on the demangled name rather than an exact string: `sgg::registerField<bool>` (demangles with a `bool ` return-type prefix) and `sgg::Localization::TraditionalChinese` (the symbol carries a `.0` suffix).
- **32 don't resolve by name.** 12 are inlined, 7 renamed or replaced, 6 compiled out or Windows-only, 1 absent with substitutes already chosen, and 6 non-priority extras not chased down. None of them needs an x86-style byte-signature scan. Each priority one has a symbol-based replacement (below).
- **Every priority mod path can be done from symbols:**
  - `rom.data` file redirection → hook `FileStreamOpen` (The Forge's `PlatformOpenFile`, 0x10005a1d8), `FileStreamRead` (0x10005a408) and `fsAppendPathComponent` (0x10005a93c). `CreateStream` and `CreateStreamWithRetry` are inlined, but every caller funnels into `FileStreamOpen`.
  - `rom.tethers` → `Thing::ShiftLocation` is inlined as `thing->vtbl[16](thing, Thing::GetLocation(thing) + delta)`, where slot 16 is `SetLocation(Vector2)`. h2macos implements that itself.
  - `rom.audio`, `get_hash_guid_from_string`, `rom.inputs` → all symbols are present, but three have a different signature or ABI on arm64 (`HashGuid::Lookup`, `AudioManager::LoadBank`, `Debug::RegisterDebugKey`). The bindings need Mac call shims, not new lookups.
- **Static arrays:** the complete arm64 site list is **15 ADRP+ADD pairs in 5 functions**. No data word anywhere holds an array address, but **`sgg::HashGuid::gStringBuffer` is a pointer to `sBuffer`**, and 295 inlined readers go through it. Since Hell2Modding already replaces `StringIntern` and `Lookup` wholesale, the Mac port needs almost no code patching here (see section 5).
- Symbol lookup must be **by demangled name with a fallback to the mangled name**, preferring the `t`/`T` (code) hit. Several names have extra hits: function-local statics (`Log::Write`, `DoDraw`), overloads (`RegisterDebugKey`), lambdas (`InitLua`) and ctor/dtor variants.


## 1. Full table

Status key: **found** = present by name in `LC_SYMTAB`; **inlined** = no symbol, body folded into callers; **renamed/replaced** = same job under another name; **compiled out** = the feature exists only on Windows builds; **missing (not investigated)** = non-priority extra, cause not established.

| Hell2Modding name | Used by | Citation (`src/`) | Mac status | Mac address / name | Notes |
|---|---|---|---|---|---|
| `FileStreamRead` | rom.data | `lua_extensions/bindings/hades/data.cpp:512` | found | 0x10005a408 `__ZL14FileStreamReadP10FileStreamPvm` |  |
| `LZ4_decompress_safe` | rom.gpk | `lua_extensions/bindings/hades/gpk.cpp:24` | found | 0x100059798 `_LZ4_decompress_safe` | exported |
| `Log::Write` | logging/crash | `hades2/hooks.hpp:19` | found | 0x10034f008 `__ZN3Log5WriteEjPKciS1_z` | second hit is the static `logLevelPrefixes`; take the `t` symbol |
| `ParseLuaErrorMessageAndAssert` | core (main.cpp) | `main.cpp:3152` | found | 0x10034fbcc `__ZL29ParseLuaErrorMessageAndAssertP9lua_StatePKcm` |  |
| `PlatformOpenFile` | rom.data | `lua_extensions/bindings/hades/data.cpp:509` | renamed, ABI differs | 0x10005a1d8 `__ZL14FileStreamOpenP11IFileSystem17ResourceDirectoryPKc8FileModeP10FileStream` | see file-redirection section |
| `XXH_INLINE_XXH3_64bits` | core (main.cpp) | `main.cpp:2851` | inlined | use `sgg::Hash(const char*, size_t)` 0x1002affb0 `__ZN3sggL4HashEPKcm` | `sgg::Hash` tail-calls the XXH3 helpers; or link xxHash |
| `addTexture` | Bink | `hades2/bink_rendering/bink_rendering.cpp:128` | renamed | `add_texture(Renderer*, const TextureDesc*, Texture**, bool)` 0x1002fc1b0 | Bink rendering extra, Windows-only renderer path |
| `backtrace::initializeCrashpad` | core (main.cpp) | `main.cpp:2887` | Windows-only | `+[Backtrace init]` 0x1002e9690 is the nearest equivalent |  |
| `fsAppendPathComponent` | rom.data | `lua_extensions/bindings/hades/audio.cpp:118`, `lua_extensions/bindings/hades/data.cpp:516` | found | 0x10005a93c `_fsAppendPathComponent` |  |
| `fsGetFilesWithExtension` | core (main.cpp) | `main.cpp:3140` | found | 0x100200e6c `__Z23fsGetFilesWithExtension17ResourceDirectoryPKcS1_RN5eastl6vectorINS2_12basic_stringIcNS2_15allocator_forgeEEES5_EE` |  |
| `fsGetResourceDirectory` | core (main.cpp) | `main.cpp:2023` | inlined | read `gResourceDirectories` 0x1004a9ec8: entry = base + rd×0x210, path at +0x8 | local `b` symbol |
| `index2addr` | Lua bootstrap | `hades2/hades_lua.hpp:99` | found | 0x100014304 `__ZL10index2addrP9lua_Statei` |  |
| `initRenderer` | core (main.cpp) | `main.cpp:2881` | found | 0x1002fca14 `__Z12initRendererPKcPK12RendererDescPP8Renderer` |  |
| `l_malloc` | core (main.cpp) | `main.cpp:2934` | found | 0x10035073c `__ZL8l_mallocPvS_mm` |  |
| `luaH_free` | core (main.cpp) | `main.cpp:1079` | found | 0x10001339c `__Z9luaH_freeP9lua_StateP5Table` | exported |
| `luaH_getn` | core (main.cpp) | `main.cpp:1111` | found | 0x100013afc `__Z9luaH_getnP5Table` | exported |
| `luaH_new` | Lua bootstrap | `hades2/hades_lua.hpp:101`, `main.cpp:1117` | found | 0x10001335c `__Z8luaH_newP9lua_State` | exported |
| `luaH_newkey` | core (main.cpp) | `main.cpp:1061` | found | 0x100013410 `__Z11luaH_newkeyP9lua_StateP5TablePK10lua_TValue` | exported |
| `luaH_resize` | core (main.cpp) | `main.cpp:1067` | found | 0x100012f90 `__Z11luaH_resizeP9lua_StateP5Tableii` | exported |
| `luaH_resizearray` | core (main.cpp) | `main.cpp:1123` | found | 0x100013330 `__Z16luaH_resizearrayP9lua_StateP5Tablei` | exported |
| `luaH_setint` | core (main.cpp) | `main.cpp:1055` | found | 0x100013248 `__Z11luaH_setintP9lua_StateP5TableiP10lua_TValue` | exported |
| `luaL_loadbufferx` | core (main.cpp) | `main.cpp:2928` | found | 0x10002c478 `_luaL_loadbufferx` | exported |
| `luaL_loadfilex` | Lua loader | `lua_extensions/lua_manager_extension.cpp:391` | found | 0x10002c0dc `_luaL_loadfilex` | exported |
| `luaL_ref` | core (main.cpp) | `main.cpp:1043` | found | 0x10002bfa0 `_luaL_ref` | exported |
| `luaM_realloc_` | core (main.cpp) | `main.cpp:1073` | found | 0x10001dd00 `__Z13luaM_realloc_P9lua_StatePvmm` | exported |
| `luaV_execute` | core (main.cpp) | `main.cpp:968` | found | 0x100020f08 `__Z12luaV_executeP9lua_State` | exported |
| `lua_callk` | core (main.cpp) | `main.cpp:975` | found | 0x100015534 `_lua_callk` | exported |
| `lua_checkstack` | core (main.cpp) | `main.cpp:981` | found | 0x1000140dc `_lua_checkstack` | exported |
| `lua_createtable` | core (main.cpp) | `main.cpp:987` | found | 0x100014fe0 `_lua_createtable` | exported |
| `lua_error` | core (main.cpp) | `main.cpp:993` | found | 0x100015958 `_lua_error` | exported |
| `lua_gc` | core (main.cpp) | `main.cpp:999` | found | 0x100015800 `_lua_gc` | exported |
| `lua_getfield` | core (main.cpp) | `main.cpp:1005` | found | 0x100014ee4 `_lua_getfield` | exported |
| `lua_getmetatable` | core (main.cpp) | `main.cpp:1011` | found | 0x100015078 `_lua_getmetatable` | exported |
| `lua_gettable` | core (main.cpp) | `main.cpp:1017` | found | 0x100014eb0 `_lua_gettable` | exported |
| `lua_insert` | core (main.cpp) | `main.cpp:1023` | found | 0x10001439c `_lua_insert` | exported |
| `lua_load` | core (main.cpp) | `main.cpp:1037` | found | 0x1000156ec `_lua_load` | exported |
| `lua_pcallk` | Lua bootstrap | `hades2/hades_lua.hpp:231`, `main.cpp:1031` | found | 0x1000155b4 `_lua_pcallk` | exported |
| `lua_rawseti` | core (main.cpp) | `main.cpp:1049` | found | 0x100015324 `_lua_rawseti` | exported |
| `sgg::Animation::SetColor` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:270` | found | 0x100357850 `__ZN3sgg9Animation8SetColorENS_5ColorENS_8HashGuidEbb` |  |
| `sgg::Animation::SetRadius` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:271` | found | 0x10035d6e4 `__ZN3sgg9Animation9SetRadiusEf` |  |
| `sgg::AnimationManager::MANAGERS` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:268` | found | 0x1064b8700 `__ZN3sgg16AnimationManager8MANAGERSE` |  |
| `sgg::App::Initialize` | core (main.cpp) | `main.cpp:3082` | found | 0x1003166fc `__ZN3sgg3App10InitializeEv` |  |
| `sgg::AudioManager::LoadBank` | rom.audio | `lua_extensions/bindings/hades/audio.cpp:113` | found, ABI differs | 0x1001087f4 | static; `eastl::string_view` passed by value in `x0,x1`, `PackageGroup` in `w2`. Windows binding passes `string_view*` (`audio.cpp:116`) |
| `sgg::AudioManager::LoadVoiceBank` | rom.audio | `lua_extensions/bindings/hades/audio.cpp:19` | found | 0x1001096d8 `__ZN3sgg12AudioManager13LoadVoiceBankEPKcNS_12PackageGroupE` |  |
| `sgg::BacktraceHandleException` | logging/crash | `hades2/hooks.hpp:21` | Windows-only | — | Mac crash reporting is Backtrace.framework (`+[Backtrace init]` 0x1002e9690); the game installs no signal handlers itself |
| `sgg::ConfigOptions::AudioMemoryPoolSize` | core (main.cpp) | `main.cpp:1558` | found | 0x10601fc80 `__ZN3sgg13ConfigOptions19AudioMemoryPoolSizeE` |  |
| `sgg::ConfigOptions::AudioMemoryPoolVoiceSize` | core (main.cpp) | `main.cpp:1553` | found | 0x10601fc84 `__ZN3sgg13ConfigOptions24AudioMemoryPoolVoiceSizeE` |  |
| `sgg::ConfigOptions::DrawExtents` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:321` | found | 0x1064b8638 `__ZN3sgg13ConfigOptions11DrawExtentsE` |  |
| `sgg::ConfigOptions::DrawExtentsForPassable` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:320` | found | 0x10601ff47 `__ZN3sgg13ConfigOptions22DrawExtentsForPassableE` |  |
| `sgg::ConfigOptions::LuaMemoryPoolSize` | core (main.cpp) | `main.cpp:1568` | found | 0x1062ab670 `__ZN3sgg13ConfigOptions17LuaMemoryPoolSizeE` |  |
| `sgg::ConfigOptions::VSync` | ImGui | `gui/gui.cpp:69` | found | 0x10601fce3 `__ZN3sgg13ConfigOptions5VSyncE` |  |
| `sgg::Debug::RegisterDebugKey` | rom.inputs | `lua_extensions/bindings/hades/inputs.cpp:485` | found, signature differs | 0x1002b8a40 (the `eastl::function` overload) | Mac params: `(KeyModifier, KeyboardButtonId, eastl::function<void()>, const string&, DebugAction::Source, hash_map&, bool, bool, bool, bool)`; Windows call passes `(…, string*, void*, void*, bool, string*, string*, bool)` (`inputs.cpp:447`). Needs a Mac call shim. 2nd overload 0x1002b82dc takes a `DebugAction` |
| `sgg::DetectFreezeThread` | core (main.cpp) | `main.cpp:3116` | compiled out | — | `DetectThreadFreezeTimeout` is registered but never read |
| `sgg::DrawManager::DoDraw` | Bink | `hades2/bink_rendering/bink_rendering.cpp:108` | found | 0x1001f0ee0 | other 15 hits are function-local statics |
| `sgg::DrawManager::DoDraw3D` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:849` | inlined | into `sgg::RenderCommands::Run()` | only its function-local statics survive (0x10444cdc8…) |
| `sgg::DrawManager::DoDraw3DThumbnail` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:867` | inlined | into `sgg::RenderCommands::Run()` | statics only (0x10444cd98…) |
| `sgg::DrawManager::DoDrawShadow3D` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:858` | inlined | into `sgg::RenderCommands::Run()` | statics only (0x10444cd38…) |
| `sgg::DrawManager::DrawEllipse` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:176`, `lua_extensions/bindings/hades/extent.cpp:225` | found | 0x1001efa54 `__ZN3sgg11DrawManager11DrawEllipseEN10Vectormath7Vector2EffffNS_5ColorEb` |  |
| `sgg::DrawManager::DrawLine` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:155`, `lua_extensions/bindings/hades/extent.cpp:167` | missing (not investigated) | — | `extent.cpp` debug overlay; `DrawArc`/`DrawCircle`/`DrawEllipse` exist |
| `sgg::ForgeRenderer::PrintErrorMessageAndAssert` | logging/crash | `hades2/hooks.hpp:29` | Windows-only (likely) | — | D3D error path; no symbol or string on Mac |
| `sgg::GUIComponent::GetLocation` | tolk | `lua_extensions/bindings/tolk/tolk.cpp:85` | found | 0x1002cde64 `__ZN3sgg12GUIComponent11GetLocationEv` |  |
| `sgg::GUIComponentButton::OnSelected` | core (main.cpp) | `main.cpp:3031` | found | 0x10034aee0 `__ZN3sgg18GUIComponentButton10OnSelectedEPNS_12GUIComponentE` |  |
| `sgg::GUIComponentTextBox::CanEndLine` | core (main.cpp) | `main.cpp:2998` | replaced | as CanStartLine |  |
| `sgg::GUIComponentTextBox::CanStartLine` | core (main.cpp) | `main.cpp:2982` | replaced | `GUIComponentTextBox::CheckPunctuationAtLineBoundary(const char*, const char*)` 0x1001b0514 plus code inlined into `Parse` | zh-TW line-break fix; Hell2Modding already falls back to x86 scans here |
| `sgg::GUIComponentTextBox::GetCurrentLineSpacing` | core (main.cpp) | `main.cpp:3016` | found | 0x1001aaebc `__ZN3sgg19GUIComponentTextBox21GetCurrentLineSpacingERNS0_4LineE` |  |
| `sgg::GUIComponentTextBox::Update` | core (main.cpp) | `main.cpp:2953` | found | 0x1001a956c `__ZN3sgg19GUIComponentTextBox6UpdateEf` |  |
| `sgg::GUIComponentTextBox::~GUIComponentTextBox` | core (main.cpp) | `main.cpp:2965` | found | D2 0x1001aa1c8 (D1 0x1001aa1b0, D0 0x1001aa1b4) | D1 is a single 4-byte instruction, too short to detour; hook D2 |
| `sgg::GameAssetManager::GetTexture` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:610` | missing (not investigated) | — | `draw.cpp` extra |
| `sgg::GameAssetManager::LoadPackage` | rom.data | `lua_extensions/bindings/hades/data.cpp:529` | found | 0x1001629f4 `__ZN3sgg16GameAssetManager11LoadPackageENS_8HashGuidENS_12PackageGroupE` |  |
| `sgg::GameDataManager::ReadAllAnimationData` | core (main.cpp) | `main.cpp:3042` | inlined | into `GameDataManager::ReadGameData()` (2 calls to `AnimationData::Read` 0x1001db788) and `App::Initialize()` | reload-crash guard |
| `sgg::GameDataManager::ReadGameData` | rom.data | `lua_extensions/bindings/hades/data.cpp:458` | found | 0x100196a4c `__ZN3sgg15GameDataManager12ReadGameDataEv` |  |
| `sgg::Granny3D::LoadAllModelAndAnimationData` | core (main.cpp) | `main.cpp:3053` | inlined | into `App::Initialize()` (calls `Granny3D::LoadModelData` 0x1001524a0) | reload-crash guard |
| `sgg::Granny3D::mModelData` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:146` | found | 0x10444cf40 `__ZN3sgg8Granny3D10mModelDataE` |  |
| `sgg::HashGuid::InitializeStringIntern` | core (main.cpp) | `main.cpp:2852` | inlined | into `StringIntern` (0x1002afc0c–0x1002afcd0) and `sgg::App::App()` (0x10030b544) | reimplement (see the static-arrays section) |
| `sgg::HashGuid::Lookup` | rom.data | `lua_extensions/bindings/hades/data.cpp:62`, `lua_extensions/bindings/hades/draw.cpp:493` | found, ABI differs | 0x1002b0b5c `__ZN3sgg8HashGuid6LookupEPKcm` | static; returns `HashGuid` in `w0`, takes `(const char*, size_t)`. Windows binding uses MSVC hidden return pointer `(HashGuid*, const char*, size_t)` (`data.cpp:62`) |
| `sgg::HashGuid::StringIntern` | core (main.cpp) | `main.cpp:2863` | found | 0x1002afbb8 `__ZN3sgg8HashGuid12StringInternEPKcm` |  |
| `sgg::HashGuid::gStringBuffer` | rom.data | `lua_extensions/bindings/hades/data.cpp:50` | found | 0x1064b8630 | a pointer, set to `&sBuffer` at 0x1002afc50 and 0x10030b594 |
| `sgg::IrisMainApp::Exit` | core (main.cpp) | `main.cpp:3067` | renamed | `sgg::IrisApp::Exit()` 0x1000bcbbc |  |
| `sgg::IsContentFolderModified` | core (main.cpp) | `main.cpp:2949` | compiled out | — | `AutoHotLoad`/`HotLoadScripts` options are registered but no code reads them, and there are no stat/FSEvents imports |
| `sgg::LaunchBugReporter` | core (main.cpp) | `main.cpp:3128` | replaced by ObjC | `-[AppDelegate launchBugReporter]` 0x100237eb0 | swizzle or hook the IMP |
| `sgg::Localization::Lang` | core (main.cpp) | `main.cpp:2975` | found | 0x10602b460 `__ZN3sgg12Localization4LangE` |  |
| `sgg::Localization::TraditionalChinese` | core (main.cpp) | `main.cpp:2976` | found (suffixed) | 0x101ce9740 `__ZN3sgg12Localization18TraditionalChineseE.0` | name has a `.0` suffix (split global); exact-name lookup fails |
| `sgg::LuaTableExtensions::Float` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:325` | found | 0x1002b6240 `__ZN3sgg18LuaTableExtensions5FloatERK8LuaTable10LuaHashKeyf` |  |
| `sgg::MainMenuScreen::MainMenuScreen` | Lua bootstrap | `hades2/hades_lua.hpp:235` | found | 0x10018f27c `__ZN3sgg14MainMenuScreenC2EPNS_13ScreenManagerERKN5eastl12basic_stringIcNS3_15allocator_forgeEEE` |  |
| `sgg::MoveAI::CalcGoalLocation` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:174` | missing (not investigated) | — | `extent.cpp` debug overlay; `MoveAI` keeps only stubs |
| `sgg::Obstacle::IsObscuring` | core (main.cpp) | `main.cpp:3186` | found | 0x10023d270 `__ZN3sgg8Obstacle11IsObscuringEPNS_5ThingE` |  |
| `sgg::OutlineSystem::FastRemove` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:330` | missing (likely inlined) | — | sprite-outline extra; `OutlineSystem::Add` 0x1001897dc and `DrawOutline` 0x100189c50 exist |
| `sgg::PhysicsSystem::OfInterest` | rom.tethers | `lua_extensions/bindings/hades/tethers.cpp:772` | found | 0x10021a36c `__ZN3sgg13PhysicsSystem10OfInterestEPNS_5ThingE` |  |
| `sgg::PhysicsSystem::UpdateThing` | rom.tethers | `lua_extensions/bindings/hades/tethers.cpp:785` | found | 0x10021a3cc `__ZN3sgg13PhysicsSystem11UpdateThingEPNS_5ThingEf` |  |
| `sgg::PlatformAnalytics::Start` | core (main.cpp) | `main.cpp:3111` | compiled out | — | `UseAnalytics` is only registered and shown in settings |
| `sgg::PlatformFile::CreateStream` | rom.data | `lua_extensions/bindings/hades/data.cpp:505` | inlined | into callers of `gResourceDirectories[rd].pIO->Open` | see file-redirection section |
| `sgg::PlatformFile::CreateStreamWithRetry` | rom.data | `lua_extensions/bindings/hades/data.cpp:501` | inlined | e.g. `PlatformFile::ReadAllBytes` 0x10032b120, `AudioManager::LoadVoiceBank` | see file-redirection section |
| `sgg::Player::HandleInput` | core (main.cpp) | `main.cpp:3071` | renamed | `sgg::PlayerUnitInput::HandleInput(float, InputHandler*)` 0x10006f004 | argument order differs. The x86 byte patch next to it (`main.cpp:1500`) does not carry over |
| `sgg::Projectile::DrawExtents` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:189` | found | 0x100202a18 `__ZN3sgg10Projectile11DrawExtentsEv` |  |
| `sgg::Projectile::UpdateDetonation` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:352` | found | 0x10020db08 `__ZN3sgg10Projectile16UpdateDetonationEf` |  |
| `sgg::ScriptAction::AddOutline` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:322` | found | 0x100282da4 `__ZN3sgg12ScriptAction10AddOutlineERNS_10ScriptArgsE` |  |
| `sgg::ScriptAction::RemoveOutline` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:323` | found | 0x1002830d4 `__ZN3sgg12ScriptAction13RemoveOutlineERNS_10ScriptArgsE` |  |
| `sgg::ScriptArgs::Bool` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:326` | found | 0x100188ed4 `__ZNK3sgg10ScriptArgs4BoolEPKcb` |  |
| `sgg::ScriptArgs::GetColor` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:324` | found | 0x100188d74 `__ZNK3sgg10ScriptArgs8GetColorEv` |  |
| `sgg::ScriptArgs::Ids` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:327` | missing (likely inlined) | — | sprite-outline extra; `ScriptArgs::Names()` exists |
| `sgg::ScriptManager::InitLua` | core (main.cpp) | `main.cpp:3080` | found | 0x10033f1e0 | other hits are its lambdas |
| `sgg::ScriptManager::Load` | Lua bootstrap | `hades2/hades_lua.hpp:233` | found | 0x1003459e4 `__ZN3sgg13ScriptManager4LoadEPKc` |  |
| `sgg::ScriptManager::LuaInterface` | Lua bootstrap | `hades2/hades_lua.hpp:180` | found | 0x10602b648 `__ZN3sgg13ScriptManager12LuaInterfaceE` |  |
| `sgg::ScriptManager::Update` | ImGui | `gui/renderer.cpp:696` | absent | `sgg::App::Update(float)` 0x100320428 / `sgg::IrisApp::Update(float)` 0x1000bd928 / `-[GameController draw]` 0x1000a2e0c | already settled by the ImGui ticket |
| `sgg::Thing::AddComponent` | rom.tethers | `lua_extensions/bindings/hades/tethers.cpp:760` | found | 0x1002c54d8 `__ZN3sgg5Thing12AddComponentEPNS_14ThingComponentE` |  |
| `sgg::Thing::DrawExtents` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:200` | found | 0x1002bfc3c `__ZN3sgg5Thing11DrawExtentsEv` |  |
| `sgg::Thing::DrawOutline` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:332` | missing | `OutlineSystem::DrawOutline(IRenderComponent*)` 0x100189c50 / `Animation::DrawOutline` 0x1003575e8 | sprite-outline extra |
| `sgg::Thing::GetLocation` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:166`, `lua_extensions/bindings/hades/extent.cpp:254` | found | 0x1002c53ac `__ZNK3sgg5Thing11GetLocationEv` |  |
| `sgg::Thing::HasModelAnimation` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:329` | found | 0x1002bfc10 `__ZNK3sgg5Thing17HasModelAnimationEv` |  |
| `sgg::Thing::ShiftLocation` | rom.tethers | `lua_extensions/bindings/hades/tethers.cpp:749` | inlined | `vtbl[16](thing, GetLocation(thing)+delta)` | see ShiftLocation section |
| `sgg::Thing::SubmitDraw` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:349` | found | 0x1002bfb40 `__ZN3sgg5Thing10SubmitDrawEf` |  |
| `sgg::Thing::ToString` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:278` | found | 0x1002c3300 `__ZN3sgg5Thing8ToStringEv` |  |
| `sgg::Unit::ApplyShift` | rom.tethers | `lua_extensions/bindings/hades/tethers.cpp:797` | found | 0x100365c20 `__ZN3sgg4Unit10ApplyShiftEN10Vectormath7Vector2ES2_b` |  |
| `sgg::Unit::DrawExtents` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:193` | found | 0x100300e44 `__ZN3sgg4Unit11DrawExtentsEv` |  |
| `sgg::Unit::Stop` | extent overlay | `lua_extensions/bindings/hades/extent.cpp:377` | found | 0x100364e74 `__ZN3sgg4Unit4StopEbb` |  |
| `sgg::WorkerManager::ExecuteCmd` | core (main.cpp) | `main.cpp:2936` | inlined | into `memberTaskFunc<WorkerManager,&ExecuteCmd>` 0x1002e4e8c | only referenced from commented-out code (`main.cpp:2936`) |
| `sgg::World::GetActiveThing` | rom.tethers | `hades2/sprite_outline/sprite_outline.cpp:328`, `lua_extensions/bindings/hades/tethers.cpp:738` | found | 0x100258b70 `__ZN3sgg5World14GetActiveThingEi` |  |
| `sgg::World::OnDisposed` | sprite outline | `hades2/sprite_outline/sprite_outline.cpp:331` | found | 0x10025323c `__ZN3sgg5World10OnDisposedEPNS_16IRenderComponentE` |  |
| `sgg::World::Reset` | rom.tethers | `lua_extensions/bindings/hades/tethers.cpp:809` | found | 0x100251228 `__ZN3sgg5World5ResetEb` |  |
| `sgg::gShaderEffects` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:555` | found | 0x1004c7ad0 `__ZN3sgg14gShaderEffectsE` |  |
| `sgg::gStaticDrawBuffers` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:552` | found | 0x1004e69c0 `__ZN3sgg18gStaticDrawBuffersE` |  |
| `sgg::gStaticIndexBufferOffset` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:554` | found | 0x1004e69e0 `__ZN3sgg24gStaticIndexBufferOffsetE` |  |
| `sgg::gStaticIndexBuffers` | rom.draw (3D) | `lua_extensions/bindings/hades/draw.cpp:553` | found | 0x1004e69d8 `__ZN3sgg19gStaticIndexBuffersE` |  |
| `sgg::registerField<bool>` | core (main.cpp) | `main.cpp:3076` | found (needs demangled-name match) | 0x1002e0ffc `__ZN3sgg13registerFieldIbEET_PKcPS1_jS1_ff` | Mac takes two extra `float`s: `(const char*, bool*, unsigned, bool, float, float)` |
| `sgg::sBuffer` | core (main.cpp) | `main.cpp:2814` | found | 0x10541f2a0 `__ZN3sggL7sBufferE` |  |
| `sgg::sBufferLen` | core (main.cpp) | `main.cpp:2853` | found | 0x10601f2a0 `__ZN3sggL10sBufferLenE` |  |
| `sgg::sHashes` | core (main.cpp) | `main.cpp:2817 (commented out)` | found | 0x10521f2a0 `__ZN3sggL7sHashesE` |  |
| `sgg::sIndices` | core (main.cpp) | `main.cpp:356` | found | 0x10511f29c `__ZN3sggL8sIndicesE` |  |
| `sgg::sInitialized` | core (main.cpp) | `main.cpp:2850` | found | 0x10511f298 `__ZN3sggL12sInitializedE` |  |
| `sgg::sItemCount` | core (main.cpp) | `main.cpp:2854` | found | 0x10601f2a4 `__ZN3sggL10sItemCountE` |  |
| `sgg::sStringsBuffer` | core (main.cpp) | `main.cpp:2843` | found | 0x103d4bd68 `__ZN3sggL14sStringsBufferE` |  |
| `sgg::sTempStringsBuffer` | core (main.cpp) | `main.cpp:2845` | found | 0x103d0bd68 `__ZN3sggL18sTempStringsBufferE` |  |
| `sgg::world` | rom.tethers | `hades2/sprite_outline/sprite_outline.cpp:333`, `lua_extensions/bindings/hades/tethers.cpp:727` | found | 0x10511eaa8 `__ZN3sggL5worldE` |  |

Lua C API symbols marked `exported` are in the export trie (`T`). `luaH_*`, `luaM_realloc_` and `luaV_execute` are `T` with C++ mangling. `index2addr` and `l_malloc` are local. All `sgg::` symbols are local, as found by [ticket 04](lua-abi.md).

## 2. `rom.data` file redirection (priority 1)

### What Hell2Modding does on Windows

- `CreateStream` and `CreateStreamWithRetry` hooks only stash the `FileStream*` in a global (`g_current_file_stream`) around the original call (`lua_extensions/bindings/hades/data.cpp:237-260`).
- The `fsAppendPathComponent` hook in `data.cpp:284-319` sees that global and records `FileStream* → .sjson path`. The separate `fsAppendPathComponent` hook in `main.cpp:3207` does the actual plugin-file redirection.
- `PlatformOpenFile` (`data.cpp:263-280`) overwrites slot 7 (`GetFileSize`) of the stream's `IFileSystem` with a version that multiplies the size by 8 for SJSON files, so the read buffer has room for patches. That `IFileSystem` is the global `gSystemFileIO`. It reads the size from `stream+0x20`.
- `FileStreamRead` (`data.cpp:333-431`) runs the `on_sjson_read_as_string` callbacks.

### What the Mac binary has

- **`FileStreamOpen` is The Forge's `PlatformOpenFile`.** `__ZL14FileStreamOpenP11IFileSystem17ResourceDirectoryPKc8FileModeP10FileStream` at **0x10005a1d8**, from `The-Forge/Common_3/OS/FileSystem/UnixFileSystem.cpp`. Signature: `bool (IFileSystem* io, ResourceDirectory rd, const char* fileName, FileMode mode, FileStream* out)`. That is **one more leading argument than the Windows hook** (`data.cpp:263`).
  - It looks up `gResourceDirectories[rd]` (0x1004a9ec8, stride 0x210, path at +0x8, "bundled" flag at +0x208).
  - It calls `fsAppendPathComponent(dirPath, fileName, stackbuf[0x200])` at 0x10005a2a8, then `fopen`.
  - Layout of the `FileStream` it fills: `[+0x0] = &gSystemFileIO`, `[+0x8] = FILE*`, `[+0x20] = size` (from `fseek`/`ftell`), `[+0x28] = mode`. **The `+0x20` size offset matches Windows.**
- **`gSystemFileIO`** is at 0x1004a2bd8 in `__DATA,__data`, so it is writable at runtime. It holds 11 function pointers:

  | slot | offset | target |
  |---|---|---|
  | 0 Open | +0x00 | `FileStreamOpen` 0x10005a1d8 |
  | 1 Close | +0x08 | `FileStreamClose` 0x10005a3a4 |
  | 2 Read | +0x10 | `FileStreamRead` 0x10005a408 |
  | 3 Get | +0x18 | `FileStreamGet` 0x10005a490 |
  | 4 Write | +0x20 | `FileStreamWrite` 0x10005a498 |
  | 5 Seek | +0x28 | `FileStreamSeek` 0x10005a558 |
  | 6 GetSeekPosition | +0x30 | 0x10005a5c4 |
  | **7 GetFileSize** | **+0x38** | **`FileStreamGetSize` 0x10005a624** |
  | 8 Flush | +0x40 | 0x10005a62c |
  | 9 IsAtEnd | +0x48 | 0x10005a6b4 |
  | 10 GetResourceMount | +0x50 | 0x10005a6d4 |

  **Slot 7 is `GetFileSize`, the same index Hell2Modding patches** (`data.cpp:235`, `g_GetFileSize_index = 7`).
- `_fsSetPathForResourceDir` stores `&gSystemFileIO` into every `gResourceDirectories[rd].pIO` unconditionally (0x10005b150-0x10005b158). So every system-file open goes through `gSystemFileIO.Open`.
- **No code calls `FileStreamOpen` or `FileStreamRead` directly.** Both are reached only through `blr` on the `gSystemFileIO` slots.
- **`CreateStream`/`CreateStreamWithRetry` are inlined.** Their source file string `Engine.Native/Code/Platform/PlatformFile.cpp` and message `"failed to open File :%s"` appear inside these callers:
  - `PlatformFile::ReadAllBytes` (0x10032b120)
  - `AudioManager::LoadBank` (0x1001087f4)
  - `AudioManager::LoadVoiceBank` (0x1001096d8, which has both strings)
  - `DrawManager::Load`
  - `PlatformFile::DirectoryGetFiles`

  The inlined body is: `pIO = gResourceDirectories[rd].pIO; pIO->Open(pIO, rd, name, mode, &stream)`, then on failure `sleep(5)` and log. That is the retry variant (see `ReadAllBytes` 0x10032b148-0x10032b200).
- `fsAppendPathComponent` is the local C symbol `_fsAppendPathComponent` at 0x10005a93c. Signature `(const char*, const char*, char* out)` matches Windows. It has 31 direct callers, including `FileStreamOpen`, `AudioManager::LoadBank`/`LoadVoiceBank`, `fsGetFilesWithExtension`, `PlatformFile::DirectoryGetFiles`, the save device, and `streamerThreadFunc` (the texture streamer thread).

### What h2macos hooks instead

1. **`FileStreamOpen` (0x10005a1d8)** replaces all three Windows hooks:
   - Set the current stream to `out` (x4) before calling the original. This covers what the `CreateStream*` hooks did.
   - After a successful open, patch `gSystemFileIO` slot 7. This is what the `PlatformOpenFile` hook did.
   - Either inline-hook it, or simply swap `gSystemFileIO` slot 0. That is a plain data write, because no code reaches `FileStreamOpen` except through the slot.
   - Use a `thread_local` for the current stream rather than Hell2Modding's mutex-guarded global. `streamerThreadFunc` also calls `fsAppendPathComponent` off the main thread, which may also explain the "random message box" TODO at `data.cpp:271`.
2. **`FileStreamRead` (0x10005a408):** hook it, or swap slot 2 (+0x10), with the same body as `data.cpp:333`.
3. **`fsAppendPathComponent` (0x10005a93c):** hook it, as in `main.cpp:3207`, `data.cpp:516` and `audio.cpp:118`.
4. **`fsGetFilesWithExtension` (0x100200e6c):** present with the same parameter shape. Its `fsGetResourceDirectory` call (`main.cpp:2023`) becomes a read of `gResourceDirectories[rd].path` at `0x1004a9ec8 + rd*0x210 + 8`.

`ResourceDirectory`, `FileMode` and `FileStream` match The Forge on both platforms. Only the extra `IFileSystem*` first parameter differs.

## 3. `rom.tethers`: `Thing::ShiftLocation` (priority 1)

- Hell2Modding calls it as `void(void* thing, Vector2 delta)` (`lua_extensions/bindings/hades/tethers.cpp:50`, `749`).
- On Mac there is no symbol. Its siblings `Thing::ShiftZLocation(float,bool)` (0x1002c0ad0), `Obstacle::ShiftLocationWithChildren(Vector2)` (0x10023c328), `Obstacle::ApplyShift` and `Unit::ApplyShift` exist.
- **The inlined idiom is visible** in `Obstacle::ShiftLocationWithChildren` at 0x10023c528-0x10023c544:
  ```
  bl   sgg::Thing::GetLocation() const   ; s0,s1 = location
  fadd s0, s9, s0 ; fadd s1, s8, s1      ; + delta
  ldr  x8, [x19] ; ldr x8, [x8, #0x80]  ; vtable slot 16
  blr  x8                               ; this->SetLocation(loc + delta)
  ```
  The same `GetLocation`→`vtbl+0x80` pattern appears in 13 functions (`Projectile::StepMove`, `ArcProjectile::Move`, `TranslateSystem::UpdateThing`, `Thing::AttachTo`, …).
- Slot 16 (`+0x80`) resolves to the `SetLocation(Vector2)` override of each class: `Thing::SetLocation` 0x1002c0b00, `Unit::SetLocation` 0x10030122c, `Obstacle::SetLocation` 0x10023a0e8. Read from the vtables at 0x100492290, 0x100493458 and 0x100492550.
- **h2macos:** implement `ShiftLocation(thing, d)` as `vtbl(thing)[16](thing, GetLocation(thing) + d)`, with `Thing::GetLocation` at 0x1002c53ac.
  - On arm64 `Vector2` is an HFA, so it travels in `s0`/`s1` and is returned in `s0`/`s1`.
  - Inference: this assumes Windows `Thing::ShiftLocation` is the same one-liner. I couldn't check that without the Windows binary. A prototype should compare tether behaviour.
- The other tethers symbols are all present: `PhysicsSystem::OfInterest` 0x10021a36c, `PhysicsSystem::UpdateThing` 0x10021a3cc, `Unit::ApplyShift` 0x100365c20, `World::Reset` 0x100251228, `Thing::AddComponent` 0x1002c54d8, `World::GetActiveThing` 0x100258b70, `sgg::world` 0x10511eaa8.

## 4. `rom.audio`, `get_hash_guid_from_string`, `rom.inputs` (priority 1–2)

All symbols are present. Three bindings need arm64 call shims, because Hell2Modding's casts encode MSVC x64 conventions:

- **`HashGuid::Lookup`** (0x1002b0b5c):
  - Mac: `static HashGuid Lookup(const char*, size_t)`, with the result returned in `w0`.
  - Hell2Modding calls `Lookup(&res, str, len)` (`data.cpp:62`, `draw.cpp:493` and others), the MSVC hidden-return-pointer form. Calling that on Mac would pass the string as the length.
  - It returns 0 until `sInitialized` (0x10511f298) is set.
- **`AudioManager::LoadBank`** (0x1001087f4):
  - Mac: `static void LoadBank(eastl::string_view, PackageGroup)`. The 16-byte trivially copyable `string_view` goes in `x0`/`x1` and the group in `w2`.
  - Hell2Modding passes `string_view*` (`audio.cpp:116`).
  - `LoadVoiceBank(const char*, PackageGroup)` (0x1001096d8) is unchanged.
  - Both call `fsAppendPathComponent`, so the `audio.cpp:79` redirect hook works.
- **`Debug::RegisterDebugKey`** (0x1002b8a40):
  - Mac parameters: `(KeyModifier, KeyboardButtonId, eastl::function<void()>, const eastl::string&, DebugAction::Source, eastl::hash_map<…>&, bool, bool, bool, bool)`.
  - Hell2Modding calls `(int, int, function*, string*, void*, void*, bool, string*, string*, bool)` (`inputs.cpp:447`, `inputs.cpp:502`).
  - The `eastl::function` goes by invisible reference under the Itanium ABI, so a pointer is still right. But params 5–10 don't line up. Hell2Modding passes `nullptr` where Mac wants a `hash_map&`.
  - The callback's `mName` lookup at `mCallback - 0x18` (`inputs.cpp:317`) also needs checking against the Mac `DebugAction` layout. **Needs a prototype.**
- `rom.inputs` also depends on `DebugKeysEnabled` being true. Hell2Modding forces it in the `registerField<bool>` hook (`main.cpp:1585-1590`). On Mac `registerField<bool>` is 0x1002e0ffc and takes two extra trailing `float`s. h2macos could instead write `sgg::ConfigOptions::DebugKeysEnabled` (0x10601ff28) directly after config load.
- `rom.data.get_string_from_hash_guid` reads `*gStringBuffer` (0x1064b8630), unchanged. `LoadPackage(HashGuid, PackageGroup)` is at 0x1001629f4 (`HashGuid` in `w1` after `this`). `ReadGameData()` is at 0x100196a4c.

## 5. Static arrays: complete arm64 site list

Sizes come from the init code in `StringIntern` and `App::App`, and from the neighbouring symbols:

| array | address | size | other state |
|---|---|---|---|
| `sTempStringsBuffer` | 0x103d0bd68 | 0x40000 | `sTempStringsBufferLen` 0x103d0bd60 |
| `sStringsBuffer` | 0x103d4bd68 | 0x700000 | (ends at `sIdBuffer` 0x10444bd68) |
| `sIndices` | 0x10511f29c | 0x100000 (memset 0xff) | `sInitialized` 0x10511f298 |
| `sHashes` | 0x10521f2a0 | 0x200000 (bzero; mask `& 0x3ffff`) | |
| `sBuffer` | 0x10541f2a0 | 0xc00000 (bzero) | `sBufferLen` 0x10601f2a0, `sItemCount` 0x10601f2a4, **`gStringBuffer` 0x1064b8630 = `&sBuffer`** |

**Every ADRP+ADD that forms an array address** (the ADD address is listed, the ADRP sits 4 bytes before it):

| array | sites |
|---|---|
| `sStringsBuffer` | 0x1001a201c `CopyToStringsBuffer`; 0x1001a2b78 `CleanupAndCopyVerbatimString` |
| `sTempStringsBuffer` | 0x1001a2024 `CopyToStringsBuffer`; 0x1001a2b80 `CleanupAndCopyVerbatimString` |
| `sIndices` | 0x1002afc18, 0x1002afcf4 `StringIntern`; 0x1002b0c48 `Lookup`; 0x10030b55c `App::App` |
| `sHashes` | 0x1002afc2c, 0x1002afd88 `StringIntern`; 0x1002b0c5c `Lookup`; 0x10030b570 `App::App` |
| `sBuffer` | 0x1002afc3c, 0x1002aff1c `StringIntern`; 0x10030b580 `App::App` |

That is 15 sites, matching the counts in [hooking research](arm64-hooking.md) (4/4/3) plus 2+2 for the strings buffers.

How I checked completeness:
- No ADRP in the binary targets a page strictly inside any array.
- Every ADRP to an array's first or last page was resolved against its following ADD/LDR/STR. 25 ADRPs to shared pages had no resolvable use within 60 instructions, and none of those pages' in-range offsets were used.
- Scanning `__DATA_CONST` and `__DATA` (0x100488000-0x1004a7d00) found **no 8-byte word holding an address inside any array**.
- `CopyToStringsBuffer` (`__ZN3sggL19…`, 0x1001a1ff0) and `CleanupAndCopyVerbatimString` (0x1001a2b40) are internal to `TextData.cpp`. They return interior pointers that callers store, so any re-pointing must happen before text data is read.

**Stored pointer:** `gStringBuffer` is written with `&sBuffer` at 0x1002afc50 (`StringIntern` lazy init) and 0x10030b594 (`App::App`). It is read in about 295 places (inlined `HashGuid` → string). On Windows Hell2Modding finds the raw `sBuffer` uses by disassembly (`main.cpp:2814`). On Mac every reader outside `StringIntern` and `App::App` goes through `gStringBuffer`.

**Consequence for h2macos:**
- Hell2Modding already replaces `StringIntern` and `Lookup` wholesale (`main.cpp:2862-2876`; full replacements at `main.cpp:765` (Lookup, which also needs the `w0`-return signature on Mac) and `main.cpp:824` (StringIntern), neither calling the original, own `extended_sgg_sHashes`/`sIndices`/`sBuffer`). With that, the only remaining game references to `sHashes`, `sIndices` and `sBuffer` are the three in `App::App`, which re-initialises and re-points `gStringBuffer`.
- So h2macos needs: hooks on `StringIntern` (0x1002afbb8) and `Lookup` (0x1002b0b5c), `gStringBuffer` set to the extended buffer after `App::App`, and either a hook on `App::App` or a patch of its 3 ADRP+ADD pairs.
- Static initialisers (`__GLOBAL__sub_I_Localization.cpp` and 7 others) call `StringIntern` before `main`. The hook must be installed from the dylib's constructor, which dyld runs before the main executable's initialisers.
- The strings buffers need either the 4 ADRP+ADD patches plus their size checks, or replacements for the two `TextData.cpp` functions. The size checks are at `CleanupAndCopyVerbatimString` 0x1001a2b90 (`cmp #0x700000`) and in `CopyToStringsBuffer` (`#0x40000`). The `#0xc00000` checks in `StringIntern` (0x1002afeac, 0x1002aff08) disappear with the wholesale replacement.

## 6. Other missing names: why, and what to hook

- **Inlined:**
  - `DoDraw3D`, `DoDraw3DThumbnail` and `DoDrawShadow3D`, into `RenderCommands::Run()`. Only their statics remain, so `draw.cpp:849-867` would need a different hook point.
  - `ReadAllAnimationData`: two calls to `AnimationData::Read` in `ReadGameData`, plus one in `App::Initialize`.
  - `LoadAllModelAndAnimationData`, into `App::Initialize`. For the "run only once" guard (`main.cpp:1455-1479`), hook `AnimationData::Read` (0x1001db788) and skip it during a `ReadGameData` reload. That needs a prototype.
  - `InitializeStringIntern` (see section 5), `XXH_INLINE_XXH3_64bits` (use `sgg::Hash`), `fsGetResourceDirectory` (read `gResourceDirectories`), and `WorkerManager::ExecuteCmd` (unused).
- **Renamed/replaced:**
  - `IrisMainApp::Exit` → `IrisApp::Exit` 0x1000bcbbc.
  - `Player::HandleInput` → `PlayerUnitInput::HandleInput(float, InputHandler*)` 0x10006f004. The GUI input block at `main.cpp:1498` also byte-patches an x86 `jz`, which has no Mac counterpart. The [ImGui ticket](imgui-metal-sdl.md) blocks input at SDL instead.
  - `LaunchBugReporter` → `-[AppDelegate launchBugReporter]` 0x100237eb0.
  - `addTexture` → `add_texture` 0x1002fc1b0.
  - `CanStartLine`/`CanEndLine` → `CheckPunctuationAtLineBoundary` 0x1001b0514.
- **Compiled out:**
  - `IsContentFolderModified`, `DetectFreezeThread`, `PlatformAnalytics::Start`. Their config fields (`AutoHotLoad`, `HotLoadScripts`, `DetectThreadFreezeTimeout`, `UseAnalytics`) are registered, but only `ConfigOptionsDefaults.cpp`, `GetPropertyInfo` and (for `UseAnalytics`) the settings screen reference them.
  - The binary imports no `stat`/FSEvents and no analytics SDK. Nothing to hook.
- **Windows-only:**
  - `BacktraceHandleException`, `backtrace::initializeCrashpad`. The Mac build links `@rpath/Backtrace.framework`, initialised from `+[Backtrace init]` (0x1002e9690). The game imports no `sigaction`/`signal`.
  - `ForgeRenderer::PrintErrorMessageAndAssert`.
- **Not investigated (extras):** `GameAssetManager::GetTexture`, `DrawManager::DrawLine`, `MoveAI::CalcGoalLocation`, `OutlineSystem::FastRemove`, `Thing::DrawOutline`, `ScriptArgs::Ids`. These back the extent overlay, sprite outlines and `rom.draw`, none of which the priority mods use ([priority mods](priority-mods.md)).
- **x86 pattern scans that also have Mac symbols** (useful for later tickets): `GUIComponentTextBox` ctor (`main.cpp:2940`) → `C2(Vector2)` 0x1001b4f7c. `AnimationManager::Create(HashGuid, Vector2)` (`extent.cpp:355`) → 0x100132d04. `Unit::MoveInput(Vector2, float, bool, float)` (`extent.cpp:366`) → 0x100364abc. `ReadCSString` (commented out, `main.cpp:3196`) → 0x1000d7d98. `BodyComponent::SetScaleVector` was not found.

## 7. Corrections to other findings

- [lua-abi.md](lua-abi.md) says "No `LuaTableExtensions` symbol exists on Mac". In fact `sgg::LuaTableExtensions::Float(const LuaTable&, LuaHashKey, float)` (0x1002b6240) and `::Bool` exist.
- [priority-mods.md](priority-mods.md) lists `PlatformOpenFile` as missing. It is present as `FileStreamOpen` (renamed), with an extra leading `IFileSystem*` parameter.
- The ticket's first `nm` pass counted 29 missing (over a slightly different list). Over the 133 names here, a naive exact-name match misses 31, and the real figure is 32 not resolvable by name: `registerField<bool>` and `TraditionalChinese` are present under different decoration (so 2 fewer), and the three `DoDraw3D*` names only match function-local statics (so 3 more).
