# Shared by install.sh and uninstall.sh, which are only for development. h2macmods has its own code for users.
#
# The right original library is one that cmake/game-libraries.txt lists for the exact version that Steam installed.
# A file's name, date or location never shows that it's right. If the right original isn't clear, these scripts stop
# before they replace the active library. An active library that they don't recognize is saved first, then replaced.

NAME=libsdkencryptedappticket
APP="${GAME:-$HOME/Library/Application Support/Steam/steamapps/common/Hades II/Hades II.app}"
FW="$APP/Contents/Frameworks"
ACTIVE="$FW/$NAME.dylib"
ORIG="$FW/$NAME.orig.dylib"
BACKUP="$HOME/Library/Application Support/Hell2Pomegranate/backup"
SAVED="$BACKUP/originals"           # each original, named by its SHA-256
BUILDS="$BACKUP/installed-builds"   # the SHA-256 of each Hell2Pomegranate build that install.sh used
REPLACED="$BACKUP/replaced"       # each active library that the scripts did not recognize, named by its SHA-256
LIBRARIES="$PWD/cmake/game-libraries.txt"
# Each temporary copy is "inode path". The inode is recorded when the file is made.
TEMP=()

stop() {
	echo "$1" >&2
	echo "The active game library was not replaced. To restore the game files, open Steam. In the properties of Hades II, select Installed Files. Then select \"Verify integrity of game files\"." >&2
	exit 1
}

# Deletes only the temporary copies that this script made, and only if they are still the same file.
remove_temp() {
	local entry inode file now
	for entry in ${TEMP[@]+"${TEMP[@]}"}; do
		inode="${entry%% *}"
		file="${entry#* }"
		case "$file" in
			"$FW"/.hell2pomegranate-???????? | "$SAVED"/.hell2pomegranate-???????? | "$REPLACED"/.hell2pomegranate-????????)
				is_file "$file" || continue
				now="$(/usr/bin/stat -f %i "$file" 2>/dev/null)" || continue
				[ "$now" = "$inode" ] || continue
				# Check again just before the delete, in case the file changed.
				is_file "$file" || continue
				now="$(/usr/bin/stat -f %i "$file" 2>/dev/null)" || continue
				[ "$now" = "$inode" ] || continue
				/bin/rm -f -- "$file"
				;;
		esac
	done
}
trap remove_temp EXIT

sha() { /usr/bin/shasum -a 256 < "$1" | /usr/bin/cut -d' ' -f1; }
is_file() { [ -f "$1" ] && [ ! -L "$1" ]; }

stop_if_open() {
	local status=0
	pgrep -f "Hades II.app/Contents/MacOS/Hades II" > /dev/null || status=$?
	[ "$status" -ne 0 ] || stop "Hades II is open. Close it first."
	[ "$status" -eq 1 ] || stop "The script cannot find if Hades II is open."
}

# Prints the installed depot and manifest IDs. It fails if Steam isn't ready or its record isn't clear. The record
# also has account data, so this never prints the rest of it.
installed_version() {
	local record
	record="$(dirname "$(dirname "$(dirname "$(dirname "$APP")")")")/steamapps/appmanifest_1145350.acf"
	is_file "$record" || return 1
	/usr/bin/perl -0777 -ne '
		my $text = $_;
		my $one = sub { my ($name) = @_; my @found = $text =~ /"$name"\s+"([0-9]+)"/gi; die "unclear\n" if @found > 1; $found[0] };
		die "unclear\n" unless ($one->("appid") // "") eq "1145350" && ($one->("StateFlags") // "") eq "4";
		my ($build, $target) = ($one->("buildid"), $one->("TargetBuildID"));
		die "unclear\n" if !defined $build || (defined $target && $target ne $build) || (!defined $target && $text =~ /"TargetBuildID"/i);
		my @depots = $text =~ /"InstalledDepots"\s*\{((?:[^{}]|\{[^{}]*\})*)\}/gi;
		die "unclear\n" unless @depots == 1;
		my @depot = $depots[0] =~ /"1145355"\s*\{([^{}]*)\}/g;
		my @manifest = @depot == 1 ? $depot[0] =~ /"manifest"\s+"([1-9][0-9]*)"/gi : ();
		die "unclear\n" unless @manifest == 1;
		print "1145355 $manifest[0]";
	' "$record" 2>/dev/null
}

# Whether a file is the right original for the installed version.
is_right() {
	is_file "$1" || return 1
	/usr/bin/grep -qxF "$(sha "$1") $(/usr/bin/stat -f %z "$1") $VERSION" "$LIBRARIES"
}

# Whether a file is an Hell2Pomegranate build that install.sh put there.
is_build() { is_file "$1" && is_file "$BUILDS" && /usr/bin/grep -qxF "$(sha "$1")" "$BUILDS"; }

# Copies a file to a new name in the same folder as $2, and checks the copy. Sets COPY to its path.
copy_beside() {
	COPY="$(mktemp "$(dirname "$2")/.hell2pomegranate-XXXXXXXX")"
	is_file "$COPY" || stop "The temporary copy is not a file: $COPY"
	TEMP+=("$(/usr/bin/stat -f %i "$COPY") $COPY")
	cp -p "$1" "$COPY"
	cmp -s "$1" "$COPY" || stop "The copy of this file is not correct: $1"
}

# Keeps a checked copy of a file in a backup folder, named by its SHA-256. It never replaces a copy that is already
# there. save_copy FILE FOLDER WHAT
save_copy() {
	local saved
	saved="$2/$(sha "$1").dylib"
	if [ ! -e "$saved" ] && [ ! -L "$saved" ]; then
		mkdir -p "$2"
		copy_beside "$1" "$saved"
		mv -n "$COPY" "$saved"
	fi
	{ is_file "$saved" && cmp -s "$1" "$saved"; } || stop "The saved copy of the $3 is not correct: $saved"
}
save_original() { save_copy "$1" "$SAVED" original; }

# Keeps a copy of the active library before a replacement, if the scripts do not recognize it. A different build,
# such as one from an earlier install or from another person, is not lost.
save_unknown_active() {
	[ -z "$ACTIVE_UNKNOWN" ] && return 0
	save_copy "$ACTIVE" "$REPLACED" "replaced library"
	echo "The script did not recognize the active game library. It kept a copy: $REPLACED/$ACTIVE_SHA.dylib"
}

# Sets RIGHT to a right original, in this order: the active file, the renamed one, then a saved one.
find_right() {
	local file
	RIGHT=""
	for file in "$ACTIVE" "$ORIG" "$SAVED"/*.dylib; do
		if is_right "$file"; then
			RIGHT="$file"
			return
		fi
	done
	stop "The script did not find the right original library for the installed game version."
}

# Run this before anything else. It only reads files.
check_start() {
	stop_if_open
	{ [ -d "$FW" ] && [ ! -L "$FW" ]; } || stop "The script did not find the Frameworks folder of Hades II."
	VERSION="$(installed_version)" || stop "Steam is not ready, or the installed game version is not clear."
	is_file "$ACTIVE" || stop "The active game library is missing, or it is not a file."
	# Any other active library can be replaced. save_unknown_active keeps a copy of it first.
	ACTIVE_UNKNOWN=""
	is_right "$ACTIVE" || is_build "$ACTIVE" || ACTIVE_UNKNOWN=1
	if [ -L "$ORIG" ] || { [ -e "$ORIG" ] && [ ! -f "$ORIG" ]; }; then
		stop "The renamed library is not a file."
	fi
	ACTIVE_SHA="$(sha "$ACTIVE")"
	find_right
}

# Run this just before each replacement. Steam or the game could have opened since the first check.
check_again() {
	stop_if_open
	[ "$(installed_version)" = "$VERSION" ] || stop "Steam or the game version changed."
	{ is_file "$ACTIVE" && [ "$(sha "$ACTIVE")" = "$ACTIVE_SHA" ]; } || stop "The active game library changed."
}
