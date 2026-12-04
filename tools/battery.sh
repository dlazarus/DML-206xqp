#!/usr/bin/env bash
# tools/battery.sh — baterias de archivos PROCESADOS para elegir a oido.
#
#   ./tools/battery.sh pista.wav [outdir]
#
# Genera la matriz THR x FREQ x RANGE usando el hook de calibracion por entorno
# (DML_THR_DB) sobre el propio DSP del plugin, escribe cada variante como WAV
# float32 y un INDEX.txt con lo que es cada archivo y lo que midio el sondeo
# (GR medio, GR maximo, % del tiempo reduciendo y % al tope).
#
# Listas configurables por variable de entorno:
#   THRS="-4.0 -2.7 -2.0"  FREQS="2500 5000"  RANGES="5 12"
#   SLOPES="8"             (DML_SLOPE_X; por defecto la del codigo)
#   OFFS="0 1"             (DML_RANGE_OFF: 0 = RANGE como techo, 1 = como offset)
#   HIFS="0.025 10"        (DML_ENV_HIF_MS)  FBWS="47 10"  (DML_ENV_FBW_MS)
#   BLIND=1                baraja y llama a los items bat01.. (clave en INDEX.txt)
#   DRY=1                  cuela la propia toma sin procesar como control ciego
#   CONTROL=otro.wav       el control ciego es OTRO fichero (p.ej. la toma
#                          natural contra la que se compara el resultado de
#                          procesar una toma con eses de mas)
#
# Los WAV de salida NO van al git: por defecto van a /tmp/dml-bateria.
set -euo pipefail
cd "$(dirname "$0")/.."

IN="${1:-}"
OUT="${2:-/tmp/dml-bateria}"
if [ -z "$IN" ]; then echo "uso: ./tools/battery.sh pista.wav [outdir]"; exit 2; fi
if [ ! -x build/probe_wav ]; then echo "compila antes: ./build.sh"; exit 2; fi
SR=$(ffprobe -v error -select_streams a:0 -show_entries stream=sample_rate \
      -of csv=p=0 "$IN" 2>/dev/null || echo 48000)

THRS="${THRS:--4.0 -2.7 -2.0}"
FREQS="${FREQS:-2500 5000}"
RANGES="${RANGES:-5 12}"
SLOPES="${SLOPES:-8}"
# 0 = RANGE como TECHO (valor de fabrica, lectura del manual);
# 1 = RANGE como OFFSET inyectado en el nodo (lectura literal del esquema).
# Poner OFFS="0 1" para que la matriz compare las dos lecturas.
OFFS="${OFFS:-0}"
# Constantes de los DOS detectadores (hooks DML_ENV_HIF_MS / DML_ENV_FBW_MS, en ms).
# Por defecto los valores del codigo: aguda 0.025 ms (25 us) y banda completa 47 ms.
# P.ej. FBWS="47 20 10" compara la lectura del esquema (lenta) con una referencia local.
HIFS="${HIFS:-0.025}"
FBWS="${FBWS:-47}"

mkdir -p "$OUT"
rm -f "$OUT"/*.wav "$OUT/INDEX.txt"

printf "%-30s %6s %6s %6s %9s %8s %9s %8s\n" \
       archivo THR FREQ RANGE OFF "GR medio" "GR max" "%reduc" "%tope" | tee "$OUT/INDEX.txt"
echo "-------------------------------------------------------------------------" \
     | tee -a "$OUT/INDEX.txt"

# Lista de combinaciones (una por linea). Con BLIND=1 se barajan y los archivos
# se llaman bat01..batNN: asi se puntua sin saber que es cada uno (la clave
# queda en INDEX.txt; no abrirlo hasta terminar la escucha).
# Con DRY=1 entra ademas la toma SECA (sin procesar) como una variante mas:
# control ciego para ver si el bicho mejora de verdad o solo "hace algo".
# Con CONTROL=otro.wav el control ciego es OTRO fichero (p.ej. la toma natural
# contra la que se compara el resultado de procesar una toma con eses de mas).
# Se convierte a float32 con ffmpeg para que ni el formato ni el tamano lo
# delaten; sin ffmpeg se copia tal cual.
COMBOS=""
for sl in $SLOPES; do for of in $OFFS; do for hi in $HIFS; do for fb in $FBWS; do for thr in $THRS; do for fq in $FREQS; do for rng in $RANGES; do
  COMBOS+="$thr $fq $rng $sl $of $hi $fb"$'\n'
done; done; done; done; done; done; done
if [ "${DRY:-0}" = "1" ]; then COMBOS+="seco - - - 0 0 0"$'\n'; fi
if [ -n "${CONTROL:-}" ]; then
  [ -f "$CONTROL" ] || { echo "CONTROL no existe: $CONTROL"; exit 2; }
  COMBOS+="control - - - 0 0 0"$'\n'
fi
BLIND="${BLIND:-0}"
if [ "$BLIND" = "1" ]; then COMBOS=$(printf '%s' "$COMBOS" | shuf); fi

n=0
while read -r thr fq rng sl of hi fb; do
 [ -n "${thr:-}" ] || continue
 n=$((n+1))
 # etiqueta sin printf (el locale con coma lo estropea) ni espacios
 tag="thr${thr}"; tag="${tag//+/p}"; tag="${tag//-/m}"; tag="${tag//./_}"
 tag="${tag}_f${fq}_r${rng}_sl${sl}_o${of:-0}_h${hi:-0}_b${fb:-0}"
 if [ "$BLIND" = "1" ]; then tag=$(printf "bat%02d" $n); fi
 f="$OUT/$tag.wav"
 if [ "$thr" = "control" ]; then         # control ciego: OTRO fichero dado
   if command -v ffmpeg >/dev/null 2>&1; then
     ffmpeg -v error -y -i "$CONTROL" -c:a pcm_f32le -ar "$SR" -ac 2 "$f" >/dev/null 2>&1 || true
   else
     cp "$CONTROL" "$f"
   fi
   printf "%-31s %6s %6s %6s %3s %9s %8s %9s %8s\n" "$tag" "CONTROL" "-" "-" "-" "-" "-" "-" "-" \
          | tee -a "$OUT/INDEX.txt"
   continue
 fi
 if [ "$thr" = "seco" ]; then            # control: la toma tal cual, sin procesar
   # Se pasa por el MISTO camino (RANGE 0 => GR forzado a 0 => salida identica a
   # la entrada, en float32): asi el control ciego no se delata por el formato
   # ni por el tamano del archivo.
   ./build/probe_wav "$IN" 2500 0 0 -o "$f" >/dev/null 2>&1
   printf "%-31s %6s %6s %6s %3s %9s %8s %9s %8s\n" "$tag" "seco" "-" "-" "-" "-" "-" "-" "-" \
          | tee -a "$OUT/INDEX.txt"
   continue
 fi
    txt=$(DML_THR_DB="$thr" DML_SLOPE_X="$sl" DML_RANGE_OFF="${of:-0}" \
          DML_ENV_HIF_MS="${hi:-0.025}" DML_ENV_FBW_MS="${fb:-47}" \
          ./build/probe_wav "$IN" "$fq" "$rng" 0 -o "$f" 2>/dev/null || true)
    res=$(sed -n 's/^RESUMEN //p' <<<"$txt" || true)
    gr=$(sed -n 's/.*grmed=\([0-9.]*\).*/\1/p' <<<"$res" || true)
    mx=$(sed -n 's/.*grmax=\([0-9.]*\).*/\1/p' <<<"$res" || true)
    rd=$(sed -n 's/.*reduc=\([0-9.]*\)%.*/\1/p' <<<"$res" || true)
    tp=$(sed -n 's/.*tope=\([0-9.]*\)%.*/\1/p' <<<"$res" || true)
 printf "%-31s %6s %6s %6s %3s %9s %8s %9s %8s\n" "$tag" "$thr" "$fq" "$rng" "${of:-0}" \
        "${gr:-n/d}" "${mx:-n/d}" "${rd:-n/d}" "${tp:-n/d}" | tee -a "$OUT/INDEX.txt"
done <<< "$COMBOS"

echo
echo "$n variantes en $OUT ; index/clave en $OUT/INDEX.txt"
if [ "$BLIND" = "1" ]; then echo "PRUEBA A CIEGAS: no abras INDEX.txt hasta acabar de escuchar"; fi
echo "para oir en REAPER: arrastra los WAV a pistas consecutivas (misma posicion)"
echo "y mutea/solo por turnos; el original queda como referencia."
