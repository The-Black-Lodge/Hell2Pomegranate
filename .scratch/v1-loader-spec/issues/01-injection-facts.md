# What does macOS allow for loading a dylib into the Steam Hades II build?

Type: research
Status: resolved
Blocked by: none

## Question

Gather the facts the injection decision depends on, for the Steam Mac build with the signature and entitlements in the map's Notes:

- Does `DYLD_INSERT_LIBRARIES=... %command%` in Steam launch options reach the game process on current macOS (Steam launches through its own helper; does anything strip `DYLD_*`)?
- Can one of the game's `@rpath` dylibs (`libsteam_api`, `libfmod`, `libfmodstudio`, `libEOSSDK-Mac-Shipping`, `libsdkencryptedappticket`, SDL2.framework) be replaced by a proxy that re-exports the original (`-reexport_library` / `LC_REEXPORT_DYLIB`) without breaking the ad-hoc signature or the hardened runtime? Which is the best candidate (loaded early, small export surface)?
- Is adding an `LC_LOAD_DYLIB` to the main binary viable, and what does it do to the signature?
- What Steam overwrites on update and on "Verify integrity of game files", for each option.
- How quarantine and Gatekeeper treat an unsigned or ad-hoc-signed dylib dropped into the bundle, and whether the game's own signature is invalidated by adding files to `Contents/Frameworks` or `Contents/MacOS`.

Findings go in `../research/injection-facts.md`.

## Answer

- **dyld will load our dylib.** The game's entitlements (`allow-dyld-environment-variables`, `disable-library-validation`) make dyld honour `DYLD_INSERT_LIBRARIES` and accept any ad-hoc-signed dylib. Steam's own overlay is injected this way.
- **Adding files can't break the bundle seal.** `codesign --verify` already fails on the bundle as shipped, so adding or replacing files in `Contents/Frameworks` breaks nothing that currently holds. Only editing an existing Mach-O needs a re-sign.
- **Best proxy: `libsdkencryptedappticket.dylib`.** The game links it but imports 0 symbols from it, it has 12 exports, and it was not changed in the last update. Verify restores it; game updates rarely touch it.
- **`LC_LOAD_DYLIB` patching works but is the worst option.** There is 176 B of header room, but it needs an ad-hoc re-sign and is wiped by every update.
- **Steam launch options are unproven.** Steam parses them without a shell and merges its overlay into `DYLD_INSERT_LIBRARIES`. lovely-injector reports it doesn't work on Mac. The prototype ticket has to test it.

Findings: [research/injection-facts.md](../research/injection-facts.md)
