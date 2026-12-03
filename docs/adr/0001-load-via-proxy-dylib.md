# 1. Load Hell2Pomegranate as a proxy of libsdkencryptedappticket.dylib

Status: accepted (2026-11-28)

## Context

Hell2Modding gets into the Windows game as a proxy `d3d12.dll` (`Hell2Modding/src/dll_proxy/dll_proxy.cpp`).

The Mac build of Hades II (Steam, arm64) is ad-hoc signed with hardened runtime. It carries `allow-dyld-environment-variables` and `disable-library-validation`. It loads bundled dylibs via `@rpath` from `Contents/Frameworks`.

The options were a proxy `@rpath` dylib, `DYLD_INSERT_LIBRARIES` via Steam launch options, or adding a load command to the game binary. See [injection facts](../../.scratch/v1-loader-spec/research/injection-facts.md).

## Decision

Hell2Pomegranate installs itself as `Contents/Frameworks/libsdkencryptedappticket.dylib`. It is an ad-hoc-signed arm64 dylib. It re-exports the renamed original (`libsdkencryptedappticket.orig.dylib`, via `LC_REEXPORT_DYLIB @loader_path/...`). It keeps the same install name and version (1.0.0). Its constructor runs before the game's `main`.

Why this library: the game links it but imports none of its symbols. It has 12 exports. It changes rarely (unchanged by the 2026-10 game update). This is the closest match to Hell2Modding's d3d12.dll proxy. It needs no launch options or binary patching.

## Evidence

Prototype `prototypes/09-injection/` (probe dylib + build/install/uninstall scripts). Launched through Steam on 2026-11-28 (game build 1.143476):

- The constructor ran inside the game process with Steam's normal arguments.
- The main queue was alive at +5 s, +15 s and +60 s. The user reached the main menu. No crash signal, no crash report.
- Copying into the bundle needed no permission prompt. A locally built proxy carries no quarantine flag.
- Steam's own `steamloader.dylib` and `gameoverlayrenderer.dylib` are still injected via `DYLD_INSERT_LIBRARIES`.

## Consequences

- Steam's "Verify integrity of game files" restores the original library. It leaves extra files (the renamed `.orig.dylib`) alone. Observed 2026-11-28. Users reinstall after a verify, and probably after updates that touch this library. The installer must cope with a stale `.orig.dylib` left beside a restored original.
- Re-exporting keeps the library working if Steam or the game ever dlopens it.
- `DYLD_INSERT_LIBRARIES` via Steam launch options stays a possible fallback but is untested.
