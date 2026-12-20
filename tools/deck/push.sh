#!/bin/bash
# Copy the Deck package to the Steam Deck over SSH (run on the PC from Git Bash).
# Usage: tools/deck/push.sh [--with-game]
#   DECK=deck@<ip>      the Deck (default from tools/deck/deck.local, git-ignored, or deck@steamdeck, its default hostname)
#   DEST=<dir on Deck>  default ~/knightscontract
# Make the package first: powershell -File tools/make_deck_package.ps1
# --with-game also copies game/ (6.6.4 GB, a test copy, needed once; the Deck keeps its own copy).
set -eu
cd "$(dirname "$0")/../.."
[ -f tools/deck/deck.local ] && . tools/deck/deck.local
DECK="${DECK:-deck@steamdeck}"
DEST="${DEST:-knightscontract}"
PKG=dist/knightscontract-deck
[ -f "$PKG/knightscontract.exe" ] || { echo "no package in $PKG"; exit 1; }
ssh -o ConnectTimeout=8 "$DECK" "mkdir -p '$DEST/runs'"
echo "copying package to $DECK:$DEST"
scp -q -r "$PKG"/. "$DECK:$DEST/"
ssh "$DECK" "chmod +x '$DEST'/tools/deck/*.sh"
if [ "${1:-}" = "--with-game" ]; then
  echo "copying game/ (6.4 GB) to $DECK:$DEST/game"
  ssh "$DECK" "mkdir -p '$DEST/game'"
  tar -C game --exclude='./$SystemUpdate' -cf - . | ssh "$DECK" "tar -C '$DEST/game' -xf -"
fi
# The save the test scripts start from (work/saves/after_create: profile and an empty save made).
if [ -d work/saves/after_create ]; then
  ssh "$DECK" "rm -rf '$DEST/save_fresh_profile' && mkdir -p '$DEST/save_fresh_profile'"
  scp -q -r work/saves/after_create/. "$DECK:$DEST/save_fresh_profile/"
fi
ssh "$DECK" "cd '$DEST' && ls -1 | head -20 && du -sh . 2>/dev/null"
