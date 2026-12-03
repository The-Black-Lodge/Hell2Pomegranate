#!/bin/bash
# Build the LGPL source and rebuild package for one commit (LEGAL-04). Never publishes.
# Never includes game or Valve files. Automatic tests pass --frida-source and --skip-download.
#
# Usage:
#   scripts/make-lgpl-package.sh COMMIT OUTPUT-FOLDER
#     [--frida-source DIR]   use this extracted frida-gum tree (no download)
#     [--skip-download]      require --frida-source; for tests
#     [--release-url URL]    https address written into LGPL-SOURCE.txt
#
# OUTPUT-FOLDER must not exist.
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd -P)"
COMMIT=""
OUTPUT=""
FRIDA_SOURCE=""
SKIP_DOWNLOAD=0
RELEASE_URL=""

usage() {
	echo "usage: $0 COMMIT OUTPUT-FOLDER [--frida-source DIR] [--skip-download] [--release-url URL]" >&2
	exit 2
}

[ $# -ge 2 ] || usage
COMMIT="$1"
OUTPUT="$2"
shift 2
while [ $# -gt 0 ]; do
	case "$1" in
		--frida-source) [ $# -ge 2 ] || usage; FRIDA_SOURCE="$2"; shift 2 ;;
		--skip-download) SKIP_DOWNLOAD=1; shift ;;
		--release-url) [ $# -ge 2 ] || usage; RELEASE_URL="$2"; shift 2 ;;
		*) usage ;;
	esac
done

if [ -e "$OUTPUT" ] || [ -L "$OUTPUT" ]; then
	echo "The output folder must not exist." >&2
	exit 1
fi

FULL_COMMIT="$(git -C "$REPO" rev-parse --verify --end-of-options "$COMMIT^{commit}")"
VERSION="$(git -C "$REPO" show "$FULL_COMMIT:src/core/version.h" | /usr/bin/sed -n 's/^#define HELL2POMEGRANATE_VERSION "\(.*\)"$/\1/p')"
if [ -z "$VERSION" ]; then
	echo "Cannot read HELL2POMEGRANATE_VERSION for that commit." >&2
	exit 1
fi

PINS="$REPO/cmake/lgpl-sources.txt"
if [ ! -f "$PINS" ] || [ -L "$PINS" ]; then
	echo "cmake/lgpl-sources.txt is missing." >&2
	exit 1
fi
FRIDA_LINE="$(/usr/bin/awk '/^frida-gum / { print; exit }' "$PINS")"
# name version url sha256
FRIDA_VER="$(echo "$FRIDA_LINE" | /usr/bin/awk '{print $2}')"
FRIDA_URL="$(echo "$FRIDA_LINE" | /usr/bin/awk '{print $3}')"
FRIDA_HASH="$(echo "$FRIDA_LINE" | /usr/bin/awk '{print $4}')"
if [ -z "$FRIDA_VER" ] || [ -z "$FRIDA_URL" ] || [ -z "$FRIDA_HASH" ]; then
	echo "cmake/lgpl-sources.txt has no frida-gum pin." >&2
	exit 1
fi

DEVKIT_HASH="$(/usr/bin/sed -n 's/.*URL_HASH SHA256=\([0-9a-f]\{64\}\).*/\1/p' "$REPO/cmake/deps.cmake" | /usr/bin/head -1)"
DEVKIT_URL="$(/usr/bin/awk '/FetchContent_Declare\(frida_gum/{f=1} f&&/URL /{gsub(/\t/," "); print $2; exit}' "$REPO/cmake/deps.cmake")"

if [ -n "$FRIDA_SOURCE" ]; then
	if [ -L "$FRIDA_SOURCE" ]; then
		echo "The frida-gum source path is a link. The package tool stopped." >&2
		exit 1
	fi
	if [ ! -d "$FRIDA_SOURCE" ]; then
		echo "The frida-gum source folder is not there." >&2
		exit 1
	fi
	if [ ! -f "$FRIDA_SOURCE/COPYING" ] || [ -L "$FRIDA_SOURCE/COPYING" ]; then
		echo "The frida-gum source has no COPYING file." >&2
		exit 1
	fi
elif [ "$SKIP_DOWNLOAD" -eq 1 ]; then
	echo "make-lgpl-package needs --frida-source when --skip-download is set." >&2
	exit 1
fi

if [ -z "$RELEASE_URL" ]; then
	RELEASE_URL="https://github.com/The-Black-Lodge/Hell2Pomegranate/releases/tag/v${VERSION}"
fi
case "$RELEASE_URL" in
	https://*) ;;
	*)
		echo "The release URL must start with https://" >&2
		exit 1
		;;
esac

mkdir "$OUTPUT"
mkdir "$OUTPUT/lgpl"
mkdir "$OUTPUT/notices"
mkdir "$OUTPUT/hell2pomegranate"
mkdir "$OUTPUT/tools"

# Exact tree for rebuild: selected paths at COMMIT (no .scratch, no game files).
git -C "$REPO" archive --format=tar "$FULL_COMMIT" \
	CMakeLists.txt LICENSE README.md CONTEXT.md docs/details.md \
	cmake src scripts notices data run-tests \
	| /usr/bin/tar -xf - -C "$OUTPUT/hell2pomegranate"

# Working-tree pins and notices win when this commit is being prepared (file not in git yet).
cp "$REPO/cmake/release-tools.cmake" "$OUTPUT/tools/release-tools.cmake"
cp "$REPO/cmake/lgpl-sources.txt" "$OUTPUT/tools/lgpl-sources.txt"
cp "$REPO/cmake/deps.cmake" "$OUTPUT/tools/deps.cmake"
mkdir -p "$OUTPUT/hell2pomegranate/cmake"
cp "$REPO/cmake/lgpl-sources.txt" "$OUTPUT/hell2pomegranate/cmake/lgpl-sources.txt"
cp "$REPO/LICENSE" "$OUTPUT/LICENSE"
cp -R "$REPO/notices/." "$OUTPUT/notices/"
mkdir -p "$OUTPUT/hell2pomegranate/notices"
cp -R "$REPO/notices/." "$OUTPUT/hell2pomegranate/notices/"

FRIDA_DIR="$OUTPUT/lgpl/frida-gum-${FRIDA_VER}"
if [ -n "$FRIDA_SOURCE" ]; then
	mkdir "$FRIDA_DIR"
	/usr/bin/tar -C "$FRIDA_SOURCE" -cf - . | /usr/bin/tar -C "$FRIDA_DIR" -xf -
else
	ARCHIVE="$OUTPUT/lgpl/frida-gum-${FRIDA_VER}.tar.gz"
	/usr/bin/curl -fsSL --proto '=https' --tlsv1.2 -o "$ARCHIVE" "$FRIDA_URL"
	GOT="$(/usr/bin/shasum -a 256 "$ARCHIVE" | /usr/bin/awk '{print $1}')"
	if [ "$GOT" != "$FRIDA_HASH" ]; then
		echo "The frida-gum source checksum is not correct." >&2
		exit 1
	fi
	/usr/bin/tar -xzf "$ARCHIVE" -C "$OUTPUT/lgpl"
	if [ ! -f "$FRIDA_DIR/COPYING" ]; then
		echo "The frida-gum archive did not contain COPYING." >&2
		exit 1
	fi
	printf '%s  frida-gum-%s.tar.gz\n' "$FRIDA_HASH" "$FRIDA_VER" > "$OUTPUT/lgpl/frida-gum-${FRIDA_VER}.sha256"
fi

if [ ! -f "$FRIDA_DIR/COPYING" ]; then
	echo "The package is missing frida-gum COPYING." >&2
	exit 1
fi
if ! /usr/bin/grep -qF 'wxWindows Library Licence' "$FRIDA_DIR/COPYING"; then
	echo "The frida-gum COPYING text is not the wxWindows licence." >&2
	exit 1
fi

{
	echo "hell2pomegranate_version=$VERSION"
	echo "commit=$FULL_COMMIT"
	echo "frida_gum_version=$FRIDA_VER"
	echo "frida_gum_source_sha256=$FRIDA_HASH"
	echo "frida_gum_devkit_url=$DEVKIT_URL"
	echo "frida_gum_devkit_sha256=$DEVKIT_HASH"
} > "$OUTPUT/VERSION.txt"

{
	echo "Source: $RELEASE_URL"
	echo "Hell2Pomegranate: $VERSION"
	echo "commit: $FULL_COMMIT"
	echo "LGPL-related source in this package: lgpl/frida-gum-${FRIDA_VER}/"
	echo "Do not include game or Valve files. Use your own Hades II.app when you rebuild."
} > "$OUTPUT/LGPL-SOURCE.txt"

cp "$OUTPUT/LGPL-SOURCE.txt" "$OUTPUT/notices/LGPL-SOURCE.txt"

/bin/cat > "$OUTPUT/REBUILD.md" <<EOF
# Rebuild Hell2Pomegranate from this package

This package is for Hell2Pomegranate \`$VERSION\` (commit \`$FULL_COMMIT\`).
It includes the exact frida-gum source under \`lgpl/\` and the Hell2Pomegranate tree under \`hell2pomegranate/\`.

## What you need

- An Apple Silicon Mac on macOS 13.3 or later
- Your own Hades II.app from Steam (not included)
- Xcode command line tools, CMake, git, and Rust as in \`tools/release-tools.cmake\`

## Steps

1. Do not share a build until Jowday approves it.
2. Set \`GAME\` to your Hades II.app path.
3. From this package folder, run:

\`\`\`sh
cmake -S Hell2Pomegranate -B build -DH2_RELEASE=ON -DH2_GAME_APP="\$GAME"
cmake --build build --target hell2pomegranate
\`\`\`

4. To change the LGPL part, edit files under \`lgpl/frida-gum-${FRIDA_VER}/\` and rebuild the frida-gum library the way Frida documents for that tag. Then point the Hell2Pomegranate build at that library, or replace the pinned devkit after you rebuild it from this source.
5. Run \`hell2pomegranate/scripts/check-notices.sh Hell2Pomegranate\` before you keep a result.
6. Do not put game or Valve files into any shared package.

The automatic tests for this package do not start the game. A full change-and-run check is a separate maintainer ticket.
EOF

"$REPO/scripts/check-lgpl-package.sh" "$OUTPUT"

echo "lgpl package ready in $OUTPUT"
echo "version=$VERSION commit=$FULL_COMMIT"
echo "Do not share this package before Jowday approves the test builds."
