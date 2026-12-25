#!/usr/bin/env bash
# SpaceMaid per-user Linux install: VST3 to ~/.vst3, Standalone to
# ~/.local/bin. No sudo, nothing outside the home directory.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VST3_SRC="$HERE/SpaceMaid.vst3"
APP_SRC="$HERE/SpaceMaid"
VST3_DEST="${HOME}/.vst3/SpaceMaid.vst3"
APP_DEST="${HOME}/.local/bin/SpaceMaid"

[ -d "$VST3_SRC" ] || { echo "FAIL: $VST3_SRC not found; run this from the extracted SpaceMaid folder." >&2; exit 1; }
[ -f "$APP_SRC" ] || { echo "FAIL: $APP_SRC not found; run this from the extracted SpaceMaid folder." >&2; exit 1; }

mkdir -p "${HOME}/.vst3" "${HOME}/.local/bin"
rm -rf "$VST3_DEST"
cp -r "$VST3_SRC" "$VST3_DEST"
cp "$APP_SRC" "$APP_DEST"
chmod +x "$APP_DEST"

echo "Installed:"
echo "  VST3       $VST3_DEST"
echo "  Standalone $APP_DEST"
echo "Rescan plug-ins in your DAW. Launch the Standalone with: $APP_DEST"
case ":${PATH}:" in
  *":${HOME}/.local/bin:"*) ;;
  *) echo "Note: ~/.local/bin is not on your PATH; use the full path above." ;;
esac
