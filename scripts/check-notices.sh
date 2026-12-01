#!/bin/bash
# Stops if a required copyright or license notice is missing or does not match.
# Usage: scripts/check-notices.sh [ROOT]
# ROOT defaults to the repository root. Does not use the network or the game.
set -euo pipefail
ROOT="${1:-$(cd "$(dirname "$0")/.." && pwd -P)}"
fail=0
need() {
	local path="$1" text="${2:-}"
	if [ ! -f "$ROOT/$path" ] || [ -L "$ROOT/$path" ]; then
		echo "missing notice: $path" >&2
		fail=1
		return
	fi
	if [ -n "$text" ] && ! grep -qF -- "$text" "$ROOT/$path"; then
		echo "notice does not match: $path (expected text missing)" >&2
		fail=1
	fi
}

need LICENSE "Copyright (c) 2026 Jen Guerra"
need LICENSE "MIT License"
need notices/BepInEx-MIT.txt "Copyright (c) 2018 Bepis"
need notices/sol2_ImGui_Bindings-MIT.txt "Copyright (c) 2020 MSeys"
need notices/toml.lua-MIT.txt "Copyright (c) 2024 Jeff Lebrun"
need notices/xiaoxiao921.txt "xiaoxiao921"
need notices/THIRD_PARTY.md "frida-gum"
need notices/frida-gum.txt "wxWindows Library Licence"
need notices/frida-gum.txt "17.28.1"
need notices/frida-COPYING.txt "wxWindows Library Licence"
need notices/rust-std.txt "Rust standard library"
need notices/rust-std.txt "1.93.1"
need notices/rust-COPYRIGHT.txt "dual-licensed"
need notices/rust-LICENSE-MIT.txt "Permission is hereby granted"
need notices/rust-LICENSE-APACHE.txt "Apache License"
need src/borrowed/rom/LICENSE "MIT License"
need src/borrowed/h2m/LICENSE "MIT License"
need src/lua/LICENSE-lua ""
need src/borrowed/rom/lua/bindings/toml/toml_lua.cpp "Copyright(c) 2024 Jeff Lebrun"
need src/borrowed/h2m/lua_extensions/bindings/hades/tethers.hpp "Hell2Modding"
need src/borrowed/h2m/lua_extensions/bindings/hades/tethers.hpp "a800697"

if [ "$fail" -ne 0 ]; then
	echo "check-notices: failed" >&2
	exit 1
fi
echo "check-notices: ok"
