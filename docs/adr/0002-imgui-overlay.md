# 2. Draw ImGui from a presentDrawable: swizzle, build frames in World::Update

Status: accepted (2026-11-29)

## Context

Hell2Modding draws ImGui over D3D12 by hooking the swapchain's `Present`. It *builds* each frame (running mods' Lua ImGui callbacks) in a detour of `sgg::ScriptManager::Update`, under the Lua manager mutex, and Present only renders an `ImDrawDataSnapshot` (`Hell2Modding/src/gui/renderer.cpp:314-348, 693-696, 835-1044`). Because `ScriptManager::Update` only runs while a world is loaded, no ImGui appears on Windows until a save is loaded. The frame order is in `gui::dx_on_tick` (`src/gui/gui.cpp:205-455`).

The Mac build runs on The Forge with a raw `CAMetalLayer`. The main thread runs `sgg::App::Update` (including `SDL_PollEvent`), and a `RenderThread` calls `presentDrawable:` and `commit` on the one command buffer that holds the frame. `sgg::ScriptManager::Update` has no symbol: it is inlined. See [ImGui research](../../.scratch/v1-loader-spec/research/imgui-metal-sdl.md) and the [symbol map](../../.scratch/v1-loader-spec/research/mac-symbol-map.md).

## Decision

- **Render:** swizzle `presentDrawable:` on the concrete `MTLCommandBuffer` class (found at runtime by making a command buffer on the default device, `AGXG15XFamilyCommandBuffer` on an M3 Pro). Before calling the original, encode one `MTLLoadActionLoad` pass onto the drawable's texture in the game's own command buffer and render the latest draw-data snapshot with `imgui_impl_metal`. This is pure ObjC runtime with no `__TEXT` patching.
- **Build:** a frida-gum replacement of `sgg::World::Update(float)` that builds the frame and then calls the game's function. (Amended 2026-11-29, #30: it was an `onEnter` listener, but frida sends calls made inside a listener callback to the original functions, so mods' ImGui callbacks bypassed every h2macos hook.) `ScriptManager::Update` is inlined there: the only code reference to `sgg::ScriptManager::sLuaUpdate` is inside it (`0x10025c1b0` in build 1.143476), in a block that drains the queued `ScriptAction`s and then calls the `sLuaUpdate` Lua function. A control-flow check of the whole function shows that block runs on every path except the first early return (`if (!(world->byte0 & 1)) return;`), and the block itself is gated on `ScriptManager::LuaInterface != nullptr`. The hook applies the same two checks, so it fires on exactly the frames where Hell2Modding's detour would, before the script update, as on Windows. `World::Update`'s only caller is `GameplayScreen::Update`.
- **Handoff:** the main thread runs `NewFrame` → file-watcher queue → always-draw callbacks → (open only) main menu bar and open-only callbacks → `Render`, holding a recursive mutex that stands in for the Lua manager mutex. It then `try_lock`s the draw-data mutex and snapshots with `ImDrawDataSnapshot::SnapUsingSwap` (ocornut/imgui#1860, the copy in Hell2Modding). On contention it keeps the previous snapshot. Unlike Windows, the snapshot happens on the main thread, so the render thread only reads a finished snapshot. The font texture and pipeline are created on the main thread at init, so the render thread never touches `io.Fonts`.
- **Input:** replace `SDL_PollEvent` and `SDL_GetMouseState` in SDL2.framework. Events go into ImGui on the main thread whether the overlay is open or closed, as Hell2Modding's wndproc does, but only while frames are being built. Events are hidden from the game only while the overlay is open and ImGui wants them. That's an improvement on Windows, which never blocks game input.
- **Gating:** when the world stops updating (main menu, loading screens) the snapshot is dropped, so nothing is drawn. The overlay starts closed (Hell2Modding's `is_open_at_startup` default) and toggles with F10 or Insert.

## Evidence

Prototype `prototypes/10-overlay/`, verified in-game on 2026-11-29 (build 1.143476, M3 Pro). Nothing was drawn at the main menu. After a save loaded, the always-draw demo was visible with the overlay closed. When open, the menu bar (GUI, Mods → per-owner submenu), the demo windows and input all worked. Everything disappeared on returning to the main menu and during loading screens. The log shows the frame build on the main thread (the same thread as `App::Update`) and the present on the RenderThread.

## Consequences

- `rom.gui` maps directly onto three callback kinds: `always` (`add_always_draw_imgui`), `menu_bar` (`add_to_menu_bar`, one submenu per mod as in ReturnOfModdingBase `lua_manager.cpp:473`) and `open_only` (`add_imgui`). Lua callbacks run on the main thread under the Lua mutex.
- The swizzle survives game updates that move code. The `World::Update` hook depends on two symbol names and on the inlining staying the same; the log line for the first script-running `World::Update` is the canary.
- Still open (map: ImGui polish): prefs (open at startup, onboarding, rebindable key), Retina font handling, HDR (`RGBA16Float`) drawables, the cursor lock while open, and filtering to the game's layer if other presenters appear (Steam overlay).
