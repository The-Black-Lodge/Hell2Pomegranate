#!/bin/bash
# Installs build/libsdkencryptedappticket.dylib in the game, for development. See game-files.sh for the checks.
# Every file is copied and checked first, then renamed into place, so the game always has its active library.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/game-files.sh

BUILD="$PWD/build/$NAME.dylib"
is_file "$BUILD" || stop "There is no build. Build Hell2Pomegranate first."
check_start
! is_right "$BUILD" || stop "The build is the game library, not Hell2Pomegranate."

# Keep the right original, and whatever the renamed file is now. Neither one is ever replaced in the backup.
save_original "$RIGHT"
RIGHT="$SAVED/$(sha "$RIGHT").dylib"
[ ! -e "$ORIG" ] || save_original "$ORIG"

copy_beside "$BUILD" "$ACTIVE"
NEW="$COPY"
BUILD_SHA="$(sha "$NEW")"
# Save this first, so the file can be recognized even if the script stops just after it's in place.
/usr/bin/grep -qxF "$BUILD_SHA" "$BUILDS" 2>/dev/null || echo "$BUILD_SHA" >> "$BUILDS"
is_build "$NEW" || stop "The script cannot record the new build."

if ! is_right "$ORIG"; then
	copy_beside "$RIGHT" "$ORIG"
	is_right "$COPY" || stop "The copy of the original is not correct."
	check_again
	mv -f "$COPY" "$ORIG"
fi
is_right "$ORIG" || stop "The renamed original is not correct."
check_again
mv -f "$NEW" "$ACTIVE"

if [ "$(sha "$ACTIVE")" != "$BUILD_SHA" ] || ! is_right "$ORIG"; then
	echo "The installation is not correct. Do not start the game. Use the Steam file check." >&2
	exit 1
fi
echo "Installed Hell2Pomegranate. The original is $ORIG. There is also a copy in $SAVED."
