#!/bin/bash
# Restores the game's original library, for development. See game-files.sh for the checks.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/game-files.sh

check_start
if is_right "$ACTIVE"; then
	echo "The game already has its original library. The script did not change the game files."
	exit 0
fi

save_original "$RIGHT"
save_unknown_active
copy_beside "$RIGHT" "$ACTIVE"
is_right "$COPY" || stop "The copy of the original is not correct."
check_again
mv -f "$COPY" "$ACTIVE"
if ! is_right "$ACTIVE"; then
	echo "The restored library is not correct. Do not start the game. Use the Steam file check." >&2
	exit 1
fi

# The renamed file stays. The game doesn't use it now, and this script never deletes a game file.
echo "Restored the original library."
