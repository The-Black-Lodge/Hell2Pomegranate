#!/bin/bash
# Checks a built Hell2Pomegranate dylib before signing. Does not start the game or Steam.
# Usage: scripts/check-release-dylib.sh DYLIB [EXPECTED_VERSION]
set -euo pipefail
[ $# -ge 1 ] && [ $# -le 2 ] || { echo "usage: $0 DYLIB [EXPECTED_VERSION]" >&2; exit 2; }
REPO="$(cd "$(dirname "$0")/.." && pwd -P)"
DYLIB="$1"
VERSION="${2:-}"

if [ -L "$DYLIB" ]; then
	echo "The dylib path is a link. The check stopped." >&2
	exit 1
fi
if [ ! -f "$DYLIB" ]; then
	echo "The dylib is not there." >&2
	exit 1
fi
if [ ! -s "$DYLIB" ]; then
	echo "The dylib is empty." >&2
	exit 1
fi

base="$(basename "$DYLIB")"
case "$base" in
	libsdkencryptedappticket.dylib) ;;
	*)
		echo "The file name is not the Hell2Pomegranate library." >&2
		exit 1
		;;
esac

# Reject known game or Valve basenames if somehow passed as another path.
case "$base" in
	steam_api*|Steam*|libsteam*)
		echo "That file looks like a Valve or game library. The check stopped." >&2
		exit 1
		;;
esac

"$REPO/scripts/check-private-paths.sh" "$DYLIB"

if ! /usr/bin/codesign --verify --strict "$DYLIB" >/dev/null 2>&1; then
	echo "The dylib signature is not valid." >&2
	exit 1
fi

archs="$(/usr/bin/lipo -archs "$DYLIB" 2>/dev/null || true)"
if [ "$archs" != "arm64" ]; then
	echo "The dylib must be arm64 only (found: ${archs:-none})." >&2
	exit 1
fi

id_name="$(/usr/bin/otool -l "$DYLIB" | /usr/bin/awk '
	$1 == "cmd" && $2 == "LC_ID_DYLIB" { in_id = 1; next }
	$1 == "cmd" { in_id = 0 }
	in_id && $1 == "name" { print $2; exit }
')"
if [ "$id_name" != "@rpath/libsdkencryptedappticket.dylib" ]; then
	echo "The install name is not @rpath/libsdkencryptedappticket.dylib." >&2
	exit 1
fi

reexport="$(/usr/bin/otool -l "$DYLIB" | /usr/bin/awk '
	$1 == "cmd" && $2 == "LC_REEXPORT_DYLIB" { in_re = 1; next }
	$1 == "cmd" { in_re = 0 }
	in_re && $1 == "name" { print $2; exit }
')"
case "$reexport" in
	*libsdkencryptedappticket.orig.dylib) ;;
	*)
		echo "The dylib does not re-export the original library." >&2
		exit 1
		;;
esac

# Prefer LC_BUILD_VERSION minos; fall back to LC_VERSION_MIN_MACOSX.
minos="$(/usr/bin/otool -l "$DYLIB" | /usr/bin/awk '
	$1 == "cmd" && $2 == "LC_BUILD_VERSION" { in_build = 1; next }
	$1 == "cmd" && $2 != "LC_BUILD_VERSION" { in_build = 0 }
	in_build && $1 == "minos" && !found { print $2; found = 1 }
')"
if [ -z "$minos" ]; then
	minos="$(/usr/bin/otool -l "$DYLIB" | /usr/bin/awk '
		$1 == "cmd" && $2 == "LC_VERSION_MIN_MACOSX" { in_min = 1; next }
		$1 == "cmd" && $2 != "LC_VERSION_MIN_MACOSX" { in_min = 0 }
		in_min && $1 == "version" && !found { print $2; found = 1 }
	')"
fi
if [ -z "$minos" ]; then
	echo "The dylib has no minimum macOS version." >&2
	exit 1
fi
if [ "$minos" != "13.3" ]; then
	echo "The minimum macOS version must be 13.3 (found: ${minos})." >&2
	exit 1
fi

if [ -n "$VERSION" ]; then
	# grep without -q reads all the input. With -q it can stop early, and pipefail then sees strings fail.
	if ! /usr/bin/strings -a "$DYLIB" | /usr/bin/grep -F -- "$VERSION" > /dev/null; then
		echo "The dylib does not contain the expected version." >&2
		exit 1
	fi
fi

echo "check-release-dylib: ok (arm64, minos $minos)"
