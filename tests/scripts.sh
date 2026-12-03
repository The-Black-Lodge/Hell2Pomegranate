#!/bin/bash
# Tests scripts/install.sh and scripts/uninstall.sh with made-up files. Only ./run-tests should run this. Each case
# has its own new folder, so this file never deletes anything. ./run-tests deletes the whole test folder at the end.
set -euo pipefail
case "${H2_TEST_RUN:-}" in
	*/hell2pomegranate-tests-*/scripts) ;;
	*) echo "Use ./run-tests." >&2; exit 1 ;;
esac
[ "$HOME" = "$H2_TEST_RUN/home" ] || { echo "The home folder is not safe." >&2; exit 1; }

failed=0
check() { # check NAME EXPECTED ACTUAL
	[ "$2" = "$3" ] || { echo "  not ok: $LABEL: $1 (expected '$2', got '$3')"; failed=1; }
}
content() { cat "$1" 2>/dev/null || echo missing; }
sha() { /usr/bin/shasum -a 256 < "$1" | cut -d' ' -f1; }

# Test versions of some programs, which use the files in the case's own CASE_STATE folder:
#   game  => closed, open or error, for pgrep
#   count => how many times cp and mv have run
#   fail  => NUMBER before|after fail|stop: the call to fail at, or to stop the script at
#   event => a script that cp runs after each copy
BIN="$H2_TEST_RUN/bin"
mkdir "$BIN"
cat > "$BIN/pgrep" <<'PROGRAM'
#!/bin/bash
case "$(cat "$CASE_STATE/game")" in
	open) exit 0 ;;
	closed) exit 1 ;;
	*) exit 3 ;;
esac
PROGRAM
for program in cp mv; do
	cat > "$BIN/$program" <<PROGRAM
#!/bin/bash
n=\$((\$(cat "\$CASE_STATE/count") + 1))
echo "\$n" > "\$CASE_STATE/count"
read -r number when how < "\$CASE_STATE/fail"
act() { [ "\$how" != stop ] || kill -KILL "\$PPID"; exit 1; }
[ "\$n \$when" != "\$number before" ] || act
/bin/$program "\$@" || exit
[ "\$n \$when" != "\$number after" ] || act
[ $program != cp ] || [ ! -f "\$CASE_STATE/event" ] || /bin/bash "\$CASE_STATE/event"
PROGRAM
done
chmod +x "$BIN"/*
export PATH="$BIN:$PATH"

steam() { # steam MANIFEST [FLAGS] [TARGET]
	echo "\"AppState\" { \"appid\" \"1145350\" \"StateFlags\" \"${2:-4}\" \"buildid\" \"10\" ${3-\"TargetBuildID\" \"10\"} \"LastOwner\" \"PRIVATE\"
	\"InstalledDepots\" { \"5\" { \"manifest\" \"9\" } \"1145355\" { \"manifest\" \"$1\" \"size\" \"3\" } } }" > "$RECORD"
}
known() { echo "$(sha "$1") $(stat -f %z "$1") 1145355 $2" >> "$DIR/repo/cmake/game-libraries.txt"; }

# Starts a case in a new folder, with the old original (manifest 1) and the new one (manifest 2). The game has the
# old one.
CASE=0
fresh() {
	CASE=$((CASE + 1))
	DIR="$BASE/$CASE"
	export CASE_STATE="$DIR/state" HOME="$DIR/home" GAME="$DIR/steam/steamapps/common/Hades II/Hades II.app"
	RECORD="$DIR/steam/steamapps/appmanifest_1145350.acf"
	FW="$GAME/Contents/Frameworks"
	ACTIVE="$FW/libsdkencryptedappticket.dylib"
	ORIG="$FW/libsdkencryptedappticket.orig.dylib"
	BACKUP="$HOME/Library/Application Support/Hell2Pomegranate/backup"
	mkdir -p "$CASE_STATE" "$HOME" "$FW" "$DIR/repo/build" "$DIR/repo/cmake" "$DIR/away"
	echo closed > "$CASE_STATE/game"
	echo 0 > "$CASE_STATE/count"
	echo "0 none none" > "$CASE_STATE/fail"
	/bin/cp -R "$REPO/scripts" "$DIR/repo/scripts"
	echo original-1 > "$DIR/original-1"
	echo original-2 > "$DIR/original-2"
	echo "# a comment" > "$DIR/repo/cmake/game-libraries.txt"
	known "$DIR/original-1" 1
	known "$DIR/original-2" 2
	/bin/cp "$DIR/original-1" "$ACTIVE"
	build 1
	steam 1
}
away() { /bin/mv "$1" "$DIR/away/$(basename "$1")"; } # makes a file or folder missing, without deleting it
build() { echo "hell2pomegranate-$1" > "$DIR/repo/build/libsdkencryptedappticket.dylib"; }
update() { /bin/cp "$DIR/original-2" "$ACTIVE"; steam 2; } # Steam installs a new version
run() { # run SCRIPT [ARGUMENT...]: sets STATUS
	STATUS=0
	"$DIR/repo/scripts/$1.sh" "${@:2}" > "$CASE_STATE/out" 2>&1 || STATUS=$?
	[ "$STATUS" -eq 0 ] || STATUS=1
	! grep -q PRIVATE "$CASE_STATE/out" || check "no private data is shown" yes no
	check "no temporary files are left" "" "$(ls -A "$FW" | grep '^\.hell2pomegranate-' || true)"
}
files() { echo "$(content "$ACTIVE") $(content "$ORIG")"; }
saved() { content "$BACKUP/originals/$(sha "$DIR/$1").dylib"; }
refuses() { # refuses NAME SCRIPT TEXT: it stops, says why, and changes nothing in the game
	local before
	before="$(files)"
	run "$2"
	check "$1: $2 stops" 1 "$STATUS"
	check "$1: $2 changes nothing" "$before" "$(files)"
	grep -qF "$3" "$CASE_STATE/out" || check "$1: $2 says why" "$3" "$(cat "$CASE_STATE/out")"
	grep -qF "Verify integrity of game files" "$CASE_STATE/out" || check "$1: $2 explains the Steam file check" yes no
}

normal() {
	fresh
	run install
	check "install" "0 hell2pomegranate-1 original-1" "$STATUS $(files)"
	check "install saves the original" original-1 "$(saved original-1)"
	build 2
	run install
	check "a second install only replaces Hell2Pomegranate" "0 hell2pomegranate-2 original-1" "$STATUS $(files)"
	run uninstall
	check "uninstall" "0 original-1 original-1" "$STATUS $(files)"
	check "uninstall keeps the saved original" original-1 "$(saved original-1)"
	run uninstall
	check "a second uninstall changes nothing" "0 original-1 original-1" "$STATUS $(files)"

	# Steam restores or updates the library after Hell2Pomegranate is installed.
	run install
	update
	check "before: an old renamed file" "original-2 original-1" "$(files)"
	run uninstall
	check "uninstall never replaces a newer original" "0 original-2 original-1" "$STATUS $(files)"
	run install
	check "install uses the newer original" "0 hell2pomegranate-2 original-2" "$STATUS $(files)"
	check "install saves the newer original" original-2 "$(saved original-2)"
	check "install keeps the older saved original" original-1 "$(saved original-1)"
	run uninstall
	check "uninstall restores the newer original" "0 original-2 original-2" "$STATUS $(files)"
}

# Names that often cause problems. The two accented names use the two ways of storing an accented letter.
number=0
for name in plain 'two words' "it's \"quoted\"" 'dollar $HOME `tick`' $'caf\xc3\xa9' $'cre\xcc\x80me' '日本語' 'Имя' 'game 🎮' '[a]*' \
	"long-$(printf 'x%.0s' {1..150})"; do
	number=$((number + 1))
	BASE="$H2_TEST_RUN/$number/$name" LABEL="${name:0:20}"
	normal
done

# ---- A given dylib, such as a release build ----
BASE="$H2_TEST_RUN/given" LABEL=given
given_refuses() { # given_refuses NAME TEXT PATH...: install stops, says why, and changes nothing in the game
	local before
	before="$(files)"
	run install "${@:3}"
	check "$1: install stops" 1 "$STATUS"
	check "$1: install changes nothing" "$before" "$(files)"
	grep -qF "$2" "$CASE_STATE/out" || check "$1: install says why" "$2" "$(cat "$CASE_STATE/out")"
}
fresh; echo hell2pomegranate-release > "$DIR/release.dylib"
run install "$DIR/release.dylib"
check "install uses the given dylib" "0 hell2pomegranate-release original-1" "$STATUS $(files)"
check "install leaves the given dylib" hell2pomegranate-release "$(content "$DIR/release.dylib")"
run uninstall
check "uninstall removes the given dylib" "0 original-1 original-1" "$STATUS $(files)"
fresh; echo hell2pomegranate-release > "$DIR/release.dylib"
STATUS=0
(cd "$DIR" && "$DIR/repo/scripts/install.sh" release.dylib) > "$CASE_STATE/out" 2>&1 || STATUS=1
check "install accepts a relative path" "0 hell2pomegranate-release original-1" "$STATUS $(files)"
fresh; echo hell2pomegranate-release > "$DIR/release.dylib"; ln -s "$DIR/release.dylib" "$DIR/link.dylib"
given_refuses "a given dylib that is a link" "is a link" "$DIR/link.dylib"
fresh
given_refuses "a given dylib that is missing" "is missing" "$DIR/none.dylib"
fresh; mkdir "$DIR/folder.dylib"
given_refuses "a given dylib that is a folder" "or a folder" "$DIR/folder.dylib"
fresh
given_refuses "a given dylib that is the game library" "is the game library" "$DIR/original-1"
fresh; echo hell2pomegranate-release > "$DIR/release.dylib"
given_refuses "two arguments" "usage" "$DIR/release.dylib" extra

# ---- An active library that the scripts do not recognize ----
# It is replaced, but only after the scripts keep a copy of it.
BASE="$H2_TEST_RUN/unknown" LABEL=unknown
replaced() { content "$BACKUP/replaced/$(sha "$DIR/$1").dylib"; }
for script in install uninstall; do
	fresh; run install; echo someone-else > "$ACTIVE"; /bin/cp "$ACTIVE" "$DIR/someone-else"
	run $script
	expected="hell2pomegranate-1 original-1"
	[ $script = install ] || expected="original-1 original-1"
	check "$script replaces a build it does not know" "0 $expected" "$STATUS $(files)"
	check "...and keeps a copy of it first" someone-else "$(replaced someone-else)"
	grep -qF "kept a copy" "$CASE_STATE/out" || check "...and says so" yes no
	check "...and leaves no temporary files in the backup" "" "$(ls -A "$BACKUP/replaced" | grep '^\.hell2pomegranate-' || true)"
done
fresh; run install; echo someone-else > "$ACTIVE"; /bin/cp "$ACTIVE" "$DIR/someone-else"
mkdir -p "$BACKUP/replaced"; echo different > "$BACKUP/replaced/$(sha "$DIR/someone-else").dylib"
refuses "a damaged copy of the replaced library" install "saved copy of the replaced library is not correct"
check "...and the damaged copy is not replaced" different "$(replaced someone-else)"
fresh; echo not-marked > "$DIR/plain.dylib"
run install "$DIR/plain.dylib"
check "a dylib without the version mark is installed" "0 not-marked original-1" "$STATUS $(files)"
grep -qF "does not have a Hell2Pomegranate version mark" "$CASE_STATE/out" || check "...with a warning" yes no
fresh; echo hell2pomegranate-version:9 > "$DIR/marked.dylib"
run install "$DIR/marked.dylib"
! grep -qF "Warning" "$CASE_STATE/out" || check "a marked dylib gives no warning" "" "$(cat "$CASE_STATE/out")"
fresh; echo hell2pomegranate-version:9 > "$DIR/marked.dylib"; echo "$(printf 0%.0s {1..64})  marked.dylib" > "$DIR/marked.dylib.sha256"
run install "$DIR/marked.dylib"
check "a dylib that does not match its SHA-256 file is installed" "0 hell2pomegranate-version:9 original-1" "$STATUS $(files)"
grep -qF "does not match its SHA-256 file" "$CASE_STATE/out" || check "...with a warning" yes no
fresh; echo hell2pomegranate-version:9 > "$DIR/marked.dylib"; echo "$(sha "$DIR/marked.dylib")  marked.dylib" > "$DIR/marked.dylib.sha256"
run install "$DIR/marked.dylib"
! grep -qF "Warning" "$CASE_STATE/out" || check "a matching SHA-256 file gives no warning" "" "$(cat "$CASE_STATE/out")"

# ---- Files that aren't clear ----
BASE="$H2_TEST_RUN/cases" LABEL=cases
for script in install uninstall; do
	fresh; echo unknown > "$ACTIVE"
	refuses "an unknown active library with no original" $script "did not find the right original"
	fresh; steam 2
	refuses "an original for a different version" $script "did not find the right original"
	fresh; steam 3
	refuses "a version that is not listed" $script "did not find the right original"
	fresh; run install; away "$BACKUP/originals"; steam 2
	refuses "Hell2Pomegranate with only an old original" $script "did not find the right original"
	fresh; run install; away "$ORIG"; away "$BACKUP/originals"
	refuses "Hell2Pomegranate with no original" $script "did not find the right original"
	fresh; away "$ACTIVE"
	refuses "a missing library" $script "missing"
	fresh; away "$ACTIVE"; ln -s "$DIR/original-1" "$ACTIVE"
	refuses "a link" $script "not a file"
	fresh; ln -s "$DIR/original-1" "$ORIG"
	refuses "a renamed library that is a link" $script "not a file"
	for flags in 2 6 1030; do
		fresh; steam 1 $flags
		refuses "Steam state $flags" $script "Steam is not ready"
	done
	fresh; steam 1 4 '"TargetBuildID" "11"'
	refuses "a Steam update" $script "Steam is not ready"
	fresh; steam 1 4 '"TargetBuildID" ""'
	refuses "a target that is not clear" $script "Steam is not ready"
	fresh; echo x > "$RECORD"
	refuses "a damaged Steam record" $script "Steam is not ready"
	fresh; away "$RECORD"
	refuses "no Steam record" $script "Steam is not ready"
	fresh; echo open > "$CASE_STATE/game"
	refuses "the game is open" $script "is open"
	fresh; echo error > "$CASE_STATE/game"
	refuses "pgrep fails" $script "cannot find if"
done
fresh; steam 1 4 ''; run install
check "Steam can leave out the target" "0 hell2pomegranate-1 original-1" "$STATUS $(files)"
fresh; away "$DIR/repo/build/libsdkencryptedappticket.dylib"
refuses "no build" install "There is no build"
fresh; /bin/cp "$DIR/original-1" "$DIR/repo/build/libsdkencryptedappticket.dylib"
refuses "a build that is the game's library" install "not Hell2Pomegranate"
fresh; run install; echo unknown > "$ORIG"; /bin/cp "$ORIG" "$DIR/unknown"; run install
check "a wrong renamed file is replaced from the saved original" "0 hell2pomegranate-1 original-1" "$STATUS $(files)"
check "...and kept" unknown "$(saved unknown)"
echo unknown > "$ORIG"; run uninstall
check "uninstall uses the saved original, and leaves the other file" "0 original-1 unknown" "$STATUS $(files)"
fresh; run install; echo damaged > "$BACKUP/originals/$(sha "$DIR/original-1").dylib"
refuses "a damaged saved copy" uninstall "saved copy of the original is not correct"
check "a damaged saved copy isn't replaced" damaged "$(saved original-1)"

# ---- A failure or stop at every copy and move ----
BASE="$H2_TEST_RUN/steps"
for script in install update-install uninstall; do
	for how in fail stop; do
		for when in before after; do
			reached=0
			for step in $(seq 1 20); do
				fresh
				[ $script = install ] || run install
				[ $script != update-install ] || { update; build 2; }
				echo 0 > "$CASE_STATE/count"
				echo "$step $when $how" > "$CASE_STATE/fail"
				name="${script#update-}"
				LABEL="$script, $how $when step $step"
				status=0
				{ "$DIR/repo/scripts/$name.sh" > /dev/null 2>&1; } 2> /dev/null || status=$?
				echo "0 none none" > "$CASE_STATE/fail"
				version=1
				[ $script != update-install ] || version=2
				now="$(content "$ACTIVE")"
				case "$now" in
					"original-$version") ;;
					hell2pomegranate-*) check "Hell2Pomegranate has the right original" "original-$version" "$(content "$ORIG")" ;;
					*) check "the game has a library it can use" "original or Hell2Pomegranate" "$now" ;;
				esac
				[ $script != update-install ] || check "the old original isn't lost" original-1 "$(saved original-1)"
				# It can always be put right by running a script again.
				"$DIR/repo/scripts/$name.sh" > /dev/null 2>&1 || check "it works the next time" yes no
				"$DIR/repo/scripts/uninstall.sh" > /dev/null 2>&1 || check "it can be uninstalled" yes no
				check "the right original is back" "original-$version" "$(content "$ACTIVE")"
				[ "$status" -ne 0 ] || break
				reached=$step
			done
			[ "$reached" -ge 1 ] || check "some steps were tested" yes no
		done
	done
done

# ---- Changes partway through ----
BASE="$H2_TEST_RUN/partway" LABEL=partway
for event in game steam library; do
	for script in install uninstall; do
		fresh
		[ $script = install ] || run install
		before="$(content "$ACTIVE")"
		# The paths are in variables, so special characters in them don't matter.
		export RECORD ACTIVE
		case $event in
			game) echo 'echo open > "$CASE_STATE/game"' > "$CASE_STATE/event" ;;
			steam) echo 'echo changed > "$RECORD"' > "$CASE_STATE/event" ;;
			library) echo 'echo from-steam > "$ACTIVE"' > "$CASE_STATE/event"; before=from-steam ;;
		esac
		run $script
		check "$event: $script stops" 1 "$STATUS"
		check "$event: $script doesn't replace the library" "$before" "$(content "$ACTIVE")"
	done
done
exit "$failed"
