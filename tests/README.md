# Tests

- `mods/`: test mods. Copy one into `~/Library/Application Support/h2macos/plugins/` and check the log.
  - `h2macos-LuaErrorTest`: Lua errors from the `rom.toml` binding (#19). Every call fails with a normal Lua error, and once a save is loaded the log must not contain the warning "a C++ exception ... is still registered as caught".
  - `h2macos-DrawTest`: the `rom.data` draw functions and `rom.gpk` (#21, #30, #32). Its "DrawTest" overlay window works on Melinoe's staff by default. With the staff equipped: Hide/Show mesh (`draw_set_mesh_visible`) and Hide/Show entry (`draw_set_visible`) must remove and restore it; Pool stats (`draw_dump_pool_stats`) and Populate textures (`draw_populate_entry_textures`) log their results; Decompress gpk (`rom.gpk.decompress_file`) writes the game's DiscoBall model as `.gr2` files under `plugins_data/h2macos-DrawTest/gpk`.
  - `h2macos-SocketTest`: LuaSocket (#25). Start `nc -l 127.0.0.1 47123` before launching the game; once the mods load, nc prints "h2macos SocketTest: LuaSocket 3.1.0, time ...", and the log shows each `require` succeeding.
