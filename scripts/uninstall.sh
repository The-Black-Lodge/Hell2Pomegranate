#!/bin/bash
# Restores the original libsdkencryptedappticket.dylib.
set -euo pipefail
FW="${GAME:-$HOME/Library/Application Support/Steam/steamapps/common/Hades II/Hades II.app}/Contents/Frameworks"
if [ -f "$FW/libsdkencryptedappticket.orig.dylib" ]; then
  mv -f "$FW/libsdkencryptedappticket.orig.dylib" "$FW/libsdkencryptedappticket.dylib"
  echo "restored original"
else
  echo "nothing to restore (no .orig.dylib found)"
fi
