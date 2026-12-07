# 7. Untested game builds keep mods off

Status: accepted (2026-12-07). Resolves issue #72. Terms are defined in [CONTEXT.md](../../CONTEXT.md).

## Context

Steam can update the game and leave the proxy in place. [ADR 0001](0001-load-via-proxy-dylib.md) records that. No code compared the game build with a tested build.

The loader binds the game Lua symbols when it loads. `CMakeLists.txt` passes them as flat lookups. If an update removes one, dyld can stop the game before mod code runs. This was not tested. Binding those symbols at run time is a separate change.

## Decision

- Mods stay off when `CFBundleShortVersionString` is not in the list in `src/core/game_build.c`.
- The state line uses `mods=off` and `reason=untested-game`.
- A setting can override this. In `Hell2Pomegranate-General.cfg`, under `[Game]`, set `Allow Untested Build = true`.
- The default is false. A missing settings file does not allow an untested build.
- Lua symbols stay bound at load time. A missing symbol can still stop the game start.

## Considered options

- A warning only. Mods would still run on an untested build.
- No check. That is the previous behaviour.
- Bind Lua symbols at run time. A missing symbol would not stop the start. That change needs its own test in the game. It is not part of this decision.

## Consequences

- Add each tested build to `src/core/game_build.c` before that release.
- The player can turn mods on for a new build. That build is still untested.
- Offsets in game structs still have no guard. A bad build can still crash if the override is on.
