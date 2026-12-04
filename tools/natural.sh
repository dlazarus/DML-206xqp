#!/usr/bin/env bash
# tools/natural.sh — ¿que RANGE devuelve una pista con eses de mas al EQUILIBRIO
# eses/cuerpo de la toma natural?
#
#   ./tools/natural.sh voz-natural.wav voz-con-eses.wav ["2 3.5 5 6.5 8"] [THR]
#
# El de-esser es un proceso DINAMICO de banda ancha: no ecualiza, cierra cuando
# detecta agudo. Por eso "suena natural" no es cuestion de nivel absoluto sino de
# la RELACION entre el cuerpo y las eses. Aqui se mide esa relacion en tres bandas
# (cuerpo 150-3k, eses 5-10k, brillo 10-20k) y se compara con la toma natural:
# desvio 0.00 dB = el mismo equilibrio que la natural.
#
# Sirve para dos cosas:
#   - calibrar: ver donde cae el RANGE que iguala la natural (y si eso esta
#     dentro o fuera de la region NORM del aparato);
#   - disenar pruebas a ciegas justas: el problema tiene que ser del tamano que
#     la herramienta puede resolver, si no, todos los items quedan peor que el
#     control y la prueba no discrimina nada.
#
# Necesita ffmpeg (astats) y build/probe_wav (compila con ./build.sh).
set -euo pipefail
cd "$(dirname "$0")/.."

TGT="${1:-}"; PROB="${2:-}"; RANGES="${3:-2 3.5 5 6.5 8}"; THR="${4:-}"
if [ -z "$TGT" ] || [ -z "$PROB" ]; then
  echo "uso: ./tools/natural.sh voz-natural.wav voz-con-eses.wav [\"2 5 8\"] [THR]"; exit 2
fi
for f in "$TGT" "$PROB"; do [ -f "$f" ] || { echo "no existe $f"; exit 2; }; done
if [ ! -x build/probe_wav ]; then echo "compila antes: ./build.sh"; exit 2; fi
command -v ffmpeg >/dev/null 2>&1 || { echo "hace falta ffmpeg"; exit 2; }

band() {  # $1=file $2=lo $3=hi -> RMS dBFS de esa banda
  ffmpeg -v info -i "$1" -af "highpass=f=$2,lowpass=f=$3,astats=metadata=1:reset=0" \
    -f null - 2>&1 | grep -i "RMS level dB" | tail -1 | awk '{print $NF}'
}
# Desvio del equilibrio (eses - cuerpo) respecto al objetivo; + = aun sobran
# eses, - = de-ess de mas (voz apagandose).
dev() {
  local b h v
  b=$(band "$2" 150 3000); h=$(band "$2" 5000 10000); v=$(band "$2" 10000 20000)
  awk -v l="$1" -v b="$b" -v h="$h" -v v="$v" -v tb="$TB" -v th="$TH" -v tv="$TV" '
    BEGIN{printf "  %-24s  eses-cuerpo %+6.2f   brillo-cuerpo %+6.2f   %s\n", l,
      (h-b)-(th-tb), (v-b)-(tv-tb),
      (((h-b)-(th-tb) > 0.3) || ((v-b)-(tv-tb) > 0.3)) ? "sobran eses" :
      ((((h-b)-(th-tb) < -0.3) || ((v-b)-(tv-tb) < -0.3)) ? "de-ess de mas" : "EN SU SITIO")}'
}
TB=$(band "$TGT" 150 3000); TH=$(band "$TGT" 5000 10000); TV=$(band "$TGT" 10000 20000)
echo "objetivo (lo que hay que igualar): $(basename "$TGT")"
echo "problema (lo que se procesa):      $(basename "$PROB")  THR=${THR:-por defecto}"
dev "problema SIN procesar" "$PROB"
echo
tmp=$(mktemp -d)
for r in $RANGES; do
  if [ -n "$THR" ]; then DML_THR_DB="$THR" ./build/probe_wav "$PROB" 2500 "$r" 0 -o "$tmp/r$r.wav" >/dev/null 2>&1
  else ./build/probe_wav "$PROB" 2500 "$r" 0 -o "$tmp/r$r.wav" >/dev/null 2>&1; fi
  dev "RANGE $r" "$tmp/r$r.wav"
done
rm -rf "$tmp"
