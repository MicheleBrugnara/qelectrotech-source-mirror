#!/bin/sh
# Copy elements_overlay/ over a packaged elements collection.
# Usage: apply_elements_overlay.sh <repository root> <packaged elements dir>
set -eu
ROOT="$1"
DEST="$2"
OVERLAY="$ROOT/elements_overlay"
[ -d "$OVERLAY" ] || exit 0
[ -d "$DEST" ] || { echo "overlay: $DEST does not exist" >&2; exit 1; }
(cd "$OVERLAY" && find . -type f ! -name README.md ! -name REMOVE.txt) |
while IFS= read -r f; do
	mkdir -p "$DEST/$(dirname "$f")"
	cp "$OVERLAY/$f" "$DEST/$f"
done
if [ -f "$OVERLAY/REMOVE.txt" ]; then
	grep -v '^#' "$OVERLAY/REMOVE.txt" | while IFS= read -r f; do
		case "$f" in ''|/*|*..*) continue ;; esac
		rm -f "$DEST/$f"
	done
fi
echo "overlay: applied to $DEST"
