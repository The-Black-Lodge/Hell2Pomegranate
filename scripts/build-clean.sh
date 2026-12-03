#!/bin/bash
# Builds one commit with the exact release inputs, from a clean copy in a new temporary folder. It only reads the
# game's library, and never changes the game, mods, or this checkout. It doesn't sign a release or share anything.
#
# Usage: scripts/build-clean.sh COMMIT OUTPUT-FOLDER
# OUTPUT-FOLDER must not exist. Set GAME to use a different Hades II.app.
set -euo pipefail
[ $# -eq 2 ] || { echo "usage: $0 COMMIT OUTPUT-FOLDER" >&2; exit 2; }
REPO="$(cd "$(dirname "$0")/.." && pwd -P)"
# This makes the build folder, and deletes it afterward. This script never deletes anything.
if [ -z "${H2_TEMP:-}" ]; then
	exec /usr/bin/perl "$REPO/scripts/with-temp-folder.pl" hell2pomegranate-build "$REPO/scripts/build-clean.sh" "$@"
fi
COMMIT="$(git -C "$REPO" rev-parse --verify --end-of-options "$1^{commit}")"
OUTPUT="$2"
[ ! -e "$OUTPUT" ] && [ ! -L "$OUTPUT" ] || { echo "The output folder must not exist." >&2; exit 1; }
REAL_HOME="$(/usr/bin/perl -e 'print +(getpwuid $<)[7]')"
APP="${GAME:-$REAL_HOME/Library/Application Support/Steam/steamapps/common/Hades II/Hades II.app}"

WORK="$H2_TEMP"
case "$WORK" in
	*/hell2pomegranate-build-*) ;;
	*) echo "The build folder is not safe." >&2; exit 1 ;;
esac

git clone --quiet --no-hardlinks --no-checkout "$REPO" "$WORK/source"
git -C "$WORK/source" checkout --quiet --detach "$COMMIT"
[ -z "$(git -C "$WORK/source" status --porcelain)" ] || { echo "The copy is not clean." >&2; exit 1; }

cmake -S "$WORK/source" -B "$WORK/build" -DH2_RELEASE=ON -DH2_GAME_APP="$APP"
cmake --build "$WORK/build" --target hell2pomegranate -j "$(/usr/sbin/sysctl -n hw.ncpu)"

DYLIB="$WORK/build/libsdkencryptedappticket.dylib"
H2_BUILD_PATHS="$WORK
$REPO" "$REPO/scripts/check-private-paths.sh" "$DYLIB"
/usr/bin/codesign --verify --strict "$DYLIB"
"$WORK/source/scripts/check-notices.sh" "$WORK/source"
mkdir "$OUTPUT"
cp "$DYLIB" "$OUTPUT/"
cp "$WORK/source/LICENSE" "$OUTPUT/"
mkdir "$OUTPUT/notices"
cp -R "$WORK/source/notices/." "$OUTPUT/notices/"
echo "built $COMMIT"
(cd "$OUTPUT" && /usr/bin/shasum -a 256 libsdkencryptedappticket.dylib)
