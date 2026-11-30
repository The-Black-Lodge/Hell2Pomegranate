#!/bin/bash
# Stops if a file has a private path from this Mac. Give the files, and set H2_BUILD_PATHS to other folders to look
# for, with a new line between them.
set -euo pipefail
[ $# -gt 0 ] || { echo "usage: $0 FILE..." >&2; exit 2; }
REAL_HOME="$(/usr/bin/perl -e 'print +(getpwuid $<)[7]')"
USER_NAME="$(/usr/bin/id -un)"
failed=0
for file in "$@"; do
	[ -f "$file" ] || { echo "This file is not there: $file" >&2; exit 1; }
	while IFS= read -r path; do
		[ -n "$path" ] && [ "$path" != "/" ] || continue
		# LC_ALL=C and -a search the whole file as bytes. -F treats the path as plain text.
		if LC_ALL=C /usr/bin/grep -aqF -- "$path" "$file"; then
			# Don't show the path, because this output can become public.
			echo "This file has a private path from this Mac: $(basename "$file")" >&2
			failed=1
			break
		fi
	done <<< "$REAL_HOME
$HOME
/Users/$USER_NAME/
${H2_BUILD_PATHS:-}"
done
exit "$failed"
