# Which injection mechanism does h2macos v1 use?

Type: prototype
Status: resolved
Blocked by: 01

## Question

Using the [injection facts](../research/injection-facts.md) (lead candidate: an `@rpath` proxy of `libsdkencryptedappticket.dylib`; also work through its 7 open questions for this prototype, e.g. whether Steam launch options pass `DYLD_INSERT_LIBRARIES` through, what `%command%` expands to, quarantine behaviour, and what verify actually restores), build a throwaway "hello" dylib and try the viable mechanisms against the real game (proxy `@rpath` dylib re-exporting the original, `DYLD_INSERT_LIBRARIES` from Steam launch options, and anything else research surfaced). Pick the v1 mechanism, and the fallback if there is one, based on what loads, how early it runs relative to `sgg::App::Initialize`, and what survives a Steam update and file verification. While the hello dylib is loaded, also verify the [hooking research](../research/arm64-hooking.md) assumptions: frida-gum can patch game code by remapping pages without the process being killed for code signing, `MAP_JIT` fails as expected, and frida-gum's bundled GLib/Capstone don't clash with anything the game loads. Link the prototype and record the decision as an ADR.

## Answer

**Proxy `libsdkencryptedappticket.dylib` that re-exports the renamed original.** It works: launched through Steam on 2026-11-28, the probe's constructor ran inside the game, the game stayed alive past +60 s and reached the main menu with no crash. Success criterion (set by the user): the loader loads without the game crashing. Met.

Also observed: `MAP_JIT` **succeeds** in the game process (contradicting the hooking research's prediction), as does anonymous RW→RX `mprotect`. No permission prompt when copying into the bundle. Steam still injects its own overlay libraries via `DYLD_INSERT_LIBRARIES`.

Not done here, moved elsewhere: frida-gum patching of game code under code-signing enforcement (now part of the overlay prototype), Steam launch-options fallback, and what "Verify integrity" restores (see map fog).

Decision: [ADR 0001](../../../docs/adr/0001-load-via-proxy-dylib.md). Prototype: `prototypes/09-injection/`.
