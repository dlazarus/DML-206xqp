#!/usr/bin/env bash
# tools/export_plate.sh — exporta la placa del mockup a src/assets/plate.png
# (PNG 2x, 800x2800) usando Chromium headless. Si no hay Chromium, mantiene la
# placa ya versionada en git (build funciona igualmente).
set -euo pipefail
cd "$(dirname "$0")/.."

# localizar chromium (binario directo o flatpak)
CH=""
for c in chromium chromium-browser google-chrome; do
  command -v "$c" >/dev/null 2>&1 && { CH="$c"; break; }
done
FLAT=""
if [ -z "$CH" ] && command -v flatpak >/dev/null 2>&1 && \
   flatpak list 2>/dev/null | grep -q '^org.chromium.Chromium'; then
  FLAT="flatpak run --command=chromium org.chromium.Chromium"
fi
if [ -z "$CH" ] && [ -z "$FLAT" ]; then
  echo "aviso: chromium no encontrado; se conserva src/assets/plate.png existente"
  exit 0
fi

OUT=src/assets/plate.png
mkdir -p src/assets
TMP=$(mktemp /tmp/plateXXXX.png)
ARGS=(--headless=new --no-sandbox --disable-gpu --hide-scrollbars
      --force-device-scale-factor=2 --window-size=400,1400
      --screenshot="$TMP"
      "file://$(pwd)/mockup/index.html?plate&noscale")
if [ -n "$CH" ]; then "$CH" "${ARGS[@]}"; else $FLAT "${ARGS[@]}"; fi
mv "$TMP" "$OUT"
echo "placa exportada: $OUT ($(identify -format '%wx%h' "$OUT" 2>/dev/null || echo '?'))"
