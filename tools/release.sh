#!/bin/sh
# Build both profiles, publish one GitHub release with both images, and refresh
# the two OTA manifests.
set -e
cd "$(dirname "$0")/.."

VER=$(sed -n 's/^#define FW_VERSION "\(.*\)"/\1/p' config.h)
[ -n "$VER" ] || { echo "no FW_VERSION in config.h" >&2; exit 1; }

REMOTE=$(git remote get-url origin 2>/dev/null || true)
[ -n "$REMOTE" ] || { echo "no git remote 'origin'" >&2; exit 1; }
REPO=$(echo "$REMOTE" | sed -E 's#.*github\.com[:/]##; s#\.git$##')
OWNER=$(echo "$REPO" | cut -d/ -f1)
NAME=$(echo "$REPO" | cut -d/ -f2)
BRANCH=$(git rev-parse --abbrev-ref HEAD)
BASE="https://github.com/$REPO/releases/download/v$VER"
PAGES="https://$OWNER.github.io/$NAME"

echo "== build $VER =="
./tools/build.sh

for v in standard expansion; do
  printf '{"version":"%s","url":"%s/firmware-%s.bin","profile":"%s","name":"%s"}\n' \
    "$VER" "$BASE" "$v" "$v" "$v" > "version-$v.json"
done
cp version-standard.json version.json

echo "== release =="
git add -A
git commit -m "Release $VER (standard + expansion)" || true
git push

if gh release view "v$VER" >/dev/null 2>&1; then
  gh release upload "v$VER" dist/firmware-standard.bin dist/firmware-expansion.bin --clobber
else
  gh release create "v$VER" dist/firmware-standard.bin dist/firmware-expansion.bin \
    --title "$VER" --notes "Firmware $VER: standard and expansion-board profiles."
fi

echo
echo "Standard  : $PAGES/version-standard.json"
echo "Expansion : $PAGES/version-expansion.json"
echo "Each board keeps the profile it is flashed with; a release updates it in place."
