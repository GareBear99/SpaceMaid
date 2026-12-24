#!/usr/bin/env bash
# make_dmg.sh — proper macOS plugin installer DMG (TizWildin standard).
#
# Every plugin release ships this DMG: HFS+ (mounts on Catalina 10.15 and
# newer), UDZO-compressed, branded background, fixed Finder window with
# icon positions, and drag-target aliases (VST3 Plug-Ins / AU Components /
# Applications). A bare folder of bundles in a DMG is NOT a release.
#
# Usage:
#   make_dmg.sh --volname "GlueMaid 1.0.0 Alpha" \
#               --staging DIR          (bundles + aliases + INSTALL.txt inside)
#               --background bg.png    (retina 2x of the window size)
#               --layout layout.tsv    (name<TAB>x<TAB>y per icon, points)
#               --window 720x520 \
#               --icon-size 80 \
#               --out GlueMaid-v1.0.0-alpha-macOS-universal.dmg
#
# Runs on macOS (local Mac or GitHub macos runner). Finder AppleScript sets
# the .DS_Store layout; the image is then converted read-only and verified.
set -euo pipefail

VOLNAME="" STAGING="" BACKGROUND="" LAYOUT="" WINDOW="720x520" ICON_SIZE=80 TEXT_SIZE=12 OUT=""
while [ $# -gt 0 ]; do
  case "$1" in
    --volname) VOLNAME="$2"; shift 2;;
    --staging) STAGING="$2"; shift 2;;
    --background) BACKGROUND="$2"; shift 2;;
    --layout) LAYOUT="$2"; shift 2;;
    --window) WINDOW="$2"; shift 2;;
    --icon-size) ICON_SIZE="$2"; shift 2;;
    --text-size) TEXT_SIZE="$2"; shift 2;;
    --out) OUT="$2"; shift 2;;
    *) echo "unknown arg: $1" >&2; exit 2;;
  esac
done
[ -n "$VOLNAME" ] && [ -d "$STAGING" ] && [ -f "$BACKGROUND" ] && [ -f "$LAYOUT" ] && [ -n "$OUT" ] \
  || { echo "missing required args" >&2; exit 2; }
WIN_W="${WINDOW%x*}"; WIN_H="${WINDOW#*x}"

WORK="$(mktemp -d /tmp/make-dmg.XXXXXX)"
RW="$WORK/rw.dmg"
cleanup() {
  hdiutil detach "/Volumes/$VOLNAME" -quiet 2>/dev/null || true
  rm -rf "$WORK"
}
trap cleanup EXIT

# Size: staging contents + 40% headroom, minimum 64 MB.
SIZE_KB=$(du -sk "$STAGING" | awk '{print $1}')
SIZE_MB=$(( SIZE_KB / 1024 * 14 / 10 + 32 ))
[ "$SIZE_MB" -lt 64 ] && SIZE_MB=64

mkdir -p "$STAGING/.background"
cp "$BACKGROUND" "$STAGING/.background/background.png"

echo "== create RW HFS+ image ${SIZE_MB}MB =="
hdiutil create -size "${SIZE_MB}m" -fs HFS+ -volname "$VOLNAME" -ov "$RW" >/dev/null
hdiutil attach "$RW" -nobrowse -quiet
MOUNT="/Volumes/$VOLNAME"
[ -d "$MOUNT" ] || { echo "FAIL: $MOUNT not mounted" >&2; exit 1; }

echo "== copy staging (ditto preserves bundle seals/symlinks) =="
ditto "$STAGING" "$MOUNT"
# Volume icon if provided.
if [ -f "$STAGING/.VolumeIcon.icns" ] && command -v SetFile >/dev/null; then
  SetFile -a C "$MOUNT" || true
fi

echo "== Finder layout: window, background, icon positions =="
# Build the position statements from the layout TSV.
POSITIONS=""
while IFS="$(printf '\t')" read -r name x y; do
  [ -n "$name" ] || continue
  esc=$(printf '%s' "$name" | sed 's/"/\\"/g')
  POSITIONS="${POSITIONS}
    set position of item \"${esc}\" to {${x}, ${y}}"
done < "$LAYOUT"

osascript <<APPLESCRIPT
tell application "Finder"
  tell disk "$VOLNAME"
    open
    set current view of container window to icon view
    set toolbar visible of container window to false
    set statusbar visible of container window to false
    set bounds of container window to {200, 120, $((200 + WIN_W)), $((120 + WIN_H))}
    set opts to the icon view options of container window
    set arrangement of opts to not arranged
    set icon size of opts to $ICON_SIZE
    set text size of opts to $TEXT_SIZE
    set label position of opts to bottom
    set background picture of opts to file ".background:background.png"
$POSITIONS
    close
    open
    update without registering applications
    delay 2
    close
  end tell
end tell
APPLESCRIPT

sync
hdiutil detach "$MOUNT" -quiet

echo "== convert to UDZO (zlib level 9) =="
rm -f "$OUT"
hdiutil convert "$RW" -format UDZO -imagekey zlib-level=9 -o "$OUT" >/dev/null
hdiutil verify "$OUT"
echo "DMG_OK $OUT $(stat -f%z "$OUT") bytes"
shasum -a 256 "$OUT"
