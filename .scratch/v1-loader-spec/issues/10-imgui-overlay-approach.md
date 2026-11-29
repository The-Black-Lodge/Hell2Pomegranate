# How does h2macos draw its ImGui overlay and route input?

Type: prototype
Status: open
Blocked by: 02, 08, 09

## Question

Prototype the most promising hook point from the ImGui research inside the injected dylib: draw a demo ImGui window over the game on Metal, and route mouse, keyboard and controller input between ImGui and the game. Decide the approach for v1, including how `rom.gui.add_imgui` / `add_always_draw_imgui` callbacks are driven, and record it as an ADR. Acceptance check: the Jowday mods' ImGui usage (37 functions incl. `InputTextMultiline`, `ColorEdit`, `BeginDisabled`, `ImGui.Hotkey`, plus `rom.gui.add_imgui` and `add_to_menu_bar`; see [priority mods](../research/priority-mods.md)) must be drawable and usable with keyboard, mouse and text input.
