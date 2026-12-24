#!/bin/bash
# Copy the current Windows build (exe, DLLs, config) to work/bins/<name>, so queued runs keep their build while a
# new one is made. runs.sh uses it with "bin=work/bins/<name>" as an argument in the list. Never overwrites.
#   tools/freeze_build.sh <name>
# The folder gets a link to game/: remove that link by itself (cmd /c rmdir) before ever deleting the folder.
set -eu
cd "$(dirname "$0")/.."
SRC=out/build/win-amd64-relwithdebinfo; DST="work/bins/$1"  # a second argument "locals" takes the trial program (tools/locals.sh)
[ "${2:-}" = locals ] && EXE="$SRC/locals/knightscontract.exe" || EXE="$SRC/knightscontract.exe"
[ -e "$DST" ] && { echo "$DST exists"; exit 1; }
tasklist //FI "IMAGENAME eq ninja.exe" 2>/dev/null | grep -qi ninja && [ -z "${ANYWAY:-}" ] && { echo "a build is running (ANYWAY=1 if it is not ours)"; exit 1; }
mkdir -p "$DST/logs"
cp -p "$EXE" "$SRC"/*.toml "$SRC"/*.ico third_party/rexglue-sdk/out/win-amd64/*.dll "$DST/"
cp config/knightscontract.runtime.toml "$DST/knightscontract.toml"  # the build folder's copy may be older
git rev-parse --short HEAD > "$DST/commit.txt"; ls -la "$DST"
