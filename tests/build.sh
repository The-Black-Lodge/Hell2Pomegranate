#!/bin/bash
# Tests the checks on build inputs with made-up files. It doesn't build Hell2Pomegranate. Only ./run-tests should run this.
set -euo pipefail
case "${H2_TEST_RUN:-}" in
	*/hell2pomegranate-tests-*/build) ;;
	*) echo "Use ./run-tests." >&2; exit 1 ;;
esac
cd "$H2_TEST_RUN"
failed=0
check() { # check NAME EXPECTED-STATUS TEXT COMMAND...: TEXT has to be in the output
	local name="$1" expected="$2" text="$3" status=0
	shift 3
	"$@" > out 2>&1 || status=$?
	[ "$status" -eq 0 ] || status=1
	if [ "$status" -ne "$expected" ] || { [ -n "$text" ] && ! tr '\n' ' ' < out | tr -s ' ' | grep -qF -- "$text"; }; then
		echo "  not ok: $name (status $status)"
		sed 's/^/    /' out | head -8
		failed=1
	fi
}

# ---- Every input has an exact version ----
check "dependencies" 0 "" /usr/bin/perl -e '
	local $/; my $text = <STDIN>; $text =~ s/#.*//g;
	my @all = $text =~ /FetchContent_Declare\((.*?)\)/gs;
	die "no dependencies\n" if @all < 9;
	for (@all) {
		/\A(\w+)/; my $name = $1;
		/\bGIT_TAG\s+[0-9a-f]{40}\b/ || (/\bURL\s+https:/ && /\bURL_HASH\s+SHA256=[0-9a-f]{64}\b/) or die "no exact version: $name\n";
		/http:/ and die "not HTTPS: $name\n";
	}
' < "$REPO/cmake/deps.cmake"
check "Rust crates use the locked versions" 0 "" grep -qE -- 'build --release --locked' "$REPO/cmake/deps.cmake"

# ---- A wrong hash, and a tag that moved ----
echo "the right file" > input
hash="$(/usr/bin/shasum -a 256 input | cut -d' ' -f1)"
echo 'file(DOWNLOAD "file://${DIR}/input" "${DIR}/copy" EXPECTED_HASH SHA256=${HASH} STATUS status)
list(GET status 0 code)
if(NOT code EQUAL 0)
	message(FATAL_ERROR "wrong hash")
endif()' > download.cmake
check "the right hash" 0 "" "$CMAKE" "-DDIR=$PWD" "-DHASH=$hash" -P download.cmake
echo "a different file" > input
mv copy first-copy    # or it would be used again
check "a wrong hash stops the build" 1 "hash" "$CMAKE" "-DDIR=$PWD" "-DHASH=$hash" -P download.cmake

repo() { git -C "$PWD/upstream" -c user.name=Test -c user.email=test@example.com -c commit.gpgsign=false -c tag.gpgsign=false "$@"; }
mkdir upstream
git -c init.defaultBranch=main init -q upstream
echo tested > upstream/file
repo add file
repo commit -q -m one
repo tag v1
commit="$(repo rev-parse HEAD)"
echo changed > upstream/file
repo commit -q -a -m two
repo tag -f v1 > /dev/null
git clone -q --no-checkout "$PWD/upstream" by-commit
git -C by-commit checkout -q "$commit"
check "a moved tag doesn't change a commit" 0 "tested" cat by-commit/file
check "...but it would have changed the tag" 0 "changed" git -C by-commit show v1:file

# ---- Tools ----
tools() { # tools RELEASE rustc cmake clang sdk
	"$CMAKE" -DRELEASE="$1" "-DFOUND_rustc=$2" -DFOUND_cmake="$3" -DFOUND_clang="$4" -DFOUND_sdk="$5" -P "$REPO/cmake/check-tools.cmake"
}
value() { sed -n "s/^set(H2_TOOL_$1 \"\(.*\)\")$/\1/p" "$REPO/cmake/release-tools.cmake"; }
rustc="$(value rustc)" cmake="$(value cmake)" clang="$(value clang)" sdk="$(value sdk)"
for tool in "$rustc" "$cmake" "$clang" "$sdk"; do
	check "each release tool has a version" 0 "" test -n "$tool"
done
check "the right tools" 0 "" tools ON "$rustc" "$cmake" "$clang" "$sdk"
check "a different Rust version" 1 "rustc: found" tools ON "${rustc}x" "$cmake" "$clang" "$sdk"
check "a missing Rust version" 1 "rustc: found" tools ON "" "$cmake" "$clang" "$sdk"
check "a different CMake version" 1 "cmake: found" tools ON "$rustc" 1.0 "$clang" "$sdk"
check "a different compiler" 1 "clang: found" tools ON "$rustc" "$cmake" clang-1 "$sdk"
check "a different SDK" 1 "sdk: found" tools ON "$rustc" "$cmake" "$clang" 1.0
check "different tools are allowed for development" 0 "only for development" tools OFF "" "" "" ""

# ---- The game's library ----
stub() { # stub CANDIDATES
	"$CMAKE" "-DLIST=$PWD/list" "-DCANDIDATES=$1" "-DOUTPUT=${OUTPUT-$PWD/link-stub.dylib}" -DNAME=x -DCHECK_ONLY=ON -P "$REPO/cmake/make-link-stub.cmake"
}
for name in game "two words" "it's \"quoted\"" 'dollar $HOME `tick`' $'caf\xc3\xa9' $'cre\xcc\x80me' 日本語 "game 🎮"; do
	mkdir -p "$name"
	printf original > "$name/original"
	printf proxy > "$name/proxy"
	printf 'original!' > "$name/newer"
	echo "# a comment
$(/usr/bin/shasum -a 256 "$name/original" | cut -d' ' -f1) 8 1145355 1" > list
	check "a known original ($name)" 0 "" stub "$PWD/$name/original"
	check "Hell2Pomegranate first, then the original ($name)" 0 "" stub "$PWD/$name/proxy|$PWD/$name/original"
	check "a missing file, then the original ($name)" 0 "" stub "$PWD/$name/none|$PWD/$name/original"
	for wrong in proxy newer none .; do
		check "a wrong library: $wrong ($name)" 1 "did not find a known original" stub "$PWD/$name/$wrong"
	done
	check "the game's files don't change ($name)" 0 "originalproxyoriginal!" cat "$name/original" "$name/proxy" "$name/newer"
	check "no stub is left ($name)" 1 "" test -e link-stub.dylib.tmp
done
echo "$(/usr/bin/shasum -a 256 game/original | cut -d' ' -f1) 9 1145355 1" > list
check "a wrong size" 1 "did not find a known original" stub "$PWD/game/original"
echo "old stub" > link-stub.dylib
check "an old stub is never used" 1 "did not find" stub "$PWD/game/proxy"
check "...because it's deleted first" 1 "" test -e link-stub.dylib
check "every known library has its size and Steam IDs" 1 "" grep -vE '^(#.*|[0-9a-f]{64} [0-9]+ [0-9]+ [0-9]+)$' "$REPO/cmake/game-libraries.txt"

# ---- Private paths ----
paths() { "$REPO/scripts/check-private-paths.sh" "$@"; }
printf 'binary\0/Users/runner/build\0end' > public
check "a public build path" 0 "" paths public
for path in "$REAL_HOME" "$HOME" "/Users/$(/usr/bin/id -un)/x"; do
	printf 'binary\0\377%s/repos\0end' "$path" > private
	check "a private path" 1 "has a private path" paths public private
	check "...which isn't shown" 1 "" grep -qF -- "$path" out
done
printf 'binary\0/odd [path]*/x' > private
check "a build folder, as plain text" 1 "has a private path" env "H2_BUILD_PATHS=/none
/odd [path]*" "$REPO/scripts/check-private-paths.sh" private
check "a missing file" 1 "is not there" paths none
check "no files" 1 "usage" paths

# ---- Clean builds that don't start ----
mkdir exists
check "an existing output folder" 1 "must not exist" "$REPO/scripts/build-clean.sh" HEAD "$PWD/exists"
check "an unknown commit" 1 "" "$REPO/scripts/build-clean.sh" no-such-commit "$PWD/new"
check "an option instead of a commit" 1 "" "$REPO/scripts/build-clean.sh" --all "$PWD/new"
check "...with no output" 1 "" test -e new

# ---- Deleting files ----
for path in "" relative/link-stub.dylib "$PWD/other-file" "$PWD"; do
	OUTPUT="$path" check "an unsafe stub path: ${path##*/}" 1 "path of the link stub is not safe" env OUTPUT="$path" "$CMAKE" "-DLIST=$PWD/list" \
		"-DCANDIDATES=$PWD/game/original" "-DOUTPUT=$path" -DNAME=x -DCHECK_ONLY=ON -P "$REPO/cmake/make-link-stub.cmake"
done

TEMP_TOOL="$REPO/scripts/with-temp-folder.pl"
mkdir outside
echo keep > outside/file
check "a temporary folder is new, and has its path" 0 "/hell2pomegranate-tests-" /usr/bin/perl "$TEMP_TOOL" hell2pomegranate-tests /bin/bash -c \
	'ls -A "$H2_TEMP"; echo "$H2_TEMP"; mkdir "$H2_TEMP/a"; echo x > "$H2_TEMP/a/b"; ln -s "$1" "$H2_TEMP/a/link"; ln -s "$1/file" "$H2_TEMP/file-link"; echo "$H2_TEMP" > temp-path' - "$PWD/outside"
check "...and is deleted afterward" 1 "" test -e "$(cat temp-path)"
check "...without following links" 0 "keep" cat outside/file
check "the command's status is kept" 1 "" /usr/bin/perl "$TEMP_TOOL" hell2pomegranate-tests /usr/bin/false
check "a replaced folder isn't deleted" 1 "did not delete it" /usr/bin/perl "$TEMP_TOOL" hell2pomegranate-tests /bin/bash -c \
	'echo x > "$H2_TEMP/mine"; mv "$H2_TEMP" moved; ln -s "$1" "$H2_TEMP"' - "$PWD/outside"
check "...or the folder it was replaced with" 0 "keep" cat outside/file
check "...or where it was moved to" 0 "x" cat moved/mine
check "a different folder in its place isn't deleted" 1 "did not delete it" /usr/bin/perl "$TEMP_TOOL" hell2pomegranate-tests /bin/bash -c \
	'mv "$H2_TEMP" moved2; mkdir "$H2_TEMP"; echo theirs > "$H2_TEMP/theirs"; echo "$H2_TEMP" > temp-path'
check "...with its files" 0 "theirs" cat "$(cat temp-path)/theirs"
# A mount inside the folder needs root, so this only checks that the script compares device IDs before it deletes.
# The replaced-folder checks above cover a folder that is no longer the one that was made.
check "the temp script checks each file's disk" 0 "" /usr/bin/grep -q '\$st\[0\]' "$TEMP_TOOL"
for prefix in "" / ../x "hell2pomegranate-x/y" other; do
	check "an unsafe prefix: $prefix" 1 "usage" /usr/bin/perl "$TEMP_TOOL" "$prefix" /usr/bin/true
done
for script in run-tests scripts/build-clean.sh; do
	check "$script needs its own kind of folder" 1 "" env H2_TEMP="$PWD/outside" "$REPO/$script" HEAD "$PWD/unused-output"
	check "...and never deletes a folder it was given" 0 "keep" cat outside/file
done

# install-mod.sh was removed after h2macmods gained install, update, and remove (Hell2Pomegranate #55).
check "install-mod.sh is gone" 1 "" test -e "$REPO/scripts/install-mod.sh"

# Required copyright and license notices (Hell2Pomegranate #40).
check "check-notices passes on the tree" 0 "check-notices: ok" "$REPO/scripts/check-notices.sh" "$REPO"

# ---- Release package checks (Hell2Pomegranate #41 / #50). No game build; invented dylib only. ----
VERSION="$(/usr/bin/sed -n 's/^#define HELL2POMEGRANATE_VERSION "\(.*\)"$/\1/p' "$REPO/src/core/version.h")"
check "version.h has a SemVer string" 0 "" test -n "$VERSION"
mkdir release-stub
printf 'const char hell2pomegranate_version[] = "%s";\nint hell2pomegranate_probe(void) { return 1; }\n' "$VERSION" > release-stub/stub.c
check "compile a thin arm64 test dylib" 0 "" /usr/bin/clang -dynamiclib -arch arm64 \
	-mmacosx-version-min=11.0 -o release-stub/libsdkencryptedappticket.dylib release-stub/stub.c
check "ad-hoc sign the test dylib" 0 "" /usr/bin/codesign -s - --force release-stub/libsdkencryptedappticket.dylib
check "check-release-dylib accepts a good stub" 0 "check-release-dylib: ok" \
	"$REPO/scripts/check-release-dylib.sh" release-stub/libsdkencryptedappticket.dylib "$VERSION"
# A real dylib has many strings after the version. grep -q can stop early, and pipefail then sees strings fail.
mkdir big-stub
/usr/bin/perl -e '
	my ($version) = @ARGV;
	print qq|const char hell2pomegranate_version[] = "$version";\n|;
	print qq|__attribute__((used)) char filler[][12] = {\n|;
	print qq|"filler$_",\n| for 100000 .. 199999;
	print qq|};\nint hell2pomegranate_probe(void) { return 1; }\n|;
' "$VERSION" > big-stub/stub.c
check "compile a test dylib with many strings" 0 "" /usr/bin/clang -dynamiclib -arch arm64 \
	-mmacosx-version-min=11.0 -o big-stub/libsdkencryptedappticket.dylib big-stub/stub.c
check "ad-hoc sign the large test dylib" 0 "" /usr/bin/codesign -s - --force big-stub/libsdkencryptedappticket.dylib
check "check-release-dylib finds the version in a dylib with many strings" 0 "check-release-dylib: ok" \
	"$REPO/scripts/check-release-dylib.sh" big-stub/libsdkencryptedappticket.dylib "$VERSION"
check "check-release-dylib rejects a wrong version" 1 "does not contain the expected version" \
	"$REPO/scripts/check-release-dylib.sh" release-stub/libsdkencryptedappticket.dylib "9.9.9-not-real"
check "check-release-dylib rejects a missing file" 1 "is not there" \
	"$REPO/scripts/check-release-dylib.sh" release-stub/none.dylib
ln -s libsdkencryptedappticket.dylib release-stub/link.dylib
check "check-release-dylib rejects a link" 1 "is a link" \
	"$REPO/scripts/check-release-dylib.sh" release-stub/link.dylib
printf 'not a mach-o' > release-stub/wrong-name.dylib
check "check-release-dylib rejects a wrong file name" 1 "is not the Hell2Pomegranate library" \
	"$REPO/scripts/check-release-dylib.sh" release-stub/wrong-name.dylib

# Invented frida-gum tree for LGPL package tests (no download).
mkdir -p frida-stub
printf '%s\n' '              wxWindows Library Licence, Version 3.1' 'test stub' > frida-stub/COPYING
check "lgpl pin file lists frida-gum" 0 "frida-gum" /usr/bin/grep -E '^frida-gum ' "$REPO/cmake/lgpl-sources.txt"
check "make-lgpl-package needs frida source when download is skipped" 1 "needs --frida-source" \
	"$REPO/scripts/make-lgpl-package.sh" HEAD "$PWD/lgpl-missing" --skip-download
mkdir exists-lgpl
check "make-lgpl-package refuses an existing folder" 1 "must not exist" \
	"$REPO/scripts/make-lgpl-package.sh" HEAD "$PWD/exists-lgpl" --skip-download --frida-source "$PWD/frida-stub"
check "make-lgpl-package builds a checked package" 0 "lgpl package ready" \
	"$REPO/scripts/make-lgpl-package.sh" HEAD "$PWD/lgpl-out" --skip-download --frida-source "$PWD/frida-stub"
check "lgpl package has frida COPYING" 0 "" test -f lgpl-out/lgpl/frida-gum-17.28.1/COPYING
check "lgpl package has rebuild instructions" 0 "" test -f lgpl-out/REBUILD.md
check "lgpl package has https Source line" 0 "Source: https://" /usr/bin/grep -F 'Source: https://' lgpl-out/LGPL-SOURCE.txt
check "lgpl package names the version" 0 "Hell2Pomegranate: $VERSION" /usr/bin/grep -F "Hell2Pomegranate: $VERSION" lgpl-out/LGPL-SOURCE.txt
check "check-lgpl-package accepts the package" 0 "check-lgpl-package: ok" \
	"$REPO/scripts/check-lgpl-package.sh" "$PWD/lgpl-out"
check "check-lgpl-package rejects a missing folder" 1 "is not there" \
	"$REPO/scripts/check-lgpl-package.sh" "$PWD/lgpl-none"

mkdir exists-out
check "make-release refuses an existing output folder" 1 "must not exist" \
	"$REPO/scripts/make-release.sh" HEAD "$PWD/exists-out" --skip-tests \
	--from-dylib release-stub/libsdkencryptedappticket.dylib --frida-source "$PWD/frida-stub"
/usr/bin/ssh-keygen -q -t ed25519 -N '' -C '' -f "$PWD/release-key" >/dev/null
check "make-release builds a checked package with a test key" 0 "release package ready" \
	"$REPO/scripts/make-release.sh" HEAD "$PWD/release-out" --skip-tests \
	--from-dylib "$PWD/release-stub/libsdkencryptedappticket.dylib" --key "$PWD/release-key" \
	--frida-source "$PWD/frida-stub"
check "make-release wrote the dylib" 0 "" test -f release-out/libsdkencryptedappticket.dylib
check "make-release wrote release-data.json" 0 "hell2pomegranate" /usr/bin/grep -F '"project"' release-out/release-data.json
check "make-release wrote signed data" 0 "H2-SIGNED-1" /usr/bin/head -1 release-out/release-data.signed
check "make-release wrote memory support" 0 "" test -f release-out/hell2pomegranate-memory-support.json
check "make-release copied notices" 0 "" test -f release-out/notices/THIRD_PARTY.md
check "make-release wrote LGPL-SOURCE.txt" 0 "Source: https://" /usr/bin/grep -F 'Source: https://' release-out/LGPL-SOURCE.txt
check "LGPL-SOURCE.txt links to the release page" 0 "" /usr/bin/grep -qxF "Source: https://github.com/The-Black-Lodge/Hell2Pomegranate/releases/tag/v$VERSION" release-out/LGPL-SOURCE.txt
check "make-release wrote the lgpl package" 0 "" test -f release-out/lgpl-package/REBUILD.md
printf 'h2-release %s\n' "$(cat release-key.pub)" > allowed_signers
check "signed data verifies with hell2pomegranate-release namespace" 0 "Good \"hell2pomegranate-release\"" \
	/usr/bin/ssh-keygen -Y verify -f allowed_signers -I h2-release -n hell2pomegranate-release \
	-s release-out/release-data.json.sig < release-out/release-data.json
ln -s release-key key-link
check "make-release refuses a key that is a link" 1 "is a link" \
	"$REPO/scripts/make-release.sh" HEAD "$PWD/release-link-out" --skip-tests \
	--from-dylib "$PWD/release-stub/libsdkencryptedappticket.dylib" --key "$PWD/key-link" \
	--frida-source "$PWD/frida-stub"

# ---- Thunderstore package. Uses the make-release folder above, with a three-number version. ----
TS_VERSION="${VERSION%%-*}"
set_release() { # set_release FOLDER KEY VALUE: changes one field of the release in release-data.json
	/usr/bin/perl -MJSON::PP -i -0pe '
		BEGIN { ($key, $value) = splice @ARGV, 1, 2 }
		my $d = JSON::PP->new->utf8->decode($_); $d->{releases}[0]{$key} = $value;
		$_ = JSON::PP->new->utf8->canonical->pretty->encode($d);
	' "$1/release-data.json" "$2" "$3"
}
cp -R release-out ts-release
set_release ts-release version "$TS_VERSION"
mkdir ts-files
cp "$REPO/thunderstore/icon.png" "$REPO/thunderstore/README.md" ts-files/
/usr/bin/sed "s/^versionNumber = .*/versionNumber = \"$TS_VERSION\"/" "$REPO/thunderstore/thunderstore.toml" > ts-files/thunderstore.toml
printf '# Changelog\n\n## %s\n\n- Test.\n' "$TS_VERSION" > ts-files/CHANGELOG.md
cp -R release-out ts-dev-release
set_release ts-dev-release version "$TS_VERSION-dev"

check "thunderstore package refuses a version that is not three numbers" 1 "only versions with three numbers" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-dev-release" "$PWD/ts-dev.zip" --files "$PWD/ts-files"
check "thunderstore package builds as Jowday-Hell2Pomegranate" 0 "package=Jowday-Hell2Pomegranate-$TS_VERSION" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/ts.zip" --files "$PWD/ts-files"
for name in manifest.json icon.png README.md CHANGELOG.md libsdkencryptedappticket.dylib NOTICE.txt LGPL-SOURCE.txt \
	LICENSE hell2pomegranate-memory-support.json notices/THIRD_PARTY.md; do
	check "thunderstore zip has $name" 0 "" /usr/bin/grep -qxF -- "$name" <(/usr/bin/zipinfo -1 ts.zip)
done
check "thunderstore zip has no release data or LGPL package" 1 "" \
	/usr/bin/grep -E '^(release-data|lgpl-package/)' <(/usr/bin/zipinfo -1 ts.zip)
check "thunderstore manifest is correct" 0 "" /usr/bin/perl -MJSON::PP -e '
	my $m = JSON::PP->new->utf8->decode(join "", <STDIN>);
	die "name\n" unless $m->{name} eq "Hell2Pomegranate";
	die "version\n" unless $m->{version_number} eq $ARGV[0];
	die "dependencies\n" unless ref $m->{dependencies} eq "ARRAY" && !@{ $m->{dependencies} };
	die "description\n" unless length $m->{description} <= 250 && $m->{description} eq "WIP - macOS Mod Loader for Hades II";
	die "website\n" unless $m->{website_url} =~ m{\Ahttps://};
	die "keys\n" unless join(",", sort keys %$m) eq "dependencies,description,name,version_number,website_url";
' "$TS_VERSION" < <(/usr/bin/unzip -p ts.zip manifest.json)
check "thunderstore NOTICE.txt has the Hell2Pomegranate license" 0 "Copyright (c) 2026 Jen Guerra" \
	/usr/bin/unzip -p ts.zip NOTICE.txt
check "thunderstore NOTICE.txt has the third-party notices" 0 "Copyright (c) 2018 Bepis" \
	/usr/bin/unzip -p ts.zip NOTICE.txt
check "thunderstore zip has the same dylib" 0 "" /usr/bin/cmp -s \
	ts-release/libsdkencryptedappticket.dylib <(/usr/bin/unzip -p ts.zip libsdkencryptedappticket.dylib)
check "thunderstore package is the same each time" 0 "" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/ts-again.zip" --files "$PWD/ts-files"
check "thunderstore zips match" 0 "" /usr/bin/cmp -s ts.zip ts-again.zip
check "thunderstore package refuses an existing output file" 1 "must not exist" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/ts.zip" --files "$PWD/ts-files"
check "thunderstore package refuses a name without .zip" 1 "must end with .zip" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/ts-out" --files "$PWD/ts-files"
check "thunderstore package refuses a missing output folder" 1 "is not there" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/no-folder/ts.zip" --files "$PWD/ts-files"
check "thunderstore package refuses an empty release path" 1 "is missing" \
	"$REPO/scripts/make-thunderstore-package.sh" "" "$PWD/ts-empty.zip" --files "$PWD/ts-files"
ln -s ts-release ts-release-link
check "thunderstore package refuses a release folder that is a link" 1 "is a link" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release-link" "$PWD/ts-link.zip" --files "$PWD/ts-files"
cp -R ts-release ts-bad-sha
set_release ts-bad-sha dylib_sha256 "$(printf '0%.0s' {1..64})"
check "thunderstore package refuses a wrong dylib checksum" 1 "checksum is not the same" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-bad-sha" "$PWD/ts-bad-sha.zip" --files "$PWD/ts-files"
cp -R ts-release ts-notice-link
ln -s "$REPO/LICENSE" ts-notice-link/notices/extra.txt
check "thunderstore package refuses a link in notices" 1 "has a link" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-notice-link" "$PWD/ts-notice-link.zip" --files "$PWD/ts-files"
cp -R ts-release ts-dylib-link
mv ts-dylib-link/libsdkencryptedappticket.dylib ts-dylib-link/real.dylib
ln -s real.dylib ts-dylib-link/libsdkencryptedappticket.dylib
check "thunderstore package refuses a dylib that is a link" 1 "is a link" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-dylib-link" "$PWD/ts-dylib-link.zip" --files "$PWD/ts-files"
mkdir ts-no-changelog
cp ts-files/icon.png ts-files/README.md ts-files/thunderstore.toml ts-no-changelog/
printf '# Changelog\n\n## 9.9.9\n' > ts-no-changelog/CHANGELOG.md
check "thunderstore package needs a changelog heading for the version" 1 "has no \"## $TS_VERSION\" heading" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/ts-no-changelog.zip" --files "$PWD/ts-no-changelog"
mkdir ts-bad-icon
cp ts-files/README.md ts-files/CHANGELOG.md ts-files/thunderstore.toml ts-bad-icon/
/usr/bin/perl -e 'print "\x89PNG\r\n\x1a\n", pack("N", 13), "IHDR", pack("NN", 128, 128), "\0" x 5' > ts-bad-icon/icon.png
check "thunderstore package refuses an icon that is not 256 by 256" 1 "256 by 256" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/ts-bad-icon.zip" --files "$PWD/ts-bad-icon"
mkdir ts-old-toml ts-bad-name
cp ts-files/icon.png ts-files/README.md ts-files/CHANGELOG.md ts-old-toml/
cp ts-files/icon.png ts-files/README.md ts-files/CHANGELOG.md ts-bad-name/
/usr/bin/sed "s/^versionNumber = .*/versionNumber = \"9.9.9\"/" ts-files/thunderstore.toml > ts-old-toml/thunderstore.toml
/usr/bin/sed "s/^name = .*/name = \"Hell2 Pomegranate\"/" ts-files/thunderstore.toml > ts-bad-name/thunderstore.toml
check "thunderstore package refuses a toml version that is not the release version" 1 "but the release is $TS_VERSION" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/ts-old-toml.zip" --files "$PWD/ts-old-toml"
check "thunderstore package refuses a package name with a space" 1 "only letters, numbers" \
	"$REPO/scripts/make-thunderstore-package.sh" "$PWD/ts-release" "$PWD/ts-bad-name.zip" --files "$PWD/ts-bad-name"
check "thunderstore.toml has the libraries and ai-generated categories" 0 "" \
	/usr/bin/grep -qxF -- 'categories = ["libraries", "ai-generated"]' "$REPO/thunderstore/thunderstore.toml"
check "thunderstore.toml uses Jowday-Hell2Pomegranate" 0 "" /usr/bin/perl -0ne 'exit !(/^namespace = "Jowday"$/m && /^name = "Hell2Pomegranate"$/m)' \
	"$REPO/thunderstore/thunderstore.toml"
check "no thunderstore zip was made when a check failed" 1 "" /bin/ls ts-dev.zip ts-bad-sha.zip ts-notice-link.zip \
	ts-dylib-link.zip ts-no-changelog.zip ts-bad-icon.zip ts-link.zip ts-empty.zip ts-old-toml.zip ts-bad-name.zip
check "the repository thunderstore folder has the page files" 0 "" test -f "$REPO/thunderstore/icon.png" \
	-a -f "$REPO/thunderstore/README.md" -a -f "$REPO/thunderstore/CHANGELOG.md" -a -f "$REPO/thunderstore/thunderstore.toml"

mkdir -p bad-notices/notices bad-notices/src/borrowed/rom bad-notices/src/borrowed/h2m \
	bad-notices/src/lua bad-notices/src/borrowed/rom/lua/bindings/toml \
	bad-notices/src/borrowed/h2m/lua_extensions/bindings/hades
cp "$REPO/LICENSE" bad-notices/LICENSE
cp "$REPO"/notices/* bad-notices/notices/ || true
# Keep every notice file the checker requires.
cp "$REPO"/notices/frida-COPYING.txt "$REPO"/notices/rust-*.txt bad-notices/notices/ 2>/dev/null || true
cp "$REPO"/notices/* bad-notices/notices/
cp "$REPO/src/borrowed/rom/LICENSE" bad-notices/src/borrowed/rom/LICENSE
cp "$REPO/src/borrowed/h2m/LICENSE" bad-notices/src/borrowed/h2m/LICENSE
cp "$REPO/src/lua/LICENSE-lua" bad-notices/src/lua/LICENSE-lua
cp "$REPO/src/borrowed/rom/lua/bindings/toml/toml_lua.cpp" bad-notices/src/borrowed/rom/lua/bindings/toml/
cp "$REPO/src/borrowed/h2m/lua_extensions/bindings/hades/tethers.hpp" bad-notices/src/borrowed/h2m/lua_extensions/bindings/hades/
printf 'x' > bad-notices/LICENSE
check "check-notices stops when LICENSE is wrong" 1 "notice does not match" \
	"$REPO/scripts/check-notices.sh" "$PWD/bad-notices"
for script in install uninstall; do
	check "the old $script prototype doesn't run" 1 "did not change any files" "$REPO/prototypes/09-injection/$script.sh"
done

# No script can delete folders, and the loader can't delete everything in one. Only these files can delete at all.
# This is a text search. It can miss a delete that is built at run time, or that uses a different spelling.
shell="$(find "$REPO/scripts" "$REPO/tests" "$REPO/prototypes" "$REPO/cmake" "$REPO/run-tests" -type f)"
check "scripts never delete folders" 1 "" /usr/bin/xargs /usr/bin/grep -nE '(^|[^A-Za-z_])rm +(-[A-Za-z-]+ +)*-[A-Za-z]*[rR]|[-]delete|REMOVE[_]RECURSE|git +clean|rsyn[c]' <<< "$shell"
check "scripts never use recursive delete helpers" 1 "" /usr/bin/grep -rnE 'remove[_]tree|rmtree|File::Path' "$REPO/scripts"
check "the loader never deletes folders" 1 "" /usr/bin/grep -rnE 'filesystem::remove[_]all|system\([^)]*rm' "$REPO/src"
found="$(/usr/bin/grep -rlE 'filesystem::remove\(|[^a-z_>.]unlink\(|[^a-z_>.]rmdir\(' "$REPO/src" | sed "s#^$REPO/##" | sort | tr '\n' ' ')"
check "only these loader files can delete a file" 0 "" test "$found" = "src/borrowed/rom/logger/logger.cpp src/core/probe_log.c src/seams/paths/paths.cpp "
# with-temp-folder.pl may unlink and rmdir under the folder that it made. No other script may.
perl_delete="$(/usr/bin/grep -lE '(^|[^[:alnum:]_])unlink[[:space:](]|([^[:alnum:]_])rmdir[[:space:](]' "$REPO"/scripts/* | sed "s#^$REPO/##" | sort | tr '\n' ' ')"
check "only the temp-folder script may unlink or rmdir" 0 "" test "$perl_delete" = "scripts/with-temp-folder.pl "

exit "$failed"
