# 7. Untested game builds get a warning only

Status: accepted (2026-12-08). Resolves issue #72. Terms are defined in [CONTEXT.md](../../CONTEXT.md).

## Context

Steam can update the game and leave the proxy in place. [ADR 0001](0001-load-via-proxy-dylib.md) records that. No code compared the game build with a tested build.

The loader binds the game Lua symbols when it loads. `CMakeLists.txt` passes them as flat lookups. If an update removes one, dyld can stop the game before mod code runs. This was not tested. Binding those symbols at run time is a separate change.

The game gets few updates now. A new build is not likely, and a player who must change a setting to use mods gets little value from this check.

## Decision

- When `CFBundleShortVersionString` is not in the list in `src/core/game_build.c`, the log has a warning. Mods stay on.
- There is no setting for this.
- Lua symbols stay bound at load time. A missing symbol can still stop the game start.

## Considered options

- Mods off on an untested build, with a setting in `Hell2Pomegranate-General.cfg` to turn them on. This was the first version of this decision (2026-12-07). It was changed on 2026-12-08, because the game gets few updates and the setting adds work for the player.
- No check. That is the previous behaviour.
- Bind Lua symbols at run time. A missing symbol would not stop the start. That change needs its own test in the game. It is not part of this decision.

## Consequences

- Add each tested build to `src/core/game_build.c` before that release. Then the warning is not in the log for that build.
- A crash report from an untested build has the warning in the log before it.
- Offsets in game structs still have no guard. A bad build can still crash.
