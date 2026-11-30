#!/bin/bash
# Tests the checks on build inputs with made-up files. It doesn't build h2macos. Only ./run-tests should run this.
set -euo pipefail
case "${H2_TEST_RUN:-}" in
	*/h2macos-tests-*/build) ;;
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
rm copy    # or it would be used again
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
	"$CMAKE" "-DLIST=$PWD/list" "-DCANDIDATES=$1" "-DOUTPUT=$PWD/stub" -DNAME=x -DCHECK_ONLY=ON -P "$REPO/cmake/make-link-stub.cmake"
}
for name in game "two words" "it's \"quoted\"" 'dollar $HOME `tick`' $'caf\xc3\xa9' $'cre\xcc\x80me' 日本語 "game 🎮"; do
	mkdir -p "$name"
	printf original > "$name/original"
	printf proxy > "$name/proxy"
	printf 'original!' > "$name/newer"
	echo "# a comment
$(/usr/bin/shasum -a 256 "$name/original" | cut -d' ' -f1) 8 1145355 1" > list
	check "a known original ($name)" 0 "" stub "$PWD/$name/original"
	check "h2macos first, then the original ($name)" 0 "" stub "$PWD/$name/proxy|$PWD/$name/original"
	check "a missing file, then the original ($name)" 0 "" stub "$PWD/$name/none|$PWD/$name/original"
	for wrong in proxy newer none .; do
		check "a wrong library: $wrong ($name)" 1 "did not find a known original" stub "$PWD/$name/$wrong"
	done
	check "the game's files don't change ($name)" 0 "originalproxyoriginal!" cat "$name/original" "$name/proxy" "$name/newer"
	check "no stub is left ($name)" 1 "" test -e stub.tmp
done
echo "$(/usr/bin/shasum -a 256 game/original | cut -d' ' -f1) 9 1145355 1" > list
check "a wrong size" 1 "did not find a known original" stub "$PWD/game/original"
echo "old stub" > stub
check "an old stub is never used" 1 "did not find" stub "$PWD/game/proxy"
check "...because it's deleted first" 1 "" test -e stub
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

exit "$failed"
