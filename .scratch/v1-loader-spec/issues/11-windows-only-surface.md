# Which parts of Hell2Modding's rom.* surface are Windows-only, and what replaces them?

Type: research
Status: resolved
Blocked by: none

## Question

Inventory every Lua binding and native feature Hell2Modding and ReturnOfModdingBase expose, and flag the ones tied to Windows: Tolk (screen readers), Discord IPC over named pipes, wndproc and DX callbacks, PDB symbols, Microsoft Store symbols, SEH crash handling, Bink rendering hooks, analytics blocking, and anything else. For each, name the Mac equivalent or say it has none (e.g. VoiceOver/`NSAccessibility` for Tolk, the Unix socket for Discord IPC).

Also estimate which of these bindings published mods actually call, beyond the core deps in `../research/mod-template-deps.md` (search Thunderstore/GitHub mod sources for `rom.` usage).

Findings go in `../research/windows-only-surface.md`.

## Answer

- Windows-only pieces and their Mac replacements: DX12/WndProc ImGui backend → Metal + SDL/NSEvent; Tolk → NSAccessibility announcements + AVSpeechSynthesizer; Discord named pipe → `$TMPDIR/discord-ipc-N` Unix socket; PDB/Store symbols → Mach-O symtab; SEH/dbghelp → sigaction + backtrace/dladdr; `bink2w64.dll`/IAT hooks → dyld import rebinding; `d3d12.dll` proxy → dylib injection. LuaSocket only needs `usocket.c` instead of `wsocket.c`.
- No Mac equivalent: the `.asi` native-plugin path (Hades2ModExtension, which Coop and AGON depend on, ~2.4k downloads in all), Bink-rendering and pool-size x86 mid-hooks/byte patches, and `rom.memory` with x86 signatures (WeaponFusion, which guards with `is_valid`). The analytics, freeze-detector and Crashpad hook targets are absent from the Mac binary.
- Usage: 145 of 171 Lua packages use only `mods/game/path/paths/gui/ImGui/log/on_import/config/toml`. The 26 others use `inputs` 11, `data` 7, `tolk` 5, `socket` 4, `audio` 4, `memory` 2, `discord` 1, `extent` 1. SJSON (a core dep) needs `require("lpeg")`.
- Findings: [research/windows-only-surface.md](../research/windows-only-surface.md)
