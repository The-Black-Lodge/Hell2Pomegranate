# How does Zagreus Journey find and use Hades 1 on Mac?

Type: grilling
Status: open
Blocked by: none

**Deferred (2026-11-28):** Zagreus Journey is back-burnered by the user; pick this up after the Jowday-mods slice works.

## Question

Zagreus Journey can't detect a Mac Hades 1 install ([priority mods](../research/priority-mods.md), `Scripts/Meta/FileHandling.lua:1-45`). It requires `Hades.exe` or `x64\Hades.exe`, and its auto-detect never walks up far enough from inside `Hades II.app`. Even a manual `hadesGameFolder` fails the `.exe` check. Mac Hades 1 lives at `steamapps/common/Hades/Game.macOS.app/Contents/Resources`, and its content layout and file formats otherwise match what the mod copies ([asset compat](../research/mod-asset-compat.md)), so install detection is the only blocker.

Decide how v1 handles this. Options include an upstream change to Zagreus Journey, a loader-side compatibility shim, or documenting it as unsupported until upstream changes. Also decide what `rom.paths.Content()` returns on Mac, since the mod derives sibling folders from it. Record the decision as an ADR.
