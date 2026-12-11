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
check "details.md names the same version" 0 "" /usr/bin/perl -e '
	open my $dh, "<", $ARGV[0] or die $!;
	local $/; my $doc = <$dh>;
	open my $hh, "<", $ARGV[1] or die $!;
	my $code = <$hh>;
	my ($want) = $code =~ /#define HELL2POMEGRANATE_VERSION "([^"]+)"/;
	my ($got) = $doc =~ /\*\*Version:\*\* `([^`]+)`/;
	die "details has $got and version.h has $want\n" if !defined $got || !defined $want || $got ne $want;
' "$REPO/docs/details.md" "$REPO/src/core/version.h"
compile_release_dylib() { # SRC OUT [MINOS] [REEXPORT yes|no]
	local src="$1" out="$2" minos="${3:-13.3}" reexport="${4:-yes}" dir
	dir="$(dirname "$out")"
	if [ "$reexport" = yes ]; then
		printf 'int orig_probe(void) { return 1; }\n' > "$dir/orig.c"
		/usr/bin/clang -dynamiclib -arch arm64 -mmacosx-version-min="$minos" \
			-install_name @loader_path/libsdkencryptedappticket.orig.dylib \
			-o "$dir/orig.dylib" "$dir/orig.c"
		/usr/bin/clang -dynamiclib -arch arm64 -mmacosx-version-min="$minos" \
			-install_name @rpath/libsdkencryptedappticket.dylib \
			-Wl,-reexport_library,"$dir/orig.dylib" -o "$out" "$src"
	else
		/usr/bin/clang -dynamiclib -arch arm64 -mmacosx-version-min="$minos" \
			-install_name @rpath/libsdkencryptedappticket.dylib -o "$out" "$src"
	fi
}
mkdir release-stub
printf 'const char hell2pomegranate_version[] = "%s";\nint hell2pomegranate_probe(void) { return 1; }\n' "$VERSION" > release-stub/stub.c
check "compile a thin arm64 test dylib" 0 "" compile_release_dylib release-stub/stub.c release-stub/libsdkencryptedappticket.dylib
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
check "compile a test dylib with many strings" 0 "" compile_release_dylib big-stub/stub.c big-stub/libsdkencryptedappticket.dylib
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
mkdir bad-minos
printf 'int hell2pomegranate_probe(void) { return 1; }\n' > bad-minos/stub.c
check "compile a dylib with the wrong minimum macOS" 0 "" compile_release_dylib bad-minos/stub.c bad-minos/libsdkencryptedappticket.dylib 11.0
check "ad-hoc sign the old-minimum dylib" 0 "" /usr/bin/codesign -s - --force bad-minos/libsdkencryptedappticket.dylib
check "check-release-dylib rejects the wrong minimum macOS" 1 "must be 13.3" \
	"$REPO/scripts/check-release-dylib.sh" bad-minos/libsdkencryptedappticket.dylib
mkdir bad-export
printf 'int hell2pomegranate_probe(void) { return 1; }\n' > bad-export/stub.c
check "compile a dylib with no re-export" 0 "" compile_release_dylib bad-export/stub.c bad-export/libsdkencryptedappticket.dylib 13.3 no
check "ad-hoc sign the dylib with no re-export" 0 "" /usr/bin/codesign -s - --force bad-export/libsdkencryptedappticket.dylib
check "check-release-dylib rejects a missing re-export" 1 "does not re-export" \
	"$REPO/scripts/check-release-dylib.sh" bad-export/libsdkencryptedappticket.dylib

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

# ---- Release data keeps the earlier releases (make-release.sh --previous) ----
printf 'hell2pomegranate namespaces="hell2pomegranate-release" %s\n' "$(cat release-key.pub)" > test_signers
sign_list() { # sign_list JSON-FILE SIGNED-FILE
	/usr/bin/ssh-keygen -q -Y sign -f "$PWD/release-key" -n hell2pomegranate-release "$1"
	{ echo "H2-SIGNED-1"; cat "$1.sig"; cat "$1"; } > "$2"
}
cat > earlier.json <<'JSON'
{"project":"hell2pomegranate","format":1,"number":4,"date":"2026-12-03","games":[{"x":1}],
 "releases":[{"version":"0.0.1","type":"final","commit":"0000000000000000000000000000000000000000",
 "url":"https://github.com/The-Black-Lodge/hell2pomegranate/releases/download/v0.0.1/libsdkencryptedappticket.dylib",
 "sha256":"00","size":1}]}
JSON
sign_list earlier.json earlier.signed
merge() { # merge OUTPUT-FOLDER [OPTIONS...]
	local out="$1"; shift
	"$REPO/scripts/make-release.sh" HEAD "$PWD/$out" --skip-tests \
		--from-dylib "$PWD/release-stub/libsdkencryptedappticket.dylib" --key "$PWD/release-key" \
		--frida-source "$PWD/frida-stub" --allowed-signers "$PWD/test_signers" "$@"
}
check "make-release adds this release to the earlier releases" 0 "release package ready" merge merged-out --previous "$PWD/earlier.signed"
check "the new list keeps the earlier release, extra fields, and a higher number" 0 "" /usr/bin/perl -MJSON::PP -e '
	local $/; my $d = decode_json(<STDIN>);
	my @v = map { $_->{version} } @{ $d->{releases} };
	die "versions: @v\n" unless "@v" eq "0.0.1 $ARGV[0]";
	die "number: $d->{number}\n" unless $d->{number} == 5;
	die "games lost\n" unless $d->{games}[0]{x} == 1;
' "$VERSION" < merged-out/release-data.json
check "the new list verifies" 0 "Good" /usr/bin/ssh-keygen -Y verify -f test_signers -I hell2pomegranate \
	-n hell2pomegranate-release -s merged-out/release-data.json.sig < merged-out/release-data.json
check "make-release takes a higher --number" 0 "" merge number-out --previous "$PWD/earlier.signed" --number 9
check "the higher number is used" 0 "" /usr/bin/grep -qE '"number" : 9,' number-out/release-data.json
check "make-release refuses a number that is not higher" 1 "must be higher than 4" \
	merge low-out --previous "$PWD/earlier.signed" --number 4
sed "s/0.0.1/$VERSION/g" earlier.json > same.json
sign_list same.json same.signed
check "make-release refuses a version that is already in the list" 1 "already in the release data" \
	merge same-out --previous "$PWD/same.signed"
sed 's/"number":4/"number":40/' earlier.signed > changed.signed
check "make-release refuses earlier data with a wrong signature" 1 "signature of the earlier release data is not correct" \
	merge changed-out --previous "$PWD/changed.signed"
check "the wrong signature stops before any output" 1 "" test -e changed-out
check "make-release refuses earlier data with the real keys only" 1 "is not correct" \
	"$REPO/scripts/make-release.sh" HEAD "$PWD/real-keys-out" --skip-tests --previous "$PWD/earlier.signed" \
	--from-dylib "$PWD/release-stub/libsdkencryptedappticket.dylib" --frida-source "$PWD/frida-stub"
ln -s earlier.signed earlier-link.signed
check "make-release refuses earlier data that is a link" 1 "is a link" merge link-out --previous "$PWD/earlier-link.signed"

# ---- ./make-release stops before it builds when something is wrong. Without a terminal, it never publishes. ----
tool() { /usr/bin/perl "$REPO/make-release" --previous "$PWD/earlier.signed" --allowed-signers "$PWD/test_signers" "$@" < /dev/null; }
check "make-release --dry-run shows the next versions" 0 "Next versions: patch 0.0.2, minor 0.1.0, major 1.0.0" tool --dry-run
check "make-release --dry-run shows the list number" 0 "number 4" tool --dry-run
check "make-release checks the real release data with the real keys" 0 "The newest release is " \
	/usr/bin/perl "$REPO/make-release" --dry-run < /dev/null
check "make-release needs --version without a terminal" 1 "Give the version with --version" tool
check "make-release refuses a known version" 1 "already in the release data" tool --version 0.0.1
check "make-release refuses an older version" 1 "is not newer than 0.0.1" tool --version 0.0.0
check "make-release refuses other version forms" 1 "is not X.Y.Z" tool --version 1.0
check "make-release refuses build data in a version" 1 "is not X.Y.Z" tool --version 1.0.0+1
check "make-release refuses a missing key" 1 "release key is missing" tool --version 9.9.9 --key "$PWD/no-key"
check "make-release refuses a key that is a link" 1 "release key is missing, or it is a link" tool --version 9.9.9 --key "$PWD/key-link"
check "make-release needs a key" 1 "Give the release key" tool --version 9.9.9
check "make-release does not change the version files without a terminal" 1 "has version $VERSION" tool --version 9.9.9 --key "$PWD/release-key"
H2_RELEASE_TOOL_SELF_TEST=1 /usr/bin/perl "$REPO/make-release" < /dev/null > self-test 2>&1 || true
check "make-release reads Git output without a line end" 0 "" /usr/bin/grep -qxE 'branch=\[[^]]*\]' self-test
check "make-release reads the version in version.h" 0 "" /usr/bin/grep -qxF "version src/core/version.h=[$VERSION]" self-test
check "make-release reads the version in details.md" 0 "" /usr/bin/grep -qxF "version docs/details.md=[$VERSION]" self-test
check "make-release can set the version in every version file" 0 "" /usr/bin/grep -qxF "set-check=[ok]" self-test
check "make-release compares a draft before it publishes" 0 "" /usr/bin/perl -e '
	open my $fh, "<", $ARGV[0] or die $!;
	local $/; my $text = <$fh>;
	my $start = index $text, "Upload a draft";
	my $download = index $text, q{'"'"'release'"'"', '"'"'download'"'"'}, $start;
	my $edit = index $text, "--draft=false", $start;
	my $data = index $text, "Publish the signed release data", $start;
	exit 1 if $start < 0 || $download < $start || $edit < $download || $data < $edit;
	exit 1 if $text =~ /--draft'"'"' if \$opt\{draft\}/;
' "$REPO/make-release"
check "make-release refuses wrong signed data" 1 "is not correct" \
	/usr/bin/perl "$REPO/make-release" --dry-run --previous "$PWD/changed.signed" --allowed-signers "$PWD/test_signers" < /dev/null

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
shell="$(find "$REPO/scripts" "$REPO/tests" "$REPO/prototypes" "$REPO/cmake" "$REPO/run-tests" "$REPO/make-release" -type f)"
check "scripts never delete folders" 1 "" /usr/bin/xargs /usr/bin/grep -nE '(^|[^A-Za-z_])rm +(-[A-Za-z-]+ +)*-[A-Za-z]*[rR]|[-]delete|REMOVE[_]RECURSE|git +clean|rsyn[c]' <<< "$shell"
check "scripts never use recursive delete helpers" 1 "" /usr/bin/grep -rnE 'remove[_]tree|rmtree|File::Path' "$REPO/scripts"
check "the loader never deletes folders" 1 "" /usr/bin/grep -rnE 'filesystem::remove[_]all|system\([^)]*rm' "$REPO/src"
found="$(/usr/bin/grep -rlE 'filesystem::remove\(|[^a-z_>.]unlink\(|[^a-z_>.]rmdir\(' "$REPO/src" | sed "s#^$REPO/##" | sort | tr '\n' ' ')"
check "only these loader files can delete a file" 0 "" test "$found" = "src/borrowed/rom/logger/logger.cpp src/core/probe_log.c src/seams/hell2pomegranate/gui_prefs.cpp src/seams/paths/paths.cpp "
# with-temp-folder.pl may unlink and rmdir under the folder that it made. No other script may.
perl_delete="$(/usr/bin/grep -lE '(^|[^[:alnum:]_])unlink[[:space:](]|([^[:alnum:]_])rmdir[[:space:](]' "$REPO"/scripts/* "$REPO/make-release" | sed "s#^$REPO/##" | sort | tr '\n' ' ')"
check "only the temp-folder script may unlink or rmdir" 0 "" test "$perl_delete" = "scripts/with-temp-folder.pl "

exit "$failed"
