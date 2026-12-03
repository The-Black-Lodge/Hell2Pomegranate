#!/bin/bash
# Installs build/libsdkencryptedappticket.dylib in the game, for development. See game-files.sh for the checks.
# Usage: scripts/install.sh [DYLIB]. Give DYLIB to test one exact file, such as a release build.
# Every file is copied and checked first, then renamed into place, so the game always has its active library.
set -euo pipefail
[ $# -le 1 ] || { echo "usage: $0 [DYLIB]" >&2; exit 2; }
GIVEN="${1:-}"
if [ -n "$GIVEN" ]; then
	case "$GIVEN" in
		/*) ;;
		*) GIVEN="$PWD/$GIVEN" ;;
	esac
fi
cd "$(dirname "$0")/.."
. scripts/game-files.sh

if [ -n "$GIVEN" ]; then
	BUILD="$GIVEN"
	is_file "$BUILD" || stop "The dylib is missing, or it is a link or a folder."
else
	BUILD="$PWD/build/$NAME.dylib"
	is_file "$BUILD" || stop "There is no build. Build Hell2Pomegranate first."
fi
check_start
! is_right "$BUILD" || stop "The build is the game library, not Hell2Pomegranate."

# Any dylib can be installed, such as your own build. These only warn.
if ! /usr/bin/grep -aqF "hell2pomegranate-version:" "$BUILD"; then
	echo "Warning: this dylib does not have a Hell2Pomegranate version mark. It may not be a Hell2Pomegranate build, and h2macmods will not find it."
fi
if [ -n "$GIVEN" ] && is_file "$BUILD.sha256"; then
	recorded="$(/usr/bin/awk '{ print $1; exit }' "$BUILD.sha256")"
	[ "$recorded" = "$(sha "$BUILD")" ] || echo "Warning: this dylib does not match its SHA-256 file: $BUILD.sha256"
fi

# Keep the right original, and whatever the renamed file is now. Neither one is ever replaced in the backup.
save_original "$RIGHT"
RIGHT="$SAVED/$(sha "$RIGHT").dylib"
[ ! -e "$ORIG" ] || save_original "$ORIG"
save_unknown_active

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
