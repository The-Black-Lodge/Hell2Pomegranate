# Third-party notices for Hell2Pomegranate

This folder goes with every dylib release. h2macmods keeps these files after it installs Hell2Pomegranate.

## Hell2Pomegranate own code

- `../LICENSE` — MIT, Copyright (c) 2026 Jen Guerra

## Source notices that must stay in the tree

| File | What |
|---|---|
| `BepInEx-MIT.txt` | BepInEx (MIT, Copyright (c) 2018 Bepis) |
| `sol2_ImGui_Bindings-MIT.txt` | sol2_ImGui_Bindings (MIT, Copyright (c) 2020 MSeys) |
| `toml.lua-MIT.txt` | LebJe toml.lua 0.4.0 (also in `toml_lua.cpp`) |
| `xiaoxiao921.txt` | Credit for code used with permission from xiaoxiao921 |
| `frida-gum.txt` | Pin and license identity for the frida-gum devkit |
| `rust-std.txt` | Rust standard library license identity for lovely-lib builds |
| `../src/borrowed/rom/LICENSE` | ReturnOfModdingBase MIT |
| `../src/borrowed/h2m/LICENSE` | Hell2Modding MIT |
| `../src/lua/LICENSE-lua` | Lua license for shipped Lua sources |

## Built into the dylib (pinned in `cmake/deps.cmake`)

| Component | License label | Notes |
|---|---|---|
| frida-gum | wxWindows Library Licence | Prebuilt arm64 devkit; include its COPYING with each release build |
| Dear ImGui | MIT | Pinned commit in deps.cmake |
| SDL headers | zlib | Headers only; the game supplies SDL |
| Lua 5.2.2 sources | Lua license | Headers and restored libs only |
| sol2 | MIT | Header-only |
| AsyncLogger | MIT | xiaoxiao921 |
| nlohmann/json | MIT | |
| cpp-semver | MIT | |
| toml++ | MIT | |
| unordered_dense | MIT | |
| LPeg | MIT | xiaoxiao921 pin |
| LuaSocket | MIT | xiaoxiao921 pin |
| lovely-lib | MIT | Rust static lib; include Rust standard library notices from that toolchain |

A package license label alone is not enough. Before each release, compare the final dylib inputs with this list and stop if a notice is missing. `scripts/check-notices.sh` checks the required files in this folder.

The LGPL-related source package (frida-gum exact source plus rebuild files) is built with `scripts/make-lgpl-package.sh`. Pins live in `cmake/lgpl-sources.txt`. Each release folder should include `LGPL-SOURCE.txt` with an https Source line.
