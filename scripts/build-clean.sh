#!/bin/bash
# Builds one commit with the exact release inputs, from a clean copy in a new temporary folder. It only reads the
# game's library, and never changes the game, mods, or this checkout. It doesn't sign a release or share anything.
#
# Usage: scripts/build-clean.sh COMMIT OUTPUT-FOLDER
# OUTPUT-FOLDER must not exist. Set GAME to use a different Hades II.app.
set -euo pipefail
[ $# -eq 2 ] || { echo "usage: $0 COMMIT OUTPUT-FOLDER" >&2; exit 2; }
REPO="$(cd "$(dirname "$0")/.." && pwd -P)"
COMMIT="$(git -C "$REPO" rev-parse --verify --end-of-options "$1^{commit}")"
OUTPUT="$2"
[ ! -e "$OUTPUT" ] && [ ! -L "$OUTPUT" ] || { echo "The output folder must not exist." >&2; exit 1; }
REAL_HOME="$(/usr/bin/perl -e 'print +(getpwuid $<)[7]')"
APP="${GAME:-$REAL_HOME/Library/Application Support/Steam/steamapps/common/Hades II/Hades II.app}"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/h2macos-build-XXXXXXXX")"
WORK="$(cd "$WORK" && pwd -P)"
trap 'rm -rf "$WORK"' EXIT

git clone --quiet --no-hardlinks --no-checkout "$REPO" "$WORK/source"
git -C "$WORK/source" checkout --quiet --detach "$COMMIT"
[ -z "$(git -C "$WORK/source" status --porcelain)" ] || { echo "The copy is not clean." >&2; exit 1; }

cmake -S "$WORK/source" -B "$WORK/build" -DH2_RELEASE=ON -DH2_GAME_APP="$APP"
cmake --build "$WORK/build" --target h2macos -j "$(/usr/sbin/sysctl -n hw.ncpu)"

DYLIB="$WORK/build/libsdkencryptedappticket.dylib"
H2_BUILD_PATHS="$WORK
$REPO" "$REPO/scripts/check-private-paths.sh" "$DYLIB"
/usr/bin/codesign --verify --strict "$DYLIB"
mkdir "$OUTPUT"
cp "$DYLIB" "$OUTPUT/"
echo "built $COMMIT"
(cd "$OUTPUT" && /usr/bin/shasum -a 256 libsdkencryptedappticket.dylib)
