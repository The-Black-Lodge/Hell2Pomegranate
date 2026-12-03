#!/bin/bash
# Checks an LGPL source and rebuild package. Does not use the game, Steam, or the network.
# Usage: scripts/check-lgpl-package.sh PACKAGE-FOLDER
set -euo pipefail
[ $# -eq 1 ] || { echo "usage: $0 PACKAGE-FOLDER" >&2; exit 2; }
PKG="$1"
REPO="$(cd "$(dirname "$0")/.." && pwd -P)"

if [ -L "$PKG" ]; then
	echo "The package path is a link. The check stopped." >&2
	exit 1
fi
if [ ! -d "$PKG" ]; then
	echo "The package folder is not there." >&2
	exit 1
fi

need() {
	local path="$1"
	if [ ! -e "$PKG/$path" ] || [ -L "$PKG/$path" ]; then
		echo "missing package file: $path" >&2
		exit 1
	fi
}

need VERSION.txt
need LGPL-SOURCE.txt
need REBUILD.md
need LICENSE
need notices/LGPL-SOURCE.txt
need notices/frida-COPYING.txt
need notices/THIRD_PARTY.md
need hell2pomegranate/CMakeLists.txt
need hell2pomegranate/src/core/version.h
need tools/lgpl-sources.txt
need tools/deps.cmake
need tools/release-tools.cmake

VERSION="$(/usr/bin/sed -n 's/^hell2pomegranate_version=//p' "$PKG/VERSION.txt")"
COMMIT="$(/usr/bin/sed -n 's/^commit=//p' "$PKG/VERSION.txt")"
FRIDA_VER="$(/usr/bin/sed -n 's/^frida_gum_version=//p' "$PKG/VERSION.txt")"
if [ -z "$VERSION" ] || [ -z "$COMMIT" ] || [ -z "$FRIDA_VER" ]; then
	echo "VERSION.txt is not complete." >&2
	exit 1
fi
if ! echo "$COMMIT" | /usr/bin/grep -qE '^[0-9a-f]{40}$'; then
	echo "The commit in VERSION.txt is not a full SHA-1." >&2
	exit 1
fi

need "lgpl/frida-gum-${FRIDA_VER}/COPYING"
if ! /usr/bin/grep -qF 'wxWindows Library Licence' "$PKG/lgpl/frida-gum-${FRIDA_VER}/COPYING"; then
	echo "frida-gum COPYING is not the wxWindows licence." >&2
	exit 1
fi

if ! /usr/bin/grep -qF 'Source: https://' "$PKG/LGPL-SOURCE.txt"; then
	echo "LGPL-SOURCE.txt needs an https Source line." >&2
	exit 1
fi
if ! /usr/bin/grep -qF "Hell2Pomegranate: $VERSION" "$PKG/LGPL-SOURCE.txt"; then
	echo "LGPL-SOURCE.txt must name the Hell2Pomegranate version." >&2
	exit 1
fi

# Refuse game or Valve basenames anywhere under the package (names only; no recursive delete).
if /usr/bin/find "$PKG" \( -name 'steam_api*' -o -name 'Steam*' -o -name 'libsdkencryptedappticket.orig.dylib' -o -name 'Hades II' \) -print | /usr/bin/grep . > /dev/null; then
	echo "The package has a game or Valve file name. The check stopped." >&2
	exit 1
fi

# Pins in the package must match the repo pin file used to build it.
if ! /usr/bin/diff -q "$REPO/cmake/lgpl-sources.txt" "$PKG/tools/lgpl-sources.txt" >/dev/null; then
	# When checking a package built from another commit, compare VERSION frida hash to tools file.
	PKG_HASH="$(/usr/bin/awk '/^frida-gum / { print $4; exit }' "$PKG/tools/lgpl-sources.txt")"
	VER_HASH="$(/usr/bin/sed -n 's/^frida_gum_source_sha256=//p' "$PKG/VERSION.txt")"
	if [ -z "$PKG_HASH" ] || [ "$PKG_HASH" != "$VER_HASH" ]; then
		echo "The frida-gum source pin does not match VERSION.txt." >&2
		exit 1
	fi
fi

echo "check-lgpl-package: ok ($VERSION)"
