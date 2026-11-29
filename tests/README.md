# Tests

- `mods/`: test mods. Copy one into `~/Library/Application Support/h2macos/plugins/` and check the log.
  - `h2macos-LuaErrorTest`: Lua errors from the `rom.toml` binding (#19). Every call fails with a normal Lua error, and once a save is loaded the log must not contain the warning "a C++ exception ... is still registered as caught".
  - `h2macos-DrawTest`: `rom.data.draw_set_mesh_visible` (#21). Its "DrawTest" overlay window hides and shows one mesh, Melinoe's staff by default. With the staff equipped, Hide must remove it and its shadow, and Show must bring it back.
  - `h2macos-SocketTest`: LuaSocket (#25). Start `nc -l 127.0.0.1 47123` before launching the game; once the mods load, nc prints "h2macos SocketTest: LuaSocket 3.1.0, time ...", and the log shows each `require` succeeding.
