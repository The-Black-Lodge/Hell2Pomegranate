#!/bin/bash
# Builds the proxy libsdkencryptedappticket.dylib: probe code + re-export of the renamed original.
set -euo pipefail
cd "$(dirname "$0")"
GAME="${GAME:-$HOME/Library/Application Support/Steam/steamapps/common/Hades II/Hades II.app}"
ORIG_NAME=libsdkencryptedappticket.orig.dylib
mkdir -p build
SRC="$GAME/Contents/Frameworks/$ORIG_NAME"
[ -f "$SRC" ] || SRC="$GAME/Contents/Frameworks/libsdkencryptedappticket.dylib"
# Link stub: an arm64 copy of the original whose install name points at the renamed file next to the proxy.
lipo "$SRC" -thin arm64 -output build/link-stub.dylib
install_name_tool -id "@loader_path/$ORIG_NAME" build/link-stub.dylib 2>/dev/null
clang -arch arm64 -mmacosx-version-min=11.0 -dynamiclib -O2 -Wall \
  -install_name @rpath/libsdkencryptedappticket.dylib -compatibility_version 1.0.0 -current_version 1.0.0 \
  -Wl,-reexport_library,build/link-stub.dylib \
  -o build/libsdkencryptedappticket.dylib probe.c
codesign -f -s - build/libsdkencryptedappticket.dylib
echo "built build/libsdkencryptedappticket.dylib"
otool -L build/libsdkencryptedappticket.dylib
