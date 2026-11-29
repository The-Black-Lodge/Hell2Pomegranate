#!/bin/bash
# Installs the proxy into the game bundle. Keeps the original as *.orig.dylib (and a backup copy).
# Replaces via a new file + rename, so a running game's mapped copy is never modified in place.
set -euo pipefail
cd "$(dirname "$0")/.."
FW="${GAME:-$HOME/Library/Application Support/Steam/steamapps/common/Hades II/Hades II.app}/Contents/Frameworks"
BACKUP="$HOME/Library/Application Support/h2macos/backup"
mkdir -p "$BACKUP"
if pgrep -qf "Hades II.app/Contents/MacOS/Hades II"; then
  echo "Hades II is running; quit it first." >&2; exit 1
fi
if [ ! -f "$FW/libsdkencryptedappticket.orig.dylib" ]; then
  cp -p "$FW/libsdkencryptedappticket.dylib" "$BACKUP/libsdkencryptedappticket.dylib"
  mv "$FW/libsdkencryptedappticket.dylib" "$FW/libsdkencryptedappticket.orig.dylib"
fi
cp build/libsdkencryptedappticket.dylib "$FW/.libsdkencryptedappticket.dylib.new"
mv -f "$FW/.libsdkencryptedappticket.dylib.new" "$FW/libsdkencryptedappticket.dylib"
echo "installed proxy; original at $FW/libsdkencryptedappticket.orig.dylib, backup in $BACKUP"
