#!/bin/bash
# Run from anywhere:  bash build.sh   (expects your repo at ~/NanoApps)
set -e
REPO="${1:-$HOME/NanoApps}"
cd "$(dirname "$0")"
mkdir -p "$REPO/apps"
rm -rf "$REPO/apps/wallpaper"
cp -R apps/wallpaper "$REPO/apps/wallpaper"
cd "$REPO"
./start package wallpaper
echo
echo "Done: $REPO/build/packages/wallpaper.zip"
