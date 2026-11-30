#!/bin/bash
# Tests scripts/install.sh and scripts/uninstall.sh with made-up files. Only ./run-tests should run this.
set -euo pipefail
case "${H2_TEST_RUN:-}" in
	*/h2macos-tests-*/scripts) ;;
	*) echo "Use ./run-tests." >&2; exit 1 ;;
esac
[ "$HOME" = "$H2_TEST_RUN/home" ] || { echo "The home folder is not safe." >&2; exit 1; }

failed=0
check() { # check NAME EXPECTED ACTUAL
	[ "$2" = "$3" ] || { echo "  not ok: $1 (expected '$2', got '$3')"; failed=1; }
}
content() { cat "$1" 2>/dev/null || echo missing; }

# A test version of pgrep: the game is open if this file exists.
mkdir "$H2_TEST_RUN/bin"
printf '#!/bin/bash\n[ -e "%s/game-open" ]\n' "$H2_TEST_RUN" > "$H2_TEST_RUN/bin/pgrep"
chmod +x "$H2_TEST_RUN/bin/pgrep"
export PATH="$H2_TEST_RUN/bin:$PATH"

test_scripts() {
	local dir="$1"
	export HOME="$dir/home" GAME="$dir/steam/Hades II.app"
	local fw="$GAME/Contents/Frameworks" name=libsdkencryptedappticket
	mkdir -p "$HOME" "$fw" "$dir/repo/build"
	cp -R "$REPO/scripts" "$dir/repo/scripts"
	echo original > "$fw/$name.dylib"
	echo proxy1 > "$dir/repo/build/$name.dylib"

	"$dir/repo/scripts/install.sh" > /dev/null
	check "install adds h2macos" proxy1 "$(content "$fw/$name.dylib")"
	check "install keeps the original" original "$(content "$fw/$name.orig.dylib")"
	check "install makes a backup" original "$(content "$HOME/Library/Application Support/h2macos/backup/$name.dylib")"

	echo proxy2 > "$dir/repo/build/$name.dylib"
	"$dir/repo/scripts/install.sh" > /dev/null
	check "a second install updates h2macos" proxy2 "$(content "$fw/$name.dylib")"
	check "a second install keeps the original" original "$(content "$fw/$name.orig.dylib")"

	touch "$H2_TEST_RUN/game-open"
	echo proxy3 > "$dir/repo/build/$name.dylib"
	local status=0
	"$dir/repo/scripts/install.sh" > /dev/null 2>&1 || status=$?
	check "install stops if the game is open" 1 "$status"
	check "...without any changes" proxy2 "$(content "$fw/$name.dylib")"
	rm "$H2_TEST_RUN/game-open"

	"$dir/repo/scripts/uninstall.sh" > /dev/null
	check "uninstall puts back the original" original "$(content "$fw/$name.dylib")"
	check "uninstall leaves no extra file" missing "$(content "$fw/$name.orig.dylib")"
	"$dir/repo/scripts/uninstall.sh" > /dev/null
	check "a second uninstall changes nothing" original "$(content "$fw/$name.dylib")"
}

# Names that often cause problems. The two accented names use the two ways of storing an accented letter.
number=0
for name in plain 'two words' "it's \"quoted\"" 'dollar $HOME `tick`' $'caf\xc3\xa9' $'cre\xcc\x80me' '日本語' 'Имя' 'game 🎮' \
	"long-$(printf 'x%.0s' {1..150})"; do
	number=$((number + 1))
	test_scripts "$H2_TEST_RUN/$number/$name"
done
exit "$failed"
