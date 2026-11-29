# ImGui on the Mac build: frame, hook points, input

Research for [issue 08](https://github.com/The-Black-Lodge/h2macos/issues/9). Static analysis of the Steam Mac build (1.143476) with `otool -ov`, `otool -tV`, `nm` and `otool -L`. Nothing was launched or modified. Addresses are from this build and will move between builds.

## TL;DR

- The game is built on **The Forge** (ConfettiFX), running its macOS app shell: `ForgeApplication : NSApplication`, `ForgeNSWindow`, `ForgeMTLView : NSView` backed by a raw **`CAMetalLayer`**, plus `GameController`, `MetalKitApplication` and `AppDelegate`. **No `MTKView` is used.** The binary imports no MetalKit symbol and has no `MTKView` class ref. "MetalKitApplication" is just The Forge's name for its loop object.
- **There are two threads.** The **main thread** runs a hand-rolled event loop in `-[AppDelegate applicationDidFinishLaunching:]` and calls `-[GameController draw]` → `sgg::IrisApp::Update` → `sgg::App::Update` (where `SDL_PollEvent` is called) and `sgg::App::Draw`, which records render commands. A **`RenderThread`** (named with `pthread_setname_np`) runs a lambda in `sgg::IrisApp::Init` that does `nextDrawable` → `sgg::RenderCommands::Run` → `presentDrawable:` → `commit`. The main frame is one command buffer and the present goes on that same buffer.
- **Best render hook: swizzle `presentDrawable:` on the concrete `MTLCommandBuffer` class.** When it is called, the game has ended all its encoders but has not committed. We encode one extra `MTLLoadActionLoad` pass onto the drawable's texture in the same command buffer, then call the original. This is a pure ObjC runtime hook with no patching of `__TEXT`.
- **Input already flows through SDL.** The game's NSEvent loop drains every event *except* KeyDown/KeyUp/FlagsChanged (mask `~0x1c00`), which it leaves for SDL's pump inside `SDL_PollEvent`. Mouse events reach SDL through its responder-chain listener. So interposing **`SDL_PollEvent`** sees keys, text, mouse motion, buttons and wheel as SDL events. The game reads **mouse buttons and position from `SDL_GetMouseState`**, not from events, so blocking the mouse means interposing that as well. Gamepads are polled with `SDL_GameController*` calls.
- **Build ImGui frames on the main thread, render them on the render thread**, the same split Hell2Modding uses on Windows: build the frame in a script-update hook, keep an `ImDrawDataSnapshot`, and render in Present. `imgui_impl_sdl2` + `imgui_impl_metal` fit with small adjustments (framebuffer scale, cursor, Metal `NewFrame` on the render thread).

## 1. How the game builds and presents a frame

### App shell (The Forge)

ObjC classes defined in the binary (`otool -ov`, `__objc_classlist`):

| Class | Super | Notable methods |
|---|---|---|
| `ForgeApplication` | `NSApplication` | `sendEvent:` |
| `ForgeNSWindow` | `NSWindow` | window/rect helpers |
| `ForgeMTLView` | `NSView` (conforms `NSWindowDelegate`) | `initWithFrame:device:display:hdr:vsync:`, `metalLayer`, `setDrawableSize:`, `getFrameForTime:`, window-delegate callbacks, `mouseEntered:`/`mouseExited:`. **No** `keyDown:`/`mouseDown:` |
| `GameController` | `NSObject <RenderDestinationProvider>` | `draw`, `didResize:`, ivars `_device`, `_application` |
| `MetalKitApplication` | `NSObject` | `update`, `drawRectResized:`, `onFocusChanged:`, `shutdown` |
| `AppDelegate` | `NSObject` | `applicationDidFinishLaunching:`, `shouldRun`, `launchBugReporter` |
| plus Swift `RestClient`, `BugReporterInterface`, `BugReporterWindowDelegate`, `Backtrace` | | bug reporter UI (the SwiftUI link is for this, not for the game view) |

These match The Forge's upstream macOS shell almost name for name:
- [`Common_3/OS/Darwin/macOSBase.mm`](https://github.com/ConfettiFX/The-Forge/blob/master/Common_3/OS/Darwin/macOSBase.mm): `ForgeApplication sendEvent:` re-routes KeyUp. `GameController draw` → `[_application update]`. `MetalKitApplication update` → `pApp->Update(dt); pApp->Draw();`.
- [`Common_3/OS/Darwin/macOSWindow.mm`](https://github.com/ConfettiFX/The-Forge/blob/master/Common_3/OS/Darwin/macOSWindow.mm): `ForgeMTLView initWithFrame:...` creates `[CAMetalLayer layer]`, sets `framebufferOnly = YES`, `pixelFormat = hdr ? RGBA16Float : BGRA8Unorm`, `contentsScale = backingScaleFactor`, optional `displaySyncEnabled = vsync`, then `self.layer = metalLayer`. `getFrameForTime:` is the leftover CVDisplayLink path. The game imports no `CVDisplayLink*`, so that path is dead.
- [`Common_3/OS/Darwin/macOSAppDelegate.m`](https://github.com/ConfettiFX/The-Forge/blob/master/Common_3/OS/Darwin/macOSAppDelegate.m) has two loop modes: `DISPATCH_APPROACH` and `LOOP_IN_FINISH_LAUNCHING`.

### Main loop (main thread)

SGG uses a `LOOP_IN_FINISH_LAUNCHING`-style loop gated by `shouldRun`. From the disassembly of `-[AppDelegate applicationDidFinishLaunching:]` at `0x100237bec`:

```
while ([self shouldRun]) {
  @autoreleasepool {
    while ((e = [NSApp nextEventMatchingMask:~0x1c00   // x2 = -0x1c01
                                  untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES]))
      [NSApp sendEvent:e];
    [gameController draw];
  }
}
```

`~0x1c00` clears bits 10, 11 and 12, which are `NSEventTypeKeyDown`, `NSEventTypeKeyUp` and `NSEventTypeFlagsChanged`. The game's loop deliberately leaves keyboard events in the queue for SDL (see section 3).

`[GameController draw]` → `[MetalKitApplication update]` → `sgg::IrisApp::Update(float)` (`0x1000bd928`). That function calls, in order: Steam/EOS ticks, `CursorManager::Update`, `setDrawableSize:` on resize, **`sgg::App::Update(float)`** (`0x100320428`, which contains the only `SDL_PollEvent` call site), `RenderCommands::WaitCanWrite`, then **`sgg::App::Draw(float)`** (`0x1003237a8`), which records the frame's render commands. `sgg::IrisApp::Draw()` is an empty `ret`.

### Render thread

`sgg::IrisApp::Init` (`0x1000b9700`) creates an `eastl::function` lambda (`IrisApp::Init()::$_0`, invoker at `0x1000be7f0`). The lambda:
1. calls `pthread_setname_np("RenderThread")`, then loops on a `ConditionVariable::Wait`.
2. per frame: `[[view layer] setDisplaySyncEnabled:]` when the vsync setting changed, then **`[[view layer] nextDrawable]`** (`0x1000beab8`) and `drawable.texture`.
3. `dispatch_semaphore_wait` ×2 (frames-in-flight throttle), resource/buffer housekeeping.
4. `beginCmd(cmd)` **once** → `sgg::RenderCommands::Run()` (replays what `App::Draw` recorded) → `util_end_current_encoders(cmd)`.
5. `[cmdBuf addCompletedHandler:^{…}]` → **`[cmdBuf presentDrawable:drawable]`** (`0x1000bf25c`) → **`[cmdBuf commit]`** (`0x1000bf2bc`). This is The Forge's `queuePresent`, inlined. A non-present branch calls `queueSubmit` instead.

So: **one `MTLCommandBuffer` carries the whole frame and its present.** Other command buffers exist (`commandBufferWithUnretainedReferences` + `commit` + `waitUntilCompleted` in resource-upload and setup paths, `beginCmd`/`queueSubmit` elsewhere), but they never present. The layer's `maximumDrawableCount` is never set, so it keeps the Apple default of 3 ([CAMetalLayer.maximumDrawableCount](https://developer.apple.com/documentation/quartzcore/cametallayer/maximumdrawablecount)). `setFramebufferOnly:` is toggled at runtime (`0x1000bf680`), probably for screenshots.

`sgg::ConfigOptions::DisableRenderThread` exists. With it set, the same work probably runs on the main thread, so any hook must not assume which thread presents.

### SDL's role

SDL does **not** own the window. `IrisApp::Init` calls `SDL_VideoInit`, then **`SDL_CreateWindowFrom(<ForgeNSWindow>)`**, then sets the hint `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1` and calls `SDL_Init(0x7200)` (GAMECONTROLLER|JOYSTICK|HAPTIC|EVENTS). Later it sets `SDL_MOUSE_FOCUS_CLICKTHROUGH=1`, sets the PS4/PS5 rumble hints and calls `SDL_ShowCursor(0)`. The game draws its own cursor (`sgg::CursorManager`) and sometimes calls `[[NSCursor arrowCursor] set]` / `unhide` in `IrisApp::Update`.

SDL is 2.32.10 (`SDL2.framework` current version 3201.10.0). In [`SDL_cocoawindow.m` @ release-2.32.10](https://github.com/libsdl-org/SDL/blob/release-2.32.10/src/video/cocoa/SDL_cocoawindow.m), `Cocoa_CreateWindowFrom` → `SetupWindowData` → `-[Cocoa_WindowListener listen:]`. Because the window already has a delegate, `listen:` observes window notifications. It also inserts itself as `nextResponder` of both the window and the content view (`[window setNextResponder:self]`, `[view setNextResponder:self]`).

## 2. Hook points for drawing the overlay

| Option | When it fires | Pros | Cons |
|---|---|---|---|
| **A. Swizzle `-presentDrawable:` on the concrete command-buffer class** (recommended) | RenderThread, once per frame, after `util_end_current_encoders`, before `commit` | Same command buffer as the game frame, so GPU ordering is free and no extra sync is needed. The drawable is the argument. Pure ObjC runtime (`method_setImplementation` / `class_replaceMethod`), no `__TEXT` patching. Survives game updates that move code. | `MTLCommandBuffer` is a protocol and the concrete class is private and driver-specific (for example an AGX class, or `MTLDebugCommandBuffer` under API validation). Find it at runtime: `[[[MTLCreateSystemDefaultDevice() newCommandQueue] commandBuffer] class]`, also check `commandBufferWithUnretainedReferences`, and swizzle the class that implements the selector. Must filter to the game layer's drawable, because other users (Steam overlay, Bink, bug reporter) could present too. The `presentDrawable:atTime:` and `afterMinimumDuration:` variants are unused by the game but cheap to cover. |
| B. Swizzle `-[CAMetalLayer nextDrawable]` | RenderThread, start of frame | Public class (`CAMetalLayer` is imported by the game). Easy way to capture `layer`, `device`, `pixelFormat` and `drawableSize`, and to remember "the game's drawable". | Fires *before* the game draws, so the overlay would be overwritten. Use it only as a companion to A, to identify the game layer. |
| C. `MTKView` draw / `drawInMTKView:` | n/a | none | **Not applicable:** the game has no `MTKView`. |
| D. Swizzle `-[GameController draw]` / `-[MetalKitApplication update]` | Main thread, wraps one whole game tick (input, Lua, record) | Pure ObjC. A natural **main-thread frame hook for building ImGui frames** (see section 4). | Not a render hook: the main thread never touches the drawable. |
| E. Inline-hook a game function (`queueSubmit`, `RenderCommands::Run`, the render lambda) | RenderThread | Full control | Needs writable `__TEXT` patching (a separate hooking ticket). `queuePresent` is inlined into the lambda, so there is no clean symbol. Breaks on every game update. |
| F. Hook `-[CAMetalDrawable present]` | After scheduling | none | Too late: the command buffer is already committed. |

**Recommendation: use A, with B to identify the layer.** In the A hook:

```objc
// on presentDrawable:(id<CAMetalDrawable>)d of cmdBuf
if (d.layer == g_gameLayer && overlayHasDrawData) {
  MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
  rp.colorAttachments[0].texture     = d.texture;
  rp.colorAttachments[0].loadAction  = MTLLoadActionLoad;
  rp.colorAttachments[0].storeAction = MTLStoreActionStore;
  ImGui_ImplMetal_NewFrame(rp);                  // sets pipeline key (pixel format etc.)
  id<MTLRenderCommandEncoder> enc = [cmdBuf renderCommandEncoderWithDescriptor:rp];
  ImGui_ImplMetal_RenderDrawData(snapshotDrawData, cmdBuf, enc);
  [enc endEncoding];
}
orig(self, _cmd, d);
```

`framebufferOnly = YES` still allows the drawable's texture as a render-target attachment ([CAMetalLayer.framebufferOnly](https://developer.apple.com/documentation/quartzcore/cametallayer/framebufferonly)). Pixel format is `BGRA8Unorm`, or `RGBA16Float` when HDR is on, in which case ImGui colours land in EDR/linear space. Read `layer.pixelFormat` rather than assuming. The `presentDrawable:` API is documented at [MTLCommandBuffer.present(_:)](https://developer.apple.com/documentation/metal/mtlcommandbuffer/present(_:)): it registers the drawable to present once the command buffer is scheduled, which is why encoding before calling the original is valid.

## 3. Feeding input to ImGui and blocking it from the game

### How input actually reaches the game

- **Keyboard and text:** the AppDelegate loop skips key events (mask above). They are dequeued by SDL's `Cocoa_PumpEventsUntilDate` inside `SDL_PollEvent`, which calls `Cocoa_DispatchEvent` → `Cocoa_HandleKeyEvent`. That happens because `NSApp` is `ForgeApplication` rather than `SDLApplication`, so `s_bShouldHandleEventsInSDLApplication` stays false ([`SDL_cocoaevents.m`](https://github.com/libsdl-org/SDL/blob/release-2.32.10/src/video/cocoa/SDL_cocoaevents.m) `Cocoa_RegisterApp`, `Cocoa_PumpEventsUntilDate`). The listener's own `keyDown:`/`keyUp:` are no-ops. The game consumes `SDL_KEYDOWN` (0x300), `SDL_KEYUP` (0x301), `SDL_TEXTINPUT` (0x303) and `SDL_KEYMAPCHANGED` (0x304) in `App::Update`'s `SDL_PollEvent` switch, mapping `SDL_Scancode` to `sgg::KeyboardButtonId`.
- **Mouse:** the game loop dequeues mouse events and `[NSApp sendEvent:]` routes them through `ForgeMTLView`, which has no mouse handlers, to its `nextResponder`, SDL's `Cocoa_WindowListener` (`mouseDown:`, `mouseMoved:`, `scrollWheel:` and so on). So SDL still generates `SDL_MOUSEMOTION`/`BUTTON`/`WHEEL` events. **The game only consumes `SDL_MOUSEWHEEL` (0x403) from events.** It reads position and the 5 button bits from **`SDL_GetMouseState`** once per `App::Update` (`0x1003217ec`) and scales them by `backingScaleFactor`. `IrisApp::Update` also reads `mouseLocationOutsideOfEventStream` for its own cursor-lock logic.
- **Gamepad:** controller add/remove events (0x653/0x654/0x65b), plus polling with `SDL_GameControllerUpdate` ×2, `SDL_GameControllerGetButton`, `SDL_GameControllerGetAxis` and `SDL_JoystickGetButton`.
- **Not used:** `SDL_PeepEvents`, `SDL_WaitEvent*`, `SDL_GetKeyboardState`, `SDL_AddEventWatch`/`SDL_SetEventFilter` (none are imported). The full SDL import list is 39 functions.

### Recommended: interpose SDL imports of the main binary

The game binary uses classic `LC_DYLD_INFO_ONLY` binds, not chained fixups, so two routes work:
- a `__DATA,__interpose` tuple in our `DYLD_INSERT_LIBRARIES` dylib ([`dyld-interposing.h`](https://github.com/apple-oss-distributions/dyld/blob/main/include/mach-o/dyld-interposing.h)). dyld does not apply an image's interposing to calls made from that same image, so our ImGui backend still calls the real SDL.
- [fishhook](https://github.com/facebook/fishhook)-style rebinding of the game image's symbol pointers only. This is narrower: it leaves SDL's internal calls and other images alone. **Preferred.**

| Interpose | Purpose |
|---|---|
| `SDL_CreateWindowFrom` | capture the `SDL_Window*` for `ImGui_ImplSDL2_InitForMetal` (or call `SDL_GetKeyboardFocus()` later) |
| `SDL_PollEvent` | loop the real call, pass every event to `ImGui_ImplSDL2_ProcessEvent` and the toggle-key check. While the overlay is open and `io.WantCaptureKeyboard`/`WantCaptureMouse` is set, **swallow** key/text/wheel events and keep looping. Otherwise return the event to the game. |
| `SDL_GetMouseState` | when the overlay wants the mouse, return `0` buttons (and optionally a frozen position) so clicks don't reach the game |
| `SDL_GameControllerGetButton` / `GetAxis` / `SDL_JoystickGetButton` | optional: zero them when ImGui gamepad navigation is active. `imgui_impl_sdl2` 1.90.5 reads gamepads through these same functions, which is another reason to rebind only the game image. |

### Why NSEvent monitors don't fit

`+[NSEvent addLocalMonitorForEventsMatchingMask:handler:]` runs inside the app's event dispatch (`sendEvent:`) ([Apple docs](https://developer.apple.com/documentation/appkit/nsevent/addlocalmonitorforevents(matching:handler:))). For keyboard, SDL has already translated the event in `Cocoa_DispatchEvent` *before* it calls `[NSApp sendEvent:]`, so a monitor can watch keys but cannot block them from SDL. It could block mouse events (dispatched through `sendEvent:` before SDL's listener sees them), but the game polls `SDL_GetMouseState`, which reflects SDL's internal state. That leaves split, half-effective blocking. SDL interposition covers everything on one path. Monitors are unnecessary.

### Windows parity note

Hell2Modding on Windows does **not** block game input. `static_wndproc` always forwards to the original wndproc (`src/gui/renderer.cpp:264-291`). It only sets `io.MouseDrawCursor` and import-hooks `ClipCursor` while open (`src/gui/gui.cpp:543-640`). So blocking is an h2macos improvement and is optional for v1 parity.

## 4. Fit with `imgui_impl_metal` + `imgui_impl_sdl2`

The reference ImGui is 1.90.5 (`build/_deps/imgui-src/imgui.h:30`). Both backends are present.

**Threading model (mirrors Hell2Modding):** on Windows, ImGui frames are *built* in a detour of `sgg::ScriptManager::Update` under `lua_manager_extension::g_manager_mutex` (`src/gui/renderer.cpp:314-348, 693-695`). They are *rendered* in the swapchain Present hook from an `ImDrawDataSnapshot` behind `g_imgui_draw_data_mutex` (`renderer.cpp:991-1044`). On Mac:
- **Build** on the main thread: swizzle `-[GameController draw]` (option D) and, after the original returns, run `ImGui_ImplSDL2_NewFrame(); ImGui::NewFrame(); <mod callbacks>; ImGui::Render(); snapshot`, all under the Lua lock. Lua and `SDL_PollEvent` both live on this thread (assumed for Lua; confirm in the Lua runtime ticket).
- **Render** on RenderThread in the `presentDrawable:` hook from the snapshot (`try_lock`, reuse the last snapshot on contention, as Windows does).

**`imgui_impl_metal` caveats:**
- `ImGui_ImplMetal_Init(device)`: take the device from the layer captured in the `nextDrawable` swizzle, or `MTLCreateSystemDefaultDevice()`, which is the same device The Forge's `GameController init` uses.
- `ImGui_ImplMetal_NewFrame(rpd)` only stores a framebuffer descriptor and creates device objects (`imgui_impl_metal.mm:153-161`). Call it on the render thread inside the present hook, not in the main-thread frame build. Its first call creates the font texture (touches `io.Fonts`), so do the first init under the draw-data mutex, or create device objects up front on the main thread.
- `RenderDrawData` uses `addCompletedHandler` on the game's command buffer to recycle its vertex buffers. That is harmless.

**`imgui_impl_sdl2` caveats:**
- Use `ImGui_ImplSDL2_InitForMetal(window)` with the captured window. Init sets `SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH` (already "1" in the game) and `SDL_HINT_MOUSE_AUTO_CAPTURE=0`.
- `NewFrame` computes `DisplayFramebufferScale` from `SDL_GL_GetDrawableSize`, which is meaningless for a Metal window adopted with `SDL_CreateWindowFrom` (`imgui_impl_sdl2.cpp:713-722`). Overwrite `io.DisplayFramebufferScale` after it, using the last `drawable.texture` size / `SDL_GetWindowSize`. The game renders at its own `setDrawableSize:`, which may not equal points × backing scale.
- Cursor: the game hides the OS cursor and manages `NSCursor` itself. Set `io.MouseDrawCursor = true` (as Hell2Modding does) and `ImGuiConfigFlags_NoMouseCursorChange`, so the backend doesn't fight the game over `SDL_ShowCursor`/`SDL_SetCursor`.
- Text input works as-is: the game already receives `SDL_TEXTINPUT`, so SDL text input is on.

## Open risks

- The concrete command-buffer class can differ by GPU family or validation layer. Swizzle defensively (check `respondsToSelector:`, swizzle the implementing class, guard with "is this the game layer").
- The Steam overlay also injects into Mac games and hooks Metal presentation. Its interaction with our swizzle is untested.
- With the overlay open, the game's cursor lock (`App::UpdateCursorLock`, `setMousePositionRelative`) may warp the pointer. That is the Mac equivalent of the `ClipCursor` problem Hell2Modding patched. To be settled under "ImGui polish".
