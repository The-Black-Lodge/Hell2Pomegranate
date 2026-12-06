#!/bin/bash
# Build, check, and optionally sign one Hell2Pomegranate release package. Never publishes.
# Never changes the game, mods, or this checkout (except reading). Automatic tests
# use --from-dylib, --frida-source, and a temporary key.
#
# Usage:
#   scripts/make-release.sh COMMIT OUTPUT-FOLDER [--key KEY] [--skip-tests]
#                          [--from-dylib PATH] [--frida-source DIR]
#                          [--min-h2macmods VER] [--number N]
#                          [--previous SIGNED-FILE] [--allowed-signers FILE]
#
# --previous is the signed release data of the earlier releases (release-data/hell2pomegranate.signed). The script
# checks its signature with --allowed-signers (default release-data/allowed_signers), keeps all its releases and
# other fields, and adds this release. The number is one more than the earlier number, unless --number is higher.
# Without --previous, the list has only this release (the first release).
#
# OUTPUT-FOLDER must not exist. --key is required to write release-data.signed.
# Without --key, the script still writes the checked files and release-data.json.
# The LGPL source package is written under OUTPUT/lgpl-package.
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd -P)"
COMMIT=""
OUTPUT=""
KEY=""
SKIP_TESTS=0
FROM_DYLIB=""
FRIDA_SOURCE=""
MIN_H2MACMODS="0.1.0"
NUMBER=""
PREVIOUS=""
ALLOWED_SIGNERS="$REPO/release-data/allowed_signers"

usage() {
	echo "usage: $0 COMMIT OUTPUT-FOLDER [--key KEY] [--skip-tests] [--from-dylib PATH] [--frida-source DIR] [--min-h2macmods VER] [--number N] [--previous SIGNED-FILE] [--allowed-signers FILE]" >&2
	exit 2
}

[ $# -ge 2 ] || usage
COMMIT="$1"
OUTPUT="$2"
shift 2
while [ $# -gt 0 ]; do
	case "$1" in
		--key) [ $# -ge 2 ] || usage; KEY="$2"; shift 2 ;;
		--skip-tests) SKIP_TESTS=1; shift ;;
		--from-dylib) [ $# -ge 2 ] || usage; FROM_DYLIB="$2"; shift 2 ;;
		--frida-source) [ $# -ge 2 ] || usage; FRIDA_SOURCE="$2"; shift 2 ;;
		--min-h2macmods) [ $# -ge 2 ] || usage; MIN_H2MACMODS="$2"; shift 2 ;;
		--number) [ $# -ge 2 ] || usage; NUMBER="$2"; shift 2 ;;
		--previous) [ $# -ge 2 ] || usage; PREVIOUS="$2"; shift 2 ;;
		--allowed-signers) [ $# -ge 2 ] || usage; ALLOWED_SIGNERS="$2"; shift 2 ;;
		*) usage ;;
	esac
done

if [ -e "$OUTPUT" ] || [ -L "$OUTPUT" ]; then
	echo "The output folder must not exist." >&2
	exit 1
fi

if [ -n "$KEY" ]; then
	if [ -L "$KEY" ]; then
		echo "The signing key path is a link. The release tool stopped." >&2
		exit 1
	fi
	if [ ! -f "$KEY" ]; then
		echo "The signing key is missing." >&2
		exit 1
	fi
fi

if [ -n "$NUMBER" ] && ! echo "$NUMBER" | /usr/bin/grep -qE '^[1-9][0-9]{0,8}$'; then
	echo "The list number must be a positive whole number." >&2
	exit 1
fi

# Check the earlier release data before the tests and the build, so a bad file stops the script early.
if [ -n "$PREVIOUS" ]; then
	for file in "$PREVIOUS" "$ALLOWED_SIGNERS"; do
		if [ -L "$file" ] || [ ! -f "$file" ]; then
			echo "This file is missing, or it is a link or a folder: $file" >&2
			exit 1
		fi
	done
	PREVIOUS_DIR="$(/usr/bin/mktemp -d "${TMPDIR:-/tmp}/hell2pomegranate-previous.XXXXXX")"
	/usr/bin/perl -e '
		use strict; use warnings;
		my ($in, $dir) = @ARGV;
		open my $fh, "<:raw", $in or die "Cannot read the earlier release data: $!\n";
		local $/; my $all = <$fh>; close $fh;
		$all =~ /\AH2-SIGNED-1\n(-----BEGIN SSH SIGNATURE-----\n.*?-----END SSH SIGNATURE-----\n)(.*)\z/s
			or die "The earlier release data is not in the H2-SIGNED-1 format.\n";
		for (["sig", $1], ["json", $2]) {
			open my $out, ">:raw", "$dir/$_->[0]" or die "Cannot write: $!\n";
			print {$out} $_->[1]; close $out or die "Cannot write: $!\n";
		}
	' "$PREVIOUS" "$PREVIOUS_DIR"
	if ! /usr/bin/ssh-keygen -Y verify -f "$ALLOWED_SIGNERS" -I hell2pomegranate -n hell2pomegranate-release \
		-s "$PREVIOUS_DIR/sig" < "$PREVIOUS_DIR/json" > /dev/null 2>&1; then
		echo "The signature of the earlier release data is not correct. The release tool stopped." >&2
		exit 1
	fi
fi

if [ -n "$FROM_DYLIB" ]; then
	if [ -L "$FROM_DYLIB" ]; then
		echo "The dylib path is a link. The release tool stopped." >&2
		exit 1
	fi
	if [ ! -f "$FROM_DYLIB" ]; then
		echo "The dylib is not there." >&2
		exit 1
	fi
fi

"$REPO/scripts/check-notices.sh" "$REPO"

if [ "$SKIP_TESTS" -eq 0 ]; then
	echo "Running automatic tests..."
	(cd "$REPO" && ./run-tests)
fi

FULL_COMMIT="$(git -C "$REPO" rev-parse --verify --end-of-options "$COMMIT^{commit}")"
VERSION="$(/usr/bin/sed -n 's/^#define HELL2POMEGRANATE_VERSION "\(.*\)"$/\1/p' "$REPO/src/core/version.h")"
if [ -z "$VERSION" ]; then
	echo "Cannot read HELL2POMEGRANATE_VERSION from version.h." >&2
	exit 1
fi

release_type() {
	local v="$1"
	if echo "$v" | /usr/bin/grep -qE '^[0-9]+\.[0-9]+\.[0-9]+$'; then
		echo final
	elif echo "$v" | /usr/bin/grep -qE '^[0-9]+\.[0-9]+\.[0-9]+-test\.[1-9][0-9]*$'; then
		echo test
	else
		echo other
	fi
}
TYPE="$(release_type "$VERSION")"

if [ -n "$FROM_DYLIB" ]; then
	mkdir "$OUTPUT"
	cp "$FROM_DYLIB" "$OUTPUT/libsdkencryptedappticket.dylib"
	cp "$REPO/LICENSE" "$OUTPUT/"
	mkdir "$OUTPUT/notices"
	cp -R "$REPO/notices/." "$OUTPUT/notices/"
else
	"$REPO/scripts/build-clean.sh" "$FULL_COMMIT" "$OUTPUT"
fi

DYLIB="$OUTPUT/libsdkencryptedappticket.dylib"
"$REPO/scripts/check-release-dylib.sh" "$DYLIB" "$VERSION"

SHA="$(/usr/bin/shasum -a 256 "$DYLIB" | /usr/bin/awk '{print $1}')"
SIZE="$(/usr/bin/stat -f%z "$DYLIB")"

# Memory support JSON: same tables as the loader (sample kept equal by unit tests).
# Substitute version and commit. Ticket #50 covers the LGPL source package.
SAMPLE="$REPO/data/hell2pomegranate-memory-support.sample.json"
if [ ! -f "$SAMPLE" ] || [ -L "$SAMPLE" ]; then
	echo "The memory support sample is missing." >&2
	exit 1
fi
/usr/bin/perl -e '
	use strict; use warnings;
	my ($sample, $out, $version, $commit) = @ARGV;
	open my $in, "<:raw", $sample or die "Cannot read sample: $!\n";
	local $/; my $json = <$in>; close $in;
	$json =~ s/"hell2pomegranate":\s*"[^"]*"/"hell2pomegranate": "$version"/ or die "Cannot set Hell2Pomegranate version\n";
	$json =~ s/"commit":\s*"[^"]*"/"commit": "$commit"/ or die "Cannot set commit\n";
	open my $fh, ">:raw", $out or die "Cannot write memory support: $!\n";
	print {$fh} $json; close $fh or die "Cannot write memory support: $!\n";
' "$SAMPLE" "$OUTPUT/hell2pomegranate-memory-support.json" "$VERSION" "$FULL_COMMIT"
MEM_SHA="$(/usr/bin/shasum -a 256 "$OUTPUT/hell2pomegranate-memory-support.json" | /usr/bin/awk '{print $1}')"

DATE="$(/bin/date -u +%Y-%m-%d)"
BASE_URL="https://github.com/The-Black-Lodge/hell2pomegranate/releases/download/v${VERSION}"

# Canonical JSON for signed release data: the earlier releases (if any) and this release.
/usr/bin/perl -e '
	use strict; use warnings;
	use JSON::PP;
	my ($out, $previous, $version, $type, $commit, $sha, $size, $url, $number, $date, $min, $mem) = @ARGV;
	my $data = { project => "hell2pomegranate", format => 1, releases => [] };
	my $earlier = 0;
	if (length $previous) {
		open my $in, "<:raw", $previous or die "Cannot read the earlier release data: $!\n";
		local $/; my $json = <$in>; close $in;
		$data = JSON::PP->new->utf8->decode($json);
		die "The earlier release data is not for hell2pomegranate.\n" unless ($data->{project} // "") eq "hell2pomegranate";
		die "The earlier release data has an unknown format.\n" unless ($data->{format} // 0) == 1;
		die "The earlier release data has no release list.\n" unless ref $data->{releases} eq "ARRAY";
		$earlier = $data->{number};
		die "The earlier release data has no list number.\n" unless defined $earlier && $earlier =~ /\A[1-9][0-9]*\z/;
		for my $release (@{ $data->{releases} }) {
			die "Version $version is already in the release data.\n" if ($release->{version} // "") eq $version;
		}
	}
	if (length $number) {
		die "The list number must be higher than $earlier.\n" if $number <= $earlier;
	} else {
		$number = $earlier + 1;
	}
	$data->{number} = 0 + $number;
	$data->{date} = $date;
	push @{ $data->{releases} }, {
		version => $version,
		type => $type,
		commit => $commit,
		url => $url,
		sha256 => $sha,
		size => 0 + $size,
		dylib_sha256 => $sha,
		min_h2macmods => $min,
		memory_support_sha256 => $mem,
	};
	my $json = JSON::PP->new->utf8->canonical->pretty->encode($data);
	open my $fh, ">:raw", $out or die "Cannot write release-data.json: $!\n";
	print {$fh} $json; close $fh or die "Cannot write release-data.json: $!\n";
' "$OUTPUT/release-data.json" "${PREVIOUS:+$PREVIOUS_DIR/json}" "$VERSION" "$TYPE" "$FULL_COMMIT" "$SHA" "$SIZE" \
	"${BASE_URL}/libsdkencryptedappticket.dylib" "$NUMBER" "$DATE" "$MIN_H2MACMODS" "$MEM_SHA"

printf '%s  libsdkencryptedappticket.dylib\n' "$SHA" > "$OUTPUT/libsdkencryptedappticket.dylib.sha256"

# LGPL source and rebuild package (LEGAL-04). Tests pass --frida-source and skip download.
LGPL_ARGS=("$FULL_COMMIT" "$OUTPUT/lgpl-package" --release-url "https://github.com/The-Black-Lodge/Hell2Pomegranate/releases/tag/v${VERSION}")
if [ -n "$FRIDA_SOURCE" ]; then
	LGPL_ARGS+=(--frida-source "$FRIDA_SOURCE" --skip-download)
fi
"$REPO/scripts/make-lgpl-package.sh" "${LGPL_ARGS[@]}"
cp "$OUTPUT/lgpl-package/LGPL-SOURCE.txt" "$OUTPUT/LGPL-SOURCE.txt"
cp "$OUTPUT/lgpl-package/LGPL-SOURCE.txt" "$OUTPUT/notices/LGPL-SOURCE.txt"

"$REPO/scripts/check-private-paths.sh" \
	"$OUTPUT/release-data.json" \
	"$OUTPUT/hell2pomegranate-memory-support.json" \
	"$OUTPUT/libsdkencryptedappticket.dylib.sha256" \
	"$OUTPUT/LGPL-SOURCE.txt"

if [ -n "$KEY" ]; then
	# Sign with namespace hell2pomegranate-release (see h2macmods docs/release-data.md).
	# ssh-keygen writes release-data.json.sig next to the JSON; keep it in the package.
	if ! /usr/bin/ssh-keygen -q -Y sign -f "$KEY" -n hell2pomegranate-release "$OUTPUT/release-data.json"; then
		echo "ssh-keygen could not sign the release data." >&2
		exit 1
	fi
	{
		echo "H2-SIGNED-1"
		/bin/cat "$OUTPUT/release-data.json.sig"
		/bin/cat "$OUTPUT/release-data.json"
	} > "$OUTPUT/release-data.signed"
	"$REPO/scripts/check-private-paths.sh" "$OUTPUT/release-data.signed"
fi

echo "release package ready in $OUTPUT"
echo "version=$VERSION commit=$FULL_COMMIT sha256=$SHA"
echo "Do not share this build. Do not publish automatically. Test the dylib in the game on a separate Mac before any share."
