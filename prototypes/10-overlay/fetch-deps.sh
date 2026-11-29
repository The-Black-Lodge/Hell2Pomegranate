#!/bin/bash
# Fetches third-party deps for the overlay prototype into deps/ (gitignored).
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p deps
FRIDA_VER=17.28.1
if [ ! -f deps/frida/libfrida-gum.a ]; then
  mkdir -p deps/frida
  curl -sfL "https://github.com/frida/frida/releases/download/$FRIDA_VER/frida-gum-devkit-$FRIDA_VER-macos-arm64.tar.xz" | tar -xJ -C deps/frida
fi
# ImGui 1.90.5: the version ReturnOfModdingBase's Lua bindings target.
if [ ! -d deps/imgui ]; then
  git clone -q --depth 1 --branch v1.90.5 https://github.com/ocornut/imgui.git deps/imgui
fi
# SDL 2.32.10 headers only (the game's SDL version); we never link SDL, the game provides it.
if [ ! -d deps/SDL2/include ]; then
  git clone -q --depth 1 --branch release-2.32.10 https://github.com/libsdl-org/SDL.git deps/SDL2 2>/dev/null
fi
echo "deps ready"
