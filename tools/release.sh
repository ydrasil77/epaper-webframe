#!/bin/sh
# Build the current FW_VERSION, publish a GitHub release and refresh the OTA
# manifest (version.json). After this the frame updates itself over the air.
set -e
cd "$(dirname "$0")/.."

VER=$(sed -n 's/^#define FW_VERSION "\(.*\)"/\1/p' config.h)
[ -n "$VER" ] || { echo "no FW_VERSION in config.h" >&2; exit 1; }

REMOTE=$(git remote get-url origin 2>/dev/null || true)
[ -n "$REMOTE" ] || { echo "no git remote 'origin'" >&2; exit 1; }
REPO=$(echo "$REMOTE" | sed -E 's#.*github\.com[:/]##; s#\.git$##')
BRANCH=$(git rev-parse --abbrev-ref HEAD)

echo "== build $VER =="
./tools/build.sh

BIN=$(ls -t ~/.cache/arduino/sketches/*/epaper-webframe.ino.bin | head -1)
TMP=$(mktemp -d)
cp "$BIN" "$TMP/firmware.bin"
ASSET="https://github.com/$REPO/releases/download/v$VER/firmware.bin"
printf '{"version":"%s","url":"%s"}\n' "$VER" "$ASSET" > version.json

echo "== release =="
git add -A
git commit -m "Release $VER" || true
git push

if gh release view "v$VER" >/dev/null 2>&1; then
  gh release upload "v$VER" "$TMP/firmware.bin" --clobber
else
  gh release create "v$VER" "$TMP/firmware.bin" --title "$VER" --notes "Firmware $VER"
fi

echo
OWNER=$(echo "$REPO" | cut -d/ -f1)
NAME=$(echo "$REPO" | cut -d/ -f2)
echo "Manifest: https://$OWNER.github.io/$NAME/version.json"
echo "Set that URL in the frame menu once; later releases need only this script."
rm -rf "$TMP"
