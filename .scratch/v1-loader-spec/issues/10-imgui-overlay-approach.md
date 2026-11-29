# How does h2macos draw its ImGui overlay and route input?

Type: prototype
Status: open
Blocked by: 02, 08, 09

## Question

Build on the proven loader (`prototypes/09-injection/`, [ADR 0001](../../../docs/adr/0001-load-via-proxy-dylib.md)). First verify frida-gum can inline-hook a game function (e.g. `sgg::App::Update`) without the process being killed for code signing, and that its bundled GLib/Capstone don't clash with the game's libraries. Then prototype the most promising hook point from the ImGui research inside the injected dylib: draw a demo ImGui window over the game on Metal, and route mouse, keyboard and controller input between ImGui and the game. Decide the approach for v1, including how `rom.gui.add_imgui` / `add_always_draw_imgui` callbacks are driven, and record it as an ADR. Acceptance check: the Jowday mods' ImGui usage (37 functions incl. `InputTextMultiline`, `ColorEdit`, `BeginDisabled`, `ImGui.Hotkey`, plus `rom.gui.add_imgui` and `add_to_menu_bar`; see [priority mods](../research/priority-mods.md)) must be drawable and usable with keyboard, mouse and text input.
