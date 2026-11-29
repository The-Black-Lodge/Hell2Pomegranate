# Where can h2macos draw ImGui and capture input in the Mac build?

Type: research
Status: resolved
Blocked by: none

## Question

On Windows, ImGui is drawn by hooking the DX12 swapchain and wndproc (`src/gui/renderer.cpp`, ReturnOfModdingBase `src/gui`). The Mac build uses Metal directly (`nextDrawable` / `presentDrawable:` via `objc_msgSend`, MetalKit and SwiftUI linked) and SDL2 for input (`SDL_PollEvent` imported from SDL2.framework).

Work out from the binary (disassembly, ObjC metadata, symbols) and Apple/ImGui docs:
- How the game builds and presents its frame (MTKView vs a raw `CAMetalLayer`, which thread, how many command buffers per frame).
- Candidate hook points for drawing an overlay: swizzling `-[CAMetalLayer nextDrawable]`, `-[MTLCommandBuffer presentDrawable:]`, `MTKView` draw, or a game function, plus the trade-offs of each.
- How to feed input to ImGui and block it from the game: interposing `SDL_PollEvent`/`SDL_PeepEvents`, or NSEvent monitors.
- Fit with ImGui's `imgui_impl_metal` + `imgui_impl_sdl2` backends.

Findings go in `../research/imgui-metal-sdl.md`.

## Answer

- The game uses The Forge's macOS shell: `ForgeMTLView` (NSView) backed by a raw `CAMetalLayer`, with no `MTKView`. The main thread runs an NSEvent loop and `-[GameController draw]` (input via `SDL_PollEvent`, Lua, recording the render commands). A `RenderThread` does `nextDrawable` → `RenderCommands::Run` → `presentDrawable:` + `commit` on one command buffer per frame.
- Render hook: swizzle `presentDrawable:` on the concrete `MTLCommandBuffer` class and encode a `LoadAction=Load` ImGui pass on `drawable.texture` before calling the original. Also swizzle `-[CAMetalLayer nextDrawable]` to identify the game layer. Build ImGui frames on the main thread after `-[GameController draw]` and render a snapshot in the present hook, the same split Hell2Modding uses.
- Input: everything reaches the game through SDL. The NSEvent loop leaves key events for SDL's pump, and mouse events go through SDL's responder-chain listener. Rebind the game image's `SDL_PollEvent` (feed and swallow), `SDL_GetMouseState` (the game polls buttons and position here) and `SDL_CreateWindowFrom` (to capture the window). NSEvent monitors can't block keys.
- Use `imgui_impl_sdl2` (`InitForMetal`) and `imgui_impl_metal` as-is, but override `DisplayFramebufferScale`, use `MouseDrawCursor`, and call `ImGui_ImplMetal_NewFrame` on the render thread.

Findings: [research/imgui-metal-sdl.md](../research/imgui-metal-sdl.md)
