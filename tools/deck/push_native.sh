#!/bin/bash
# Copy the native Linux Deck package (dist/knightscontract-deck-linux, made in WSL by
# tools/make_deck_package_linux.sh and copied out) to the Deck as ~/knightscontract-native (Git Bash).
# Game files and the fresh save come from the Proton package (~/knightscontract/game, save_fresh_profile):
# run_native.sh links game/, remote_run.sh's SAVE=1 uses the save. Keeps the Deck's runs/ and caches.
# Then: RUN=run_native.sh DEST=knightscontract-native tools/deck/remote_run.sh <name> <script> [flags]
set -eu
cd "$(dirname "$0")/../.."
[ -f tools/deck/deck.local ] && . tools/deck/deck.local
DECK="${DECK:-deck@steamdeck}"
PKG=dist/knightscontract-deck-linux
[ -x "$PKG/knightscontract" ] || { echo "$PKG/knightscontract missing: build and package it in WSL first"; exit 1; }
tar -C "$PKG" -cf - . | ssh "$DECK" 'mkdir -p ~/knightscontract-native && tar -C ~/knightscontract-native -xf - && \
  cd ~/knightscontract-native && chmod +x knightscontract tools/deck/*.sh && du -sh . && ls'
