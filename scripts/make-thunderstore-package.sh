#!/bin/bash
# Makes the Thunderstore zip for one Hell2Pomegranate release. Never publishes, signs, or changes the release folder.
# Give it a folder from scripts/make-release.sh. The zip has the Thunderstore files at the top level
# (manifest.json, icon.png, README.md, CHANGELOG.md) and the Hell2Pomegranate files that h2macmods checks
# (libsdkencryptedappticket.dylib, NOTICE.txt, LGPL-SOURCE.txt).
#
# Usage: scripts/make-thunderstore-package.sh RELEASE-FOLDER OUTPUT-ZIP [--files DIR]
#
# OUTPUT-ZIP must not exist. --files replaces the thunderstore/ folder of this repository (for tests).
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd -P)"

usage() {
	echo "usage: $0 RELEASE-FOLDER OUTPUT-ZIP [--files DIR]" >&2
	exit 2
}

# This makes the folder for the package files, and deletes it afterward. This script never deletes anything.
if [ -z "${H2_TEMP:-}" ]; then
	exec /usr/bin/perl "$REPO/scripts/with-temp-folder.pl" hell2pomegranate-thunderstore "$REPO/scripts/make-thunderstore-package.sh" "$@"
fi

[ $# -ge 2 ] || usage
RELEASE="$1"
OUTPUT="$2"
shift 2
FILES="$REPO/thunderstore"
while [ $# -gt 0 ]; do
	case "$1" in
		--files) [ $# -ge 2 ] || usage; FILES="$2"; shift 2 ;;
		*) usage ;;
	esac
done

WORK="$H2_TEMP"
case "$WORK" in
	*/hell2pomegranate-thunderstore-*) ;;
	*) echo "The temporary folder is not safe." >&2; exit 1 ;;
esac

# ---- The output zip ----
case "$OUTPUT" in
	*.zip) ;;
	*) echo "The output file name must end with .zip." >&2; exit 1 ;;
esac
if [ -e "$OUTPUT" ] || [ -L "$OUTPUT" ]; then
	echo "The output file must not exist." >&2
	exit 1
fi
OUT_DIR="$(dirname "$OUTPUT")"
if [ ! -d "$OUT_DIR" ] || [ -L "$OUT_DIR" ]; then
	echo "The folder for the output file is not there, or it is a link." >&2
	exit 1
fi
OUTPUT="$(cd "$OUT_DIR" && pwd -P)/$(basename "$OUTPUT")"

# ---- The release folder ----
need_file() { # need_file PATH NAME: stops unless PATH is a file that is not a link
	if [ -L "$1" ]; then
		echo "$2 is a link. The package tool stopped." >&2
		exit 1
	fi
	if [ ! -f "$1" ]; then
		echo "$2 is missing." >&2
		exit 1
	fi
}
need_folder() { # need_folder PATH NAME: stops unless PATH is a folder that is not a link
	if [ -L "$1" ]; then
		echo "$2 is a link. The package tool stopped." >&2
		exit 1
	fi
	if [ ! -d "$1" ]; then
		echo "$2 is missing." >&2
		exit 1
	fi
}
no_links_inside() { # no_links_inside FOLDER NAME: stops if the folder has a link or something that is not a file
	if [ -n "$(/usr/bin/find "$1" -mindepth 1 ! -type f ! -type d -print -quit)" ]; then
		echo "$2 has a link or a special file. The package tool stopped." >&2
		exit 1
	fi
}

need_folder "$RELEASE" "The release folder"
RELEASE="$(cd "$RELEASE" && pwd -P)"
DYLIB_NAME="libsdkencryptedappticket.dylib"
for name in "$DYLIB_NAME" LICENSE LGPL-SOURCE.txt release-data.json hell2pomegranate-memory-support.json; do
	need_file "$RELEASE/$name" "$name in the release folder"
done
need_folder "$RELEASE/notices" "notices in the release folder"
no_links_inside "$RELEASE/notices" "notices in the release folder"
if [ -z "$(/usr/bin/find "$RELEASE/notices" -type f -print -quit)" ]; then
	echo "The notices folder in the release folder is empty." >&2
	exit 1
fi

# Version and dylib checksum, from the release data that make-release.sh wrote.
INFO="$(/usr/bin/perl -MJSON::PP -e '
	local $/; open my $fh, "<:raw", $ARGV[0] or die "Cannot read release-data.json: $!\n";
	my $data = eval { JSON::PP->new->utf8->decode(<$fh>) } or die "release-data.json is not correct JSON.\n";
	my $r = ref $data->{releases} eq "ARRAY" && @{ $data->{releases} } == 1 ? $data->{releases}[0] : undef;
	die "release-data.json must have one release.\n" unless $r;
	print "$r->{version} $r->{dylib_sha256}\n";
' "$RELEASE/release-data.json")"
read -r VERSION DYLIB_SHA <<< "$INFO"
# Thunderstore accepts only three numbers. It does not accept text such as -dev or -test.1.
if ! echo "$VERSION" | /usr/bin/grep -qE '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$'; then
	echo "Thunderstore accepts only versions with three numbers, such as 1.2.3. This release has $VERSION." >&2
	exit 1
fi
HAVE_SHA="$(/usr/bin/shasum -a 256 "$RELEASE/$DYLIB_NAME" | /usr/bin/awk '{print $1}')"
if [ "$HAVE_SHA" != "$DYLIB_SHA" ]; then
	echo "The dylib checksum is not the same as in release-data.json." >&2
	exit 1
fi
"$REPO/scripts/check-release-dylib.sh" "$RELEASE/$DYLIB_NAME" "$VERSION"

# ---- The Thunderstore page files ----
need_folder "$FILES" "The Thunderstore files folder"
for name in icon.png README.md CHANGELOG.md thunderstore.toml; do
	need_file "$FILES/$name" "$name in the Thunderstore files folder"
done
# Thunderstore needs a PNG icon of 256 by 256 pixels.
if ! /usr/bin/perl -e '
	open my $fh, "<:raw", $ARGV[0] or exit 1;
	read($fh, my $head, 24) == 24 or exit 1;
	exit 1 unless substr($head, 0, 8) eq "\x89PNG\r\n\x1a\n" && substr($head, 12, 4) eq "IHDR";
	my ($w, $h) = unpack "NN", substr($head, 16, 8);
	exit($w == 256 && $h == 256 ? 0 : 1);
' "$FILES/icon.png"; then
	echo "icon.png must be a PNG image of 256 by 256 pixels." >&2
	exit 1
fi
if ! /usr/bin/grep -qxF -- "## $VERSION" "$FILES/CHANGELOG.md"; then
	echo "CHANGELOG.md has no \"## $VERSION\" heading. Add the changes for this version." >&2
	exit 1
fi
# Package identity, from thunderstore.toml. Mods that need Hell2Modding-Hell2Modding get this package on a Mac.
# This reads only simple "key = value" lines. It stops if a value is missing or not correct.
TS_INFO="$(/usr/bin/perl -e '
	use strict; use warnings;
	my ($file, $version) = @ARGV;
	open my $fh, "<:raw", $file or die "Cannot read thunderstore.toml: $!\n";
	my ($section, %v) = ("");
	while (my $line = <$fh>) {
		$line =~ s/\s+\z//;
		next if $line =~ /\A\s*(#|\z)/;
		if ($line =~ /\A\[([A-Za-z.]+)\]\z/) { $section = $1; next }
		$v{"$section.$1"} = $2 if $line =~ /\A([A-Za-z]+)\s*=\s*(.+)\z/;
	}
	my %s;
	for my $key (qw(package.namespace package.name package.versionNumber package.description package.websiteUrl)) {
		my $raw = $v{$key} // die "thunderstore.toml has no $key.\n";
		$raw =~ /\A"([^"\\]*)"\z/ or die "thunderstore.toml: $key must be a simple text value.\n";
		$s{$key} = $1;
	}
	for my $key (qw(package.namespace package.name)) {
		die "thunderstore.toml: $key can have only letters, numbers, and _.\n" unless $s{$key} =~ /\A[A-Za-z0-9_]+\z/;
	}
	die "thunderstore.toml: versionNumber is $s{q(package.versionNumber)}, but the release is $version.\n"
		unless $s{"package.versionNumber"} eq $version;
	my $text = $s{"package.description"};
	utf8::decode($text) or die "thunderstore.toml: the description is not UTF-8.\n";
	die "thunderstore.toml: the description has more than 250 characters.\n" if length $text > 250;
	die "thunderstore.toml: websiteUrl must start with https://.\n" unless $s{"package.websiteUrl"} =~ m{\Ahttps://};
	die "thunderstore.toml: publish.communities must include hades-ii.\n"
		unless ($v{"publish.communities"} // "") =~ /"hades-ii"/;
	die "thunderstore.toml: publish.categories is empty.\n" unless ($v{"publish.categories"} // "") =~ /"[a-z0-9-]+"/;
	print join("\n", map { $s{"package.$_"} } qw(namespace name description websiteUrl)), "\n";
' "$FILES/thunderstore.toml" "$VERSION")"
{ IFS= read -r TS_NAMESPACE; IFS= read -r TS_NAME; IFS= read -r TS_DESCRIPTION; IFS= read -r TS_WEBSITE; } <<< "$TS_INFO"

# ---- Put the package files in the temporary folder ----
STAGE="$WORK/package"
mkdir "$STAGE"
cp "$RELEASE/$DYLIB_NAME" "$RELEASE/LICENSE" "$RELEASE/LGPL-SOURCE.txt" "$RELEASE/hell2pomegranate-memory-support.json" "$STAGE/"
mkdir "$STAGE/notices"
cp -R "$RELEASE/notices/." "$STAGE/notices/"
cp "$FILES/icon.png" "$FILES/README.md" "$FILES/CHANGELOG.md" "$STAGE/"

/usr/bin/perl -MJSON::PP -e '
	my ($out, $name, $version, $website, $description) = @ARGV;
	utf8::decode($_) for $website, $description;
	my $json = JSON::PP->new->utf8->canonical->pretty->encode({
		name => $name,
		version_number => $version,
		website_url => $website,
		description => $description,
		dependencies => [],
	});
	open my $fh, ">:raw", $out or die "Cannot write manifest.json: $!\n";
	print {$fh} $json; close $fh or die "Cannot write manifest.json: $!\n";
' "$STAGE/manifest.json" "$TS_NAME" "$VERSION" "$TS_WEBSITE" "$TS_DESCRIPTION"

# NOTICE.txt: the Hell2Pomegranate license, then each third-party notice. h2macmods keeps this file after install.
{
	echo "Hell2Pomegranate $VERSION"
	echo "Notices and licenses. Each part starts with a line of equal signs and the file name."
	echo
	echo "==================== LICENSE"
	/bin/cat "$STAGE/LICENSE"
	(cd "$STAGE" && /usr/bin/find notices -type f | LC_ALL=C /usr/bin/sort) | while IFS= read -r path; do
		echo
		echo "==================== $path"
		/bin/cat "$STAGE/$path"
	done
} > "$STAGE/NOTICE.txt"

"$REPO/scripts/check-private-paths.sh" \
	"$STAGE/manifest.json" "$STAGE/NOTICE.txt" "$STAGE/README.md" "$STAGE/CHANGELOG.md" \
	"$STAGE/LGPL-SOURCE.txt" "$STAGE/hell2pomegranate-memory-support.json"

# ---- Make the zip ----
# A fixed date, fixed order, and no extra data give the same zip for the same files.
(cd "$STAGE" && /usr/bin/find . -type f -exec /usr/bin/touch -h -t 202601010000 {} +)
(cd "$STAGE" && /usr/bin/find . -type f | /usr/bin/sed 's|^\./||' | LC_ALL=C /usr/bin/sort \
	| TZ=UTC /usr/bin/zip -q -X -D "$OUTPUT" -@)

# ---- Check the zip ----
LIST="$WORK/zip-list"
/usr/bin/zipinfo -1 "$OUTPUT" > "$LIST"
for name in manifest.json icon.png README.md CHANGELOG.md "$DYLIB_NAME" NOTICE.txt LGPL-SOURCE.txt LICENSE; do
	if ! /usr/bin/grep -qxF -- "$name" "$LIST"; then
		echo "The zip does not have $name at the top level." >&2
		exit 1
	fi
done
if /usr/bin/grep -qE '\\|^/|(^|/)\.\.(/|$)' "$LIST"; then
	echo "The zip has a file name that is not safe." >&2
	exit 1
fi
if /usr/bin/zipinfo "$OUTPUT" | /usr/bin/grep -E '^l' > /dev/null; then
	echo "The zip has a link." >&2
	exit 1
fi

ZIP_SHA="$(/usr/bin/shasum -a 256 "$OUTPUT" | /usr/bin/awk '{print $1}')"
echo "thunderstore package ready: $(basename "$OUTPUT")"
echo "package=$TS_NAMESPACE-$TS_NAME-$VERSION sha256=$ZIP_SHA"
echo "This tool does not publish. Upload the zip on thunderstore.io as $TS_NAMESPACE, in the Hades II community, with the categories in thunderstore.toml."
