# How does h2macos draw its ImGui overlay and route input?

Type: prototype
Status: claimed
Blocked by: 02, 08, 09

## Question

Build on the proven loader (`prototypes/09-injection/`, [ADR 0001](../../../docs/adr/0001-load-via-proxy-dylib.md)). First verify frida-gum can inline-hook a game function (e.g. `sgg::App::Update`) without the process being killed for code signing, and that its bundled GLib/Capstone don't clash with the game's libraries. Then prototype the most promising hook point from the ImGui research inside the injected dylib: draw a demo ImGui window over the game on Metal, and route mouse, keyboard and controller input between ImGui and the game. Decide the approach for v1, including how `rom.gui.add_imgui` / `add_always_draw_imgui` callbacks are driven, and record it as an ADR. Acceptance check: the Jowday mods' ImGui usage (37 functions incl. `InputTextMultiline`, `ColorEdit`, `BeginDisabled`, `ImGui.Hotkey`, plus `rom.gui.add_imgui` and `add_to_menu_bar`; see [priority mods](../research/priority-mods.md)) must be drawable and usable with keyboard, mouse and text input.

## Comments

**2026-11-28: steps 1–2 working in-game** (`prototypes/10-overlay/`).
- Step 1: frida-gum inline-hooks `sgg::App::Update` in the game's `__TEXT` (no code-signing kill), and replaces `SDL_PollEvent` / `SDL_GetMouseState` in SDL2.framework.
- Step 2: swizzling `-[AGXG15XFamilyCommandBuffer presentDrawable:]` (class found by making a command buffer on the default device; M3 Pro) draws ImGui 1.90.5 over the game's frame (3024×1964, 2×, BGRA8). The user confirmed it's fully functional: clicks, typing, F10/Insert toggle, input hidden from the game while ImGui wants it.

**What must change before Lua mods can draw** (from `Hell2Modding/src/gui/renderer.cpp:341-348, 694-696` and `gui/gui.cpp:20-35, 205-225`):
1. **Thread.** Hell2Modding builds the ImGui frame (`render_imgui_frame`, which runs the mods' Lua `add_imgui` callbacks) inside its `sgg::ScriptManager::Update` hook on the main thread, holding `lua_manager_extension::g_manager_mutex`. Present only renders the finished draw data. The prototype builds the frame on the render thread, which is fine for the demo but would call Lua from the wrong thread. Move NewFrame/callbacks/Render to the main thread and hand a draw-data snapshot to the present hook.
2. **When it appears.** The user notes Windows shows no ImGui until a save is loaded. That follows from (1): `ScriptManager::Update` only runs once game scripts run. It's inlined on Mac (see [symbol map](../research/mac-symbol-map.md)), so find its inlined call site or the condition that guards it in `App::Update` / `IrisApp::Update`, and drive frames from there to match.
3. **Always-draw callbacks** (`always_draw_independent_gui`, used by ModUtil) run every frame regardless of the open/closed state, and the file-watcher queue (ReLoad hot reload) is processed in the same callback. The prototype skips everything when hidden.
4. Main menu bar for `rom.gui.add_to_menu_bar` (Jowday mods), "open at startup" and onboarding prefs, and the configurable toggle key (`ImGui.Hotkey`, default Insert; Mac needs a sensible default).
