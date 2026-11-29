# Injection facts: loading a dylib into Steam Hades II on macOS

Ticket: [01-injection-facts](https://github.com/The-Black-Lodge/h2macos/issues/2). Researched 2026-11-28 on macOS 27.0.1 (26A434), Steam client 1793056502, Hades II build 1.143476 (Steam buildid 25481925).

Everything here comes from read-only inspection (`codesign`, `otool`, `nm`, `lipo`, `strings`, disassembly of `steamclient.dylib`) plus primary docs and source. Nothing was launched or modified. Where something can only be settled by running the game, it is listed under **Open questions for the prototype**.

## TL;DR

- **dyld side is wide open.** The game is hardened runtime, but its entitlements turn off the two protections that matter. `allow-dyld-environment-variables` makes dyld honour `DYLD_INSERT_LIBRARIES`. `disable-library-validation` lets it load any dylib that is at least ad-hoc signed. Valve requires both entitlements so Steam can inject its own overlay with `DYLD_INSERT_LIBRARIES`.
- **The bundle seal is already broken as shipped.** `codesign --verify` fails today with "invalid Info.plist" / "invalid resource directory", and the game still runs. Adding or replacing files in `Contents/Frameworks` or `Contents/MacOS` therefore can't break a seal that is currently valid. What the kernel enforces is each Mach-O's own signature, and that stays valid as long as we don't edit an existing Mach-O.
- **Best proxy candidate is `libsdkencryptedappticket.dylib`.** It is a non-weak `@rpath` dependency of the main binary, the game imports **zero** symbols from it, it has only 12 exports, and it was not touched by the last game update. `libsteam_api.dylib` also works (8 imported symbols, 1,064 exports) but it changes with game updates.
- **`LC_LOAD_DYLIB` insertion is technically possible but the worst option.** There are 176 bytes of header padding, but any edit invalidates the main binary's ad-hoc signature, so it must be re-signed. The patch is lost on every game update, because the main binary changes each build.
- **The Steam launch-options route is unproven.** Steam does not run launch options through `/bin/sh` on macOS. It parses them itself, and it merges its own overlay into `DYLD_INSERT_LIBRARIES`. lovely-injector (Balatro) says "You cannot run your game through Steam on Mac due to a bug within the Steam client". This needs a live test.

## 1. Game signature and entitlements (observed)

`codesign -dvvv --entitlements - "Hades II.app"`:

- `Signature=adhoc`, `TeamIdentifier=not set`, `flags=0x10002(adhoc,runtime)`, `Format=Mach-O thin (arm64)`.
- Designated requirement: `cdhash H"5593ac8d…"`. An ad-hoc DR is just the cdhash, so any re-sign gives a new identity.
- `Info.plist=not bound`, `Sealed Resources=none`.
- Entitlements: `com.apple.security.cs.allow-dyld-environment-variables`, `com.apple.security.cs.disable-library-validation`, `com.apple.security.cs.allow-unsigned-executable-memory`.

Every dylib in `Contents/Frameworks` is separately ad-hoc signed, and each passes `codesign --verify` on its own.

**The bundle already fails verification as shipped:**

```
$ codesign --verify --deep --strict -vvv "Hades II.app"
Hades II.app: invalid Info.plist (plist or signature have been modified)
$ spctl -a -vv "Hades II.app"
Hades II.app: invalid resource directory (directory or signature have been modified)
```

`_CodeSignature/CodeResources` does list `Frameworks/*` with cdhashes, and the `libsteam_api.dylib` entry still matches the file on disk. The executable's signature does not bind the Info.plist or the resource seal, though, so the bundle's integrity is not intact as shipped. The game launches from Steam regardless. Two things follow from that. Launch does not depend on a valid bundle seal. And Gatekeeper is not assessing this bundle, because it has no quarantine attribute: Steam-written files carry only `com.apple.provenance`, not `com.apple.quarantine` (checked with `xattr -l`).

## 2. dyld rules that apply (primary sources)

- **Hardened runtime entitlements.** "[allow-dyld-environment-variables] causes the macOS dynamic linker (dyld) to read from environment variables that begin with `DYLD_`… you also need the [disable-library-validation entitlement] if an injected library isn't signed with the expected team ID." — [Apple: Allow DYLD environment variables entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.cs.allow-dyld-environment-variables)
- **Library validation.** "This security-hardening feature prevents a program from loading frameworks, plug-ins, or libraries unless they're either signed by Apple or signed with the same Team ID as the main executable." Disabling it lifts that restriction. — [Apple: Disable library validation entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.cs.disable-library-validation)
- **Entitlements live only on the main executable.** "Shared libraries, frameworks, and in-process plug-ins inherit the entitlements of their host executable." — [Apple: Hardened Runtime](https://developer.apple.com/documentation/security/hardened-runtime). So our dylib needs no entitlements of its own.
- **Signing is still required.** On Apple silicon "the operating system enforces that any executable must be signed before it's allowed to run… a simple ad-hoc signature is sufficient… binaries signed this way cannot pass through Gatekeeper." `ld` ad-hoc signs automatically. Tools that edit a binary after linking (`install_name_tool`, `strip`, load-command inserters) require a manual `codesign -s - --preserve-metadata=identifier,entitlements,flags,runtime -f`. — [macOS Big Sur 11.0.1 Universal Apps release notes](https://developer.apple.com/documentation/macos-release-notes/macos-big-sur-11_0_1-universal-apps-release-notes)
- **Unsigned dylibs are refused even with library validation off.** The hardened runtime error reads "mapped file has no cdhash, completely unsigned? Code has to be at least ad-hoc signed." The hardened runtime also refuses code built with an SDK older than 10.9. — [Apple DTS: Resolving Library Loading Problems](https://developer.apple.com/forums/thread/706437)
- **How dyld gates env vars** ([dyld source, `dyld/DyldProcessConfig.cpp`](https://github.com/apple-oss-distributions/dyld/blob/main/dyld/DyldProcessConfig.cpp)):
  - AMFI returns flags (`AMFI_DYLD_OUTPUT_ALLOW_PATH_VARS`, `…_ALLOW_EMBEDDED_VARS`, …).
  - `DYLD_*` env vars, including `DYLD_INSERT_LIBRARIES`, are parsed only `if ( security.allowEnvVarsPath )`.
  - Otherwise `pruneEnvVars()` deletes every `DYLD_*` entry from `envp` "so that any child processes doesn't see them".
  - `LC_DYLD_ENVIRONMENT` load commands are honoured only if `allowEmbeddedVars`.
  - For this game the entitlement makes AMFI allow path vars. That is the very mechanism Steam's overlay relies on.
- **SIP purges `DYLD_*` across protected binaries.** "Any dynamic linker (dyld) environment variables, such as DYLD_LIBRARY_PATH, are purged when launching protected processes." — [Apple: SIP Runtime Protections](https://developer.apple.com/library/archive/documentation/Security/Conceptual/System_Integrity_Protection_Guide/RuntimeProtections/RuntimeProtections.html). Any wrapper that goes through `/bin/sh`, `/usr/bin/env` or another platform binary loses inherited `DYLD_*` vars. A shell script that *sets* the variable itself and then `exec`s the game is fine.
- **`DYLD_INSERT_LIBRARIES` semantics.** It takes a "colon separated list of additional dynamic libraries to load before the ones specified in the program." — [dyld(1) man page source](https://github.com/apple-oss-distributions/dyld/blob/main/doc/man/man1/dyld.1)

## 3. Q1: Does `DYLD_INSERT_LIBRARIES=… %command%` reach the game?

**Valve's position.** Steamworks requires `disable-library-validation` ("allows loading the Steamworks SDK library and overlay library") and `allow-dyld-environment-variables` ("enables the overlay library to be injected into the game process"). — [Steamworks: Platforms, macOS entitlements](https://partner.steamgames.com/doc/store/application/platforms). So Steam itself delivers a `DYLD_INSERT_LIBRARIES` value into the game process on every launch.

**What `steamclient.dylib` does.** This is my static reading of the arm64 slice in `~/Library/Application Support/Steam/Steam.AppBundle/Steam/Contents/MacOS/steamclient.dylib`. It is an inference from disassembly, not a Valve document.

- **Launch options are parsed by Steam itself, not by a shell.**
  - `LaunchOptions` is read and searched for `%command%` (`V_stristr`), then split with `V_ParseShellCommandLine` into an argv vector.
  - `/bin/sh -c` appears only in an unrelated `CProcessWorkItem` path.
  - Whether a leading `VAR=value` token becomes an environment assignment (as on Linux, where Steam uses a shell) or is treated as argv[0] could not be determined statically.
- **Steam merges, rather than overwrites, `DYLD_INSERT_LIBRARIES`.**
  - The env-building code joins `<steam>/steamloader.dylib` and `gameoverlayrenderer.dylib` with `:`. The overlay is skipped if `SUPPRESS_STEAM_OVERLAY` is set.
  - It writes the result into `DYLD_INSERT_LIBRARIES` through an `environmenthelpers.cpp` setter with policy 3 and separator `':'`, which is an append/prepend-style policy.
  - It also writes the same value into **`STEAM_DYLD_INSERT_LIBRARIES`** with policy 0 (plain set).
  - The likely purpose of the `STEAM_` copy is to let a wrapper script restore the overlay after SIP purges `DYLD_*` (inference).
  - On arm64, `steamloader.dylib` is a stub: its only symbol is `_stub_entry_SteamLoader`, which is just `ret`.
- **There are two spawn paths:** `posix_spawn` (with `posix_spawnattr_setbinpref_np`), and `NSWorkspace` launch with `NSWorkspaceLaunchConfigurationArguments` and `NSWorkspaceLaunchConfigurationEnvironment`. A `.app` suffix check chooses between them.
- **Steam launches Hades II by its `.app` path.** From `logs/gameprocess_log.txt`:

  ```
  '…/Hades II/./Hades II.app' /steampowered /VerboseScriptLogging=false /DebugKeysEnabled=false …
  ```

  So the game gets those arguments. A wrapper must forward them, and must resolve `Contents/MacOS/Hades II` if `%command%` expands to the bundle path.
- **Architecture.** Steamworks says "applications that are launched through an app bundle on Apple Silicon devices will launch the best architecture available… whereas direct binary launches will use the same architecture as the Steam process (currently x86_64)." — [Steamworks: Uploading to Steam](https://partner.steamgames.com/doc/sdk/uploading). Hades II is arm64-only, so a wrapper script or binary could end up under Rosetta while the game it `exec`s is arm64. `steam_osx` is now universal, so "currently x86_64" may be out of date.

**Field evidence.** The lovely-injector README (macOS install): "Note: You cannot run your game through Steam on Mac due to a bug within the Steam client." Its users run `run_lovely_macos.sh` from Terminal instead. — [lovely-injector README](https://github.com/ethangreen-dev/lovely-injector). This is secondary, but it is the closest real-world precedent: the same `DYLD_INSERT_LIBRARIES` technique on a Steam Mac game.

**Conclusion.** dyld *will* honour `DYLD_INSERT_LIBRARIES` once it reaches the game process. Whether a user-typed value in Steam launch options gets there, and what happens to it relative to Steam's own value, is unproven and likely flaky. A Terminal/launcher-script path (set the var, `exec "…/Contents/MacOS/Hades II"`) works as far as dyld is concerned, but it bypasses Steam's own launch.

## 4. Q2: `@rpath` dylib proxy with `LC_REEXPORT_DYLIB`

**Mechanism.**

- The main binary's rpaths are `/usr/lib/swift`, `@executable_path/../Frameworks`, `@executable_path`.
- We would replace `Frameworks/<lib>.dylib` with our own dylib and move the original to a new name (e.g. `<lib>.orig.dylib`).
- Our dylib keeps the same install name, links the original with `-reexport_library`, which emits `LC_REEXPORT_DYLIB`, and declares `current_version`/`compatibility_version` ≥ the original's.
- Its `__attribute__((constructor))` runs before the game's `main`.
- This is the macOS analogue of Hell2Modding's `d3d12.dll` proxy, which loads the real DLL from System32 and forwards to it ([Hell2Modding `src/dll_proxy/dll_proxy.cpp:67-72`](../../../../Hell2Modding/src/dll_proxy/dll_proxy.cpp)).

**Signature impact.**

- *Main executable:* unchanged, so its embedded signature stays valid. Its cdhash and DR are unchanged.
- *Our proxy:* must be signed. `ld`'s automatic ad-hoc signature is enough because library validation is disabled.
- *Bundle seal:* the `CodeResources` cdhash for the replaced file will no longer match. That is moot, because the seal already fails (section 1) and launch doesn't check it.
- *Hardened runtime:* the main binary still runs hardened. Our dylib inherits its entitlements. `allow-unsigned-executable-memory` is present, which should help inline hooking; the hooking ticket should confirm that.

**Candidates.** Measured with `nm -gU` for exports and `nm -um "MacOS/Hades II"` for imports.

| dylib | arch | exports | symbols game imports | last changed (mtime) | notes |
|---|---|---|---|---|---|
| **libsdkencryptedappticket.dylib** | i386/x86_64/arm64 | **12** | **0** | Aug 13 (not in Oct 11 update) | Linked but unused. Only the main binary references it. Smallest surface. |
| libsteam_api.dylib | x86_64/arm64 | 1,064 | 8 (`SteamAPI_*`, `SteamInternal_*`) | Oct 11 (same as game binary) | Install name is `@loader_path/libsteam_api.dylib`. Gets updated with the game. |
| libBink2MacArm64.dylib | arm64 | 0 via `nm -gU` (stripped/other) | 10 | Aug 13 | Hell2Modding hooks Bink; avoid touching it. |
| libfmodstudio / libfmod | x86_64/arm64 | 397 / 1,194 | 47 / 26 | May 28 2026 | fmodstudio depends on fmod. Large surface. |
| SDL2.framework | arm64 | 837 | 40 | Aug 13 | Framework layout (`Versions/A/SDL2`). Not hardened-runtime flagged. Bigger blast radius. |
| libEOSSDK-Mac-Shipping | x86_64/arm64 | 625 | 48 | Aug 13 | 45 MB. Weak deps on libogg/libvorbis. |

**"Loaded early" is not a differentiator.** dyld maps and binds every non-weak dependency of the main executable before it runs any initializer, and every dependency's initializers run before `main`. In load-command order `libfmodstudio` comes first and `libsteam_api` last; the constructor of any of these runs before game code. Pick on surface and update churn instead. That points to **`libsdkencryptedappticket.dylib`**. Because the game imports nothing from it, a proxy that fails to re-export something still can't break the game; re-export anyway for safety.

## 5. Q3: Adding `LC_LOAD_DYLIB` to the main binary

- **Header space exists.** The header is 32 bytes and `sizeofcmds` is 7,112, so the load commands end at file offset 7,144; `__text` starts at 7,320. That leaves **176 bytes** free, enough for one `LC_LOAD_DYLIB` such as `@executable_path/../Frameworks/libh2macos.dylib` (≈64 bytes). Tools: `insert_dylib`, `optool`, or a few lines of our own.
- **Signature.** Any byte change to the executable invalidates its embedded CodeDirectory, and on Apple silicon the kernel then kills it. It must be re-signed: `codesign -f -s - -o runtime --entitlements <extracted.plist> "Hades II"`, or `--preserve-metadata=entitlements,flags,runtime`. Ad-hoc is acceptable, per the Big Sur notes above. The new cdhash means a new designated requirement. Anything keyed to the old cdhash, such as TCC grants or keychain ACLs, is reset.
- **Alternative with the same cost:** an `LC_DYLD_ENVIRONMENT` command (`DYLD_INSERT_LIBRARIES=@executable_path/…`). It is honoured only when AMFI grants `allowEmbeddedVars` (dyld source above). That flag is probably granted under this entitlement, but it's unverified.
- **Durability.** This is the worst option of the three. The main binary changes with every game update (mtime Oct 11, matching the last update), so each update wipes the patch, and verify always restores it.

## 6. Q4: What Steam overwrites, per option

**Primary source (Valve):**

- "SteamPipe has an efficient patching algorithm based on binary deltas, only changing the modified portions… those new chunks are the only pieces a client must download to update their game."
- Files flagged `userconfig` in a depot "cannot be overridden by an update, and it won't trigger a verification error." By implication, ordinary depot files *are* overwritten on mismatch.
- Source: [Steamworks: Uploading to Steam](https://partner.steamgames.com/doc/sdk/uploading).

I found no Valve document that says what verify or update does with files that aren't in the depot manifest. It is widely reported that they are left alone, which is how Windows mod loaders like Hell2Modding's `d3d12.dll` survive. Treat it as likely but unverified on Mac.

| option | game update | "Verify integrity of game files" |
|---|---|---|
| `DYLD_INSERT_LIBRARIES` (launch options or launcher script), dylib outside the bundle or as an extra file | Untouched. | Untouched (dylib not in manifest). |
| Proxy `libsdkencryptedappticket.dylib` + renamed original | Overwritten only if Valve ships a new version of that file. It was unchanged in the Oct 11 update. Expect rare breakage. | **Restored to Valve's file**, so the proxy is gone; the `.orig` copy is left as an extra file. The user must reinstall the proxy. |
| Proxy `libsteam_api.dylib` | Likely overwritten on most updates (changed Oct 11 with the binary). | Restored, as above. |
| `LC_LOAD_DYLIB` / `LC_DYLD_ENVIRONMENT` patch of `MacOS/Hades II` | **Overwritten on every update** (binary changes each build). | Restored. |
| Extra files added to `Contents/Frameworks` or `Contents/MacOS` | Left in place (expected). | Left in place (expected). |

Caveat: with binary-delta patching, how Steam handles a locally modified file it then needs to patch is not documented. It probably re-downloads the whole file after the chunk hashes mismatch. Either way the modification is lost.

## 7. Q5: Quarantine, Gatekeeper, and adding files to the bundle

- **Adding files does not invalidate anything that is currently valid.** The bundle-level seal already fails (section 1). Apple's bundle layout puts dylibs in `Contents/Frameworks/` and the main executable and helper tools in `Contents/MacOS/` ([Apple: Placing content in a bundle](https://developer.apple.com/documentation/bundleresources/placing-content-in-a-bundle)). An extra file in either folder is just one more "modified resource". Only editing an existing Mach-O matters, since its own embedded signature is checked when its pages are loaded.
- **Steam-installed files are not quarantined.** They carry `com.apple.provenance`, not `com.apple.quarantine`, so Gatekeeper does not assess the game at launch. Ad-hoc code "cannot pass through Gatekeeper" (Big Sur notes), and that doesn't matter here.
- **Our dylib *will* be quarantined if the user downloads it in a browser.** "If Safari downloads a zip archive, it quarantines that archive… setting the `com.apple.quarantine` extended attribute… running a quarantined app always invokes Gatekeeper… The system may run Gatekeeper at other times as well. The exact circumstances… is not documented and changes over time." — [Apple DTS: Resolving Trusted Execution Problems](https://developer.apple.com/forums/thread/706442). Archive Utility passes the attribute on to the extracted files. Apple has no primary doc on exactly when a quarantined *dylib* loaded into an already-trusted process is blocked. The common user-facing fix is `xattr -d com.apple.quarantine <dylib>`, or "Open Anyway" in Privacy & Security. The install doc should plan for that, and the prototype should test it.
- **Disabling library validation "makes it harder to pass Gatekeeper"** ([Apple DTS 706437](https://developer.apple.com/forums/thread/706437)). Irrelevant here, because the game isn't assessed.
- **App Management (macOS 13+)** is a TCC permission that blocks one app from modifying another app's bundle. I could not confirm from a primary source whether it covers an ad-hoc-signed, non-notarized app under `~/Library/Application Support/Steam`. A Terminal `cp` into the bundle might prompt. See WWDC22 session 10096, "What's new in privacy": https://developer.apple.com/videos/play/wwdc2022/10096/.

## Open questions for the prototype (need a live launch)

1. Does Steam honour `DYLD_INSERT_LIBRARIES=/abs/path.dylib %command%` in launch options on macOS? Check with a probe dylib that logs from its constructor. Also check whether the value replaces Steam's overlay entry or is merged with it (`:`).
2. Does `"/path/launch.sh" %command%` work? Specifically: what does `%command%` expand to (the `.app` path or `Contents/MacOS/Hades II`)? Does the script run under Rosetta? Does it get `STEAM_DYLD_INSERT_LIBRARIES`, so that it can re-add the overlay?
3. Does a proxy `libsdkencryptedappticket.dylib` (ad-hoc, `-reexport_library` to the renamed original) load and run its constructor with no prompts? Check that Steam's overlay still works.
4. Does a quarantined proxy or inserted dylib get blocked, and what dialog does the user see?
5. Does copying files into the bundle from Terminal trigger an App Management prompt?
6. After "Verify integrity of game files": is an extra file (`*.orig.dylib`, our dylib) left alone, and is the replaced dylib restored, as expected?
7. Is `LC_DYLD_ENVIRONMENT` honoured under this entitlement set? Only relevant if binary patching is ever considered.
