# Comparar nuestro DML-206xqp con otro de-esser (protocolo)

Primera comparación real: **Lindell 902 De-esser** (Plugin Alliance, Windows +
yabridge, medido en el Debian con los plugins autorizados). La idea no es copiar
a nadie ni cambiar nuestro proyecto: es **saber cuánto nos separa** de una
emulación comercial del mismo aparato, y aprender de ella.

No hace falta saber nada por dentro del otro plugin: **la reducción se mide por
fuera**, como diferencia de envolventes entre la toma seca y la procesada.

## 1. Las señales (deterministas, generadas aquí)

```bash
./tools/sig902.py ~/Documents/REAPER\ Media/dml-vs-902
```

Cuatro WAV de 48 kHz / 24 bits, cuerpo de voz sintético (pila armónica con
vibrato y silabeo) + "eses" de ruido de 5–11 kHz, semilla fija → **los mismos
bytes en las dos máquinas**:

| archivo | qué prueba |
|---|---|
| `lf-tone.wav` | cuerpo puro sin agudo: no debe actuar NADA (y delata coloración/latencia interna) |
| `hf-step.wav` | cuerpo constante + ráfagas de ese con bordes **bruscos** → ataque, cuánto aguanta y velocidad de liberación |
| `ratio-sweep.wav` | el nivel de la ese escalonando: **delta** (banda de eses − banda de cuerpo) mide **−12.0 … +1.7 dB** en pasos de 1.5 dB, paso 600 ms → **curva delta→GR**: ahí se ven su umbral y su pendiente |
| `ese-musical.wav` | "frase" con eses de duración y nivel variables → comportamiento global: % del tiempo actuando, profundidad, bombeo |

El barrido viene **autocalibrado**: `sig902.py` genera, mide el delta real de cada
escalon con las mismas bandas que usa el analizador y ajusta el nivel de la ese
hasta la escalera objetivo (por eso los deltas medidos salen redondos).

## 2. Render en REAPER (en la máquina con el Lindell autorizado)

Por cada señal y cada ajuste, una pista con el WAV **sin ningún otro FX** y el
plugin. Ajustes fijos del Lindell: **MODE = NORMAL** (HF ONLY apagado),
**LISTEN apagado**, **OUTPUT / In Gain = 0 dB**. Ajustes a probar:

| pasada | RANGE | MODE | por qué |
|---|---|---|---|
| A | **centro del NORM** (su 3ª marca — en nuestro plugin, 4 dB) | NORMAL | la comparación principal |
| B | **máximo** (20 dB) | NORMAL | autoridad: dónde se clava y cómo se aplasta |
| C | centro del NORM | **HF ONLY** | si baja o no el cuerpo de la voz |

Pistas prácticas:

- El dial de RANGE del Lindell **no lleva cifras en las marcas intermedias** (solo
  0dB, 10 y 20dB, igual que el nuestro). Para poner un valor exacto: en REAPER,
  clic derecho sobre el parámetro → *Set parameter to value* (o teclear en el
  campo de texto del slider). **Anota lo que muestra** (¿dB o %?), porque eso ya
  nos dice cómo mapean ellos el mando.
- Render: **48 kHz, WAV de 32 bits float**, *dither* **OFF**, sin normalizar, sin
  tocar el máster. Exportar la pista (o "stems/selection to disk").
- La compensación de retardo de REAPER puede estar a su bola; **da igual**: el
  analizador alinea solo (busca el retardo hasta ±80 ms).
- Nombra los ficheros para que el analizador los identifique:
  `l902-norm-ratio-sweep.wav`, `l902-max-ratio-sweep.wav`, … y trae también la
  **seca** (o usa los WAV originales, que son idénticos).

## 3. Análisis (aquí)

```bash
V=~/Documents/REAPER\ Media/dml-vs-902

# a) cuanto actua y cuanto cierra, por bandas (cuerpo / eses / brillo)
./tools/versus.py $V/ese-musical.wav $V/l902-norm-ese-musical.wav dml-norm.wav \
     --names L902,DML

# b) curva delta->GR (umbral y pendiente)
./tools/versus.py $V/ratio-sweep.wav $V/l902-norm-ratio-sweep.wav dml-norm.wav \
     --names L902,DML --mode steps

# c) ataque / liberacion
./tools/versus.py $V/hf-step.wav $V/l902-norm-hf-step.wav dml-norm.wav \
     --names L902,DML --mode timing --onset 1.0 --offset 2.0
```

`--mode stats` (por defecto) da, en cada banda: **% del tiempo reduciendo, GR
media, p95 y máximo**. `--csv f.csv` vuelca GR(t) a 1 ms para graficar. El
filtrado de bandas es en **fase cero**, así que no añade retardo y la comparación
no se contamina.

Lectura de cada medida:

- **`cuerpo` con GR > 0** → el bicho baja la voz entera (banda ancha). En NORMAL
  es normal; en HF ONLY no debería pasar. Aquí se ve si el Lindell es de banda
  ancha o de split-band de verdad.
- **`steps`** → dónde empieza a cerrar (su "umbral", que **no es un control**) y
  con qué pendiente. El nuestro: THR = −2 dB y SLOPE = 8 en **nuestra métrica
  interna** (HF vs banda completa); la columna `delta entrada` es una **proxy
  externa** (banda de eses − banda de cuerpo), así que la cifra absoluta no es
  comparable con la constante interna — lo que sí es comparable es **dónde
  empieza y qué forma tiene** la curva de cada bicho en ese eje.
- **`timing`** → la subida la domina la **media de ~10 ms del detector** (no el
  VCA); `aguanta al 50 %` es el detector descargando, y la `tasa media de
  liberación` es lo que se parece al dato del aparato (**~925 dB/s de VCA**).

## 4. Baseline nuestro (para comparar contra algo)

Generado aquí con `probe_wav` a FREQ 2.5 kHz, MODE NORMAL, sobre las mismas
señales (nuestro plugin no mete retardo: 0.0 ms detectado):

| prueba | RANGE 4 (NORM) | RANGE 20 |
|---|---|---|
| `lf-tone` — % tiempo actuando | **0.0 %** (transparente) | **0.0 %** |
| `ese-musical` — % tiempo actuando (eses) | 44.9 % | 45.6 % |
| `ese-musical` — GR media / p95 / max (eses) | 3.64 / 4.00 / 4.00 dB | 15.00 / 18.56 / 18.86 dB |
| `ratio-sweep` — GR a delta −3.0 / −1.5 / +1.7 dB | 1.53 / 2.03 / 3.70 dB | 2.22 / 3.70 / 9.42 dB |
| `hf-step` — subida al 90 % | 3.9 ms | 6.1 ms |
| `hf-step` — aguanta al 50 % / baja a 1 dB | 41.8 / 46.5 ms | 36.3 / 46.8 ms |
| `hf-step` — tasa media de liberación | 64 dB/s | 377 dB/s |

En NORMAL la GR es **idéntica en cuerpo, eses y brillo** (banda ancha, como el
aparato): esa es la firma que hay que contrastar con el Lindell.

## 5. Cautelas

- La proxy de delta (eses − cuerpo) **no es** la métrica interna de ningún plugin:
  solo es el eje común. Para el nuestro podemos además sacar la métrica interna
  real (`probe_wav` imprime `delta`), y para el Lindell no tenemos más remedio
  que el eje externo.
- Los plugins de emulación suelen meter **ganancia de salida, realce "aire" o
  filtros de coloración**: si en `lf-tone` sale GR > 0 o cambia el espectro, eso
  es coloración, no de-essing, y se apunta aparte.
- Que el Lindell sea **JUCE + iLok** y vaya bajo wine/yabridge: no debería afectar
  al audio (procesa en double, sin re-muestreo), pero conviene mirar en la
  pasada `lf-tone` que el retardo detectado sea estable.
