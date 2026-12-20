#!/bin/bash
# Sync the Knights Contract checkout into the WSL build tree for the native Linux build (Steam Deck),
# as Top Spin 3 / FIFA Street 3 do.
# Usage (from Windows): wsl -d Ubuntu-24.04 -u root -- bash "/mnt/f/Xbox 360 Recomps/Knights Contract/tools/wsl_sync.sh"
# Copies the sources, config and generated code; of the game only Default.xex (the codegen step's
# input), never the rest of game/, work, builds or dist. The tree stays inside WSL.
set -eu
SRC="$(cd "$(dirname "$0")/.." && pwd)/"
DST=/root/kc/
mkdir -p "$DST/game"
rsync -a --delete --exclude '/game' --exclude '/work/' --exclude '/out/' --exclude '/dist/' \
  --exclude '/third_party/rexglue-sdk/out/' --exclude '*.iso' --exclude '.git/' "$SRC" "$DST"
rsync -a "$SRC/game/Default.xex" "$DST/game/"
du -sh "$DST"
