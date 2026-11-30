#!/bin/bash
# Installs Thunderstore packages (and their dependencies) into the h2macos mod root, laid out as a mod manager
# would (plugins/ is the default location): plugins/<Namespace>-<Name>/ gets the package's loose files plus its
# plugins/ contents, and plugins_data/<Namespace>-<Name>/ gets its plugins_data/ contents. The mod's GUID is that folder name
# (ReturnOfModdingBase lua_manager.cpp:99-107). Hell2Modding itself is skipped: h2macos takes its place.
#
# Usage: scripts/install-mod.sh Jowday-DamageMeter [Namespace-Name ...]
# Installs the latest version of each package. It never replaces or deletes a mod that is already there. Set H2_MOD_ROOT to use another mod root.
set -euo pipefail
ROOT="${H2_MOD_ROOT:-$HOME/Library/Application Support/h2macos}"
mkdir -p "$ROOT/plugins" "$ROOT/plugins_data"
# This makes the temporary folder, and deletes it afterward. This script never deletes anything.
if [ -z "${H2_TEMP:-}" ]; then
	HERE="$(cd "$(dirname "$0")" && pwd -P)"
	exec /usr/bin/perl "$HERE/with-temp-folder.pl" h2macos-mods "$HERE/install-mod.sh" "$@"
fi
WORK="$H2_TEMP"
case "$WORK" in
	*/h2macos-mods-*) ;;
	*) echo "The temporary folder is not safe." >&2; exit 1 ;;
esac
DONE=" "

install_one() {
  local full="$1" ns name meta version url deps dir pkg
  # Names can come from Thunderstore, and become part of a path, so check them first.
  if ! [[ "$full" =~ ^[A-Za-z0-9_]+-[A-Za-z0-9_]+$ ]]; then
    echo "error: this mod name is not safe" >&2; exit 1
  fi
  ns="${full%%-*}"; name="${full#*-}"
  local place
  for place in plugins plugins_data disabled/plugins disabled/plugins_data; do
    if [ -e "$ROOT/$place/$full" ] || [ -L "$ROOT/$place/$full" ]; then
      echo "skip   $full (it is already there, and this script does not replace mods)"; return
    fi
  done
  case "$DONE" in *" $ns-$name "*) return ;; esac
  DONE="$DONE$ns-$name "
  if [ "$ns-$name" = "Hell2Modding-Hell2Modding" ]; then
    echo "skip   $ns-$name (h2macos is the loader)"; return
  fi
  meta="$(curl -sfL "https://thunderstore.io/api/experimental/package/$ns/$name/")" || { echo "error: $ns-$name not found on Thunderstore" >&2; exit 1; }
  version="$(python3 -I -c 'import json,sys; print(json.load(sys.stdin)["latest"]["version_number"])' <<<"$meta")"
  url="$(python3 -I -c 'import json,sys; print(json.load(sys.stdin)["latest"]["download_url"])' <<<"$meta")"
  deps="$(python3 -I -c 'import json,sys; print("\n".join(json.load(sys.stdin)["latest"]["dependencies"]))' <<<"$meta")"

  # Dependencies first ("Namespace-Name-1.2.3" -> "Namespace-Name").
  while IFS= read -r dep; do
    [ -n "$dep" ] && install_one "${dep%-*}"
  done <<<"$deps"

  pkg="$WORK/$ns-$name"
  mkdir -p "$pkg/unzipped"
  curl -sfL -o "$pkg/package.zip" "$url"
  unzip -q "$pkg/package.zip" -d "$pkg/unzipped"

  dir="$ROOT/plugins/$ns-$name"
  mkdir -p "$dir"
  for entry in "$pkg/unzipped"/* "$pkg/unzipped"/.[!.]*; do
    [ -e "$entry" ] || continue
    case "$(basename "$entry")" in plugins|plugins_data|config) ;; *) cp -R "$entry" "$dir/" ;; esac
  done
  [ -d "$pkg/unzipped/plugins" ] && cp -R "$pkg/unzipped/plugins/." "$dir/"
  if [ -d "$pkg/unzipped/plugins_data" ]; then
    mkdir -p "$ROOT/plugins_data/$ns-$name"
    cp -R "$pkg/unzipped/plugins_data/." "$ROOT/plugins_data/$ns-$name/"
  fi
  echo "ok     $ns-$name $version"
  # ADR 0005: Windows-native mods install and load, with a warning.
  native="$(cd "$pkg/unzipped" && find . -type f \( -iname '*.asi' -o -iname '*.dll' -o -iname '*.exe' \) | sed 's|^\./||' | head -3 | paste -sd, - | sed 's/,/, /g')"
  if [ -n "$native" ]; then
    echo "warn   $ns-$name ships Windows-native code ($native), which can't run on macOS; parts of it won't work"
  fi
}

[ $# -gt 0 ] || { echo "usage: $0 Namespace-Name [...]" >&2; exit 2; }
for p in "$@"; do install_one "$p"; done
echo "installed into $ROOT"
