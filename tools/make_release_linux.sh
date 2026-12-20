#!/bin/bash
# Builds the Linux / Steam Deck release (RecompLauncher's rule: a tarball and an AppImage of the same
# folder): dist/knightscontract-v<version>-linux-x86_64.tar.gz, and with RUNTIME=<AppImage type-2
# runtime file> also dist/knightscontract-v<version>-linux-x86_64.AppImage.
# Run inside the WSL Ubuntu build tree (/root/kc, synced by tools/wsl_sync.sh):
#   [RUNTIME=/path/to/runtime-x86_64] bash tools/make_release_linux.sh [version]
# The folder: AppRun (starts the game from wherever the folder is), knightscontract (finds its libraries
# next to itself, RUNPATH $ORIGIN, or through AppRun), librexruntime / librexgpu-xenos, knightscontract.toml
# (the shipped settings), recomplauncher.json, portable.txt (an unpacked folder keeps saves, shaders and
# logs in it), README.txt, VERSION, knightscontract.desktop + .png (the AppImage's entry: our own icon, no
# game art), the project licence and every bundled library's licence. No game files, no test tools.
# Built on Ubuntu 24.04: needs glibc 2.39 or newer (SteamOS 3.9 has 2.43).
set -eu
cd "$(dirname "$0")/.."
VERSION="${1:-0.1.0}"
BUILD="${BUILD:-out/build/linux-amd64-relwithdebinfo}"
SDK_OUT="${SDK_OUT:-third_party/rexglue-sdk/out/linux-amd64}"
NAME="knightscontract-v$VERSION-linux-x86_64"
OUT="dist/$NAME"
rm -rf "$OUT" && mkdir -p "$OUT/licenses"
cp "$BUILD/knightscontract" "$SDK_OUT"/librexruntime*.so "$SDK_OUT"/librexgpu-xenos*.so "$OUT/"
strip --strip-debug "$OUT/knightscontract" "$OUT"/*.so
cp config/knightscontract.runtime.toml "$OUT/knightscontract.toml"
cp packaging/recomplauncher.json packaging/README.txt "$OUT/"
cp packaging/knightscontract.png "$OUT/knightscontract.png"
printf '%s' "$VERSION" > "$OUT/VERSION"
: > "$OUT/portable.txt"
cat > "$OUT/AppRun" <<'EOF'
#!/bin/sh
# Starts Knights Contract from this folder (unpacked by RecompLauncher, a tarball, or a mounted AppImage).
HERE="$(dirname "$(readlink -f "$0")")"
# A mounted AppImage is read-only: on its own (not RecompLauncher's, which gives a data folder), keep
# everything in the usual per-user place.
if [ -n "${APPIMAGE:-}" ] && [ -z "${RECOMPLAUNCHER_DATA:-}" ] && [ -z "${KNIGHTSCONTRACT_DATA:-}" ]; then
  export KNIGHTSCONTRACT_DATA="${XDG_DATA_HOME:-$HOME/.local/share}/knightscontract"
  mkdir -p "$KNIGHTSCONTRACT_DATA"
fi
export LD_LIBRARY_PATH="$HERE${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$HERE/knightscontract" "$@"
EOF
chmod +x "$OUT/AppRun" "$OUT/knightscontract"
cat > "$OUT/knightscontract.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Knights Contract
Comment=PC port (static recompilation); needs your own copy of the game
Exec=knightscontract
Icon=knightscontract
Categories=Game;
Terminal=false
EOF
cp LICENSE "$OUT/licenses/knights-contract-pc-port-GPL-3.0.txt"
cp third_party/rexglue-sdk/LICENSE "$OUT/licenses/rexglue-sdk.txt"
for dir in third_party/rexglue-sdk/thirdparty/*/; do
  lib=$(basename "$dir")
  found=$(find "$dir" -maxdepth 1 -type f -iregex '.*/\(license\|copying\|copyright\|notice\|unlicense\)[^/]*' | head -3)
  [ -n "$found" ] || found=$(find "$dir" -maxdepth 2 -type f -iregex '.*/\(license\|copying\|copyright\|unlicense\)[^/]*' | head -3)
  for f in $found; do cp "$f" "$OUT/licenses/$lib-$(basename "$f")"; done
done
tar -C dist -czf "dist/$NAME.tar.gz" "$NAME"
echo "release: dist/$NAME.tar.gz ($(du -h "dist/$NAME.tar.gz" | cut -f1))"
if [ -n "${RUNTIME:-}" ]; then
  # A type-2 AppImage: the runtime, then a SquashFS of the same folder (gzip: every AppImage runtime reads it).
  mksquashfs "$OUT" "dist/$NAME.squashfs" -root-owned -noappend -comp gzip -quiet
  cat "$RUNTIME" "dist/$NAME.squashfs" > "dist/$NAME.AppImage"
  rm "dist/$NAME.squashfs"
  chmod +x "dist/$NAME.AppImage"
  echo "release: dist/$NAME.AppImage ($(du -h "dist/$NAME.AppImage" | cut -f1))"
else
  echo "AppImage: not made (RUNTIME= the AppImage type-2 runtime file is needed)"
fi
