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

---

# Resultados — Lindell 902 (PA) vs DML-206xqp (4-dic)

Renders del Lindell en REAPER (Debian + wine 9.21 + yabridge), analizados con
`tools/versus.py` (`--skip 100` en `stats` para ignorar el arranque). Todos los
bichos sin retardo detectable (0.0 ms). "norm" = centro del arco NORM de cada
frontal (el nuestro son 4 dB); "max" = mando al máximo; "hf" = HF ONLY.
**FREQ 2.5 kHz en los dos** (comparación manzanas con manzanas).

**Cómo leen el mando los dos aparatos** (dato del usuario, por el medidor de
GAIN REDUCTION): en el Lindell, en la posición NORM el led llega hasta **6 dB** y
con el mando al máximo llega a **20 dB** (todos los leds). En el nuestro, la
posición NORM (3ª marca) vale **4 dB** de tope y el máximo 20 dB. La medida cuadra
con lo observado: GR media ≈ 90 % del tope en ambos (6.01 / ~6 dB y 3.65 / 4 dB),
y el tope medido del Lindell en NORM sale 6.8 dB (el medidor de leds es
cuantizado, de ahí la diferencia de unas décimas).

O sea: **su NORM es 6 dB de autoridad y el nuestro 4 dB**, y sin embargo el oído
pidió 4 dB (con 5 ya salían "eses un pelín apagadas"). Se explica por la rodilla:
con la nuestra DURA casi cada ese disparada recibe el tope entero, mientras que la
suya REPARTE ese tope entre muchas más frames (actúa el 46–55 % del tiempo). Mismo
efecto percibido, distinto reparto.

## Cuánto cierra y cuánto tiempo actúa (`ese-musical.wav`)

| bicho | % tiempo (eses) | GR media eses | GR p95 | GR en CUERPO (media) |
|---|---|---|---|---|
| L902 norm | 46.4 % | **6.01 dB** | 6.78 | 5.92 dB |
| L902 max  | 54.7 % | 14.78 dB | 19.77 | 13.65 dB |
| L902 hf   | 46.4 % | 6.54 dB | 7.43 | **1.34 dB** |
| DML norm (RANGE 4) | 45.7 % | **3.65 dB** | 4.00 | 3.69 dB |
| DML max (RANGE 20) | 46.4 % | 15.08 dB | 18.54 | 15.08 dB |
| DML hfonly | 48.5 % | 3.73 dB | 4.30 | 1.67 dB |

## Curva delta→GR (`ratio-sweep.wav`, paso 600 ms)

| delta de entrada | L902 norm | L902 max | DML norm | DML max |
|---|---|---|---|---|
| −12.0 dB | 0.14 | 11.01 | 0.00 | 0.00 |
| −9.0 | 0.87 | 13.12 | 0.00 | 0.00 |
| −6.0 | 1.93 | 14.87 | 0.00 | 0.00 |
| −4.5 | 2.77 | 15.77 | 0.35 | 0.35 |
| −3.0 | 4.02 | 17.02 | 1.53 | 2.22 |
| −1.5 | 4.48 | 17.48 | 2.03 | 3.70 |
| +0.1 | 4.63 | 17.63 | 2.05 | 3.93 |
| +1.7 | 5.53 | 18.53 | 3.70 | 9.42 |

## Transitorios (`hf-step.wav`, ráfaga 1.0–2.0 s)

| | subida al 90 % | aguanta al 50 % | baja a 1 dB | tasa media |
|---|---|---|---|---|
| L902 norm | **1.3 ms** | 26.2 ms | 30.5 ms | 189 dB/s |
| L902 max | **0.6 ms** | 35.9 ms | 46.8 ms | 401 dB/s |
| DML norm | 3.9 ms | 41.8 ms | 46.5 ms | 64 dB/s |

## Voz real: quién devuelve el equilibrio natural

Equilibrio eses/cuerpo y brillo/cuerpo (mediana de envolventes), desvío respecto
a la toma **natural** (negativo = de-ess de más / apagado):

| processed | eses−cuerpo | desvío | brillo−cuerpo | desvío |
|---|---|---|---|---|
| retocada seca (eses de más) | −16.99 | +0.43 | −21.45 | +1.02 |
| L902 norm | −17.46 | **−0.03** | −22.53 | **−0.06** |
| DML norm | −17.32 | **+0.10** | −22.15 | +0.32 |
| L902 max | −18.87 | −1.44 | −24.73 | −2.26 |
| L902 norm sobre voz **natural** | −17.77 | −0.34 | −23.08 | −0.61 |
| DML norm sobre voz **natural** | −17.70 | −0.27 | −22.96 | −0.49 |

## Transparencia con material sin agudo (`lf-tone.wav`)

| | % tiempo | GR media | GR max |
|---|---|---|---|
| L902 norm | 0.0 % | 0.00 | 0.16 dB |
| L902 max | 6.1 % (cuerpo) / 1.6 % (eses) | 0.62 / 0.43 | 1.19 dB |
| DML norm y max | **0.0 %** | 0.00 | **0.00 dB** |

## Conclusiones

1. **Misma arquitectura.** En NORMAL su reducción es **de banda ancha** (cuerpo
   5.92 ≈ eses 6.01), igual que la nuestra; en HF ONLY el cuerpo queda mucho más
   intacto (1.34 dB ellos, 1.67 dB nosotros) con un *spill* parecido. Ninguno
   tiene umbral: el mando RANGE manda sobre la autoridad. Y los dos llegan a
   ~19–20 dB con el mando al máximo. En eso, el modelo del 902 está bien copiado
   por ambos.
2. **Su centro del NORM es casi el doble de autoritario que el nuestro**: ~6.8 dB
   de tope (media 6.0) frente a nuestros 4 dB (media 3.65). Y aun así, en voz
   real los dos dejan el equilibrio dentro de ±0.3 dB del objetivo → **empate
   técnico** en el criterio "devolver la voz a su estado natural".
3. **La diferencia gorda está en la FORMA de la rodilla.** Ellos empiezan a
   cerrar con delta −12 dB (0.14 dB de GR) y suben ~0.37 dB por dB de delta:
   rodilla **ancha y suave**, y por eso actúan en más tiempo (54.7 % vs 46.4 %
   al máximo). Los nuestros: silencio hasta ~−4/−3 dB y luego subida dura
   (rodilla de la comparadora, SLOPE 8, que es lo que pide el lazo analógico
   24.9× + ganancia ~39). Es una diferencia de diseño real, no un error de
   nuestro modelo.
4. **Ellos van más rápidos**: ataque medido 0.6–1.3 ms vs nuestros 1.3–3.9 ms, y
   liberación 30 ms vs 46 ms para llegar a 1 dB. Sus cifras encajan mejor con el
   manual (2 ms / 600 µs) que las nuestras, y la explicación más probable es que
   **nuestra constante de detección (ENV_TC = 10 ms) sobra y enlentece** ataque y
   sobre todo liberación. Candidato de calibración (marcado `CALIB` en `dsp.h`).
5. **Ellos arrancan mal**: al principio del fichero empiezan ~10 dB por debajo y
   abren en ~30–50 ms (con el mando al máximo; ~0.1 dB en NORM). El nuestro
   arranca en 0.00 exacto.
6. Con material sin agudo, ellos dejan ver 0.4–0.6 dB de actuación residual en
   cuerpo con el mando al máximo (1.6–6 % del tiempo); el nuestro, 0.00 dB.

## Hipótesis abierta (para mirar en el esquema)

Que su rodilla sea tan ancha sugiere que en el lazo real hay **suavizado entre la
comparadora y el VCA** (o una ley logarítmica no puntual) que nuestro modelo
trata como ganancia instantánea. Merece mirarse en el manual de servicio
(`docs/ref/service/`): si el aparato real tiene filtrado/accumulation entre el
comparador y el VCA, entonces "SLOPE 8 + rodilla dura" sería incompleto y habría
que añadir una constante de suavizado — lo cual explicaría a la vez su ataque más
rápido y su respuesta gradual desde deltas bajos.

---

# 6. Baseline NUEVO tras aplicar el esquema (4-dic tarde)

Cambio en `src/dsp.h` (**solo lectura → escritura**, orden del usuario: «manda la
evidencia documentada»): **los dos detectadores RMS con constantes de tiempo
distintas**, las del esquema de servicio — rama **aguda τ ≈ 25 µs** (R33 10K ×
C13 ≈ 2.5 nF) y rama **banda completa τ ≈ 47 ms** (R73 10K × C23 4.7 µF) — en vez
del `ENV_TC = 10 ms` único para las dos. Delante del filtro del lazo va el
**promedio de ciclo del rectificador** (1 periodo de FREQ ≈ 0.4 ms con 2.5 kHz);
sin él, un τ de 25 µs es más corto que un periodo de la banda y deja ~14 dB de
rizado a 2×F → falsos disparos del 3.7 % en material sin eses. Evidencia completa
en `docs/SCHEMATIC-NOTES.md` §3 y §6. Hooks: `DML_ENV_HIF_MS`, `DML_ENV_FBW_MS`,
`DML_RECT_MS`, `DML_RANGE_OFF`.

Renders regenerados con el kit de `dml-vs-902` (FREQ 2.5 kHz, MODE NORMAL) en
`/tmp/dmlnew/{norm,max}-*.wav`, analizados contra **los mismos** renders del
Lindell de la sección anterior.

## Transitorios (`hf-step.wav`) — aquí estaba el defecto

| | subida al 90 % | aguanta al 50 % | baja a 1 dB | tasa media |
|---|---|---|---|---|
| L902 norm | 1.3 ms | 26.2 ms | 30.5 ms | 189 dB/s |
| L902 max  | 0.6 ms | 35.9 ms | 46.8 ms | 401 dB/s |
| DML norm **antes** | 3.9 ms | 41.8 ms | 46.5 ms | 64 dB/s |
| **DML norm ahora** | **1.5 ms** | 8.0 ms | 8.7 ms | 342 dB/s |
| DML max **antes** | 6.1 ms | 36.3 ms | 46.8 ms | 377 dB/s |
| **DML max ahora** | **1.2 ms** | 12.8 ms | 21.9 ms | **822 dB/s** |

**Ataque: corregido.** Antes 3.9–6.1 ms; ahora **1.2–1.5 ms**, dentro del manual
(2 ms con reducción ligera, 600 µs con profunda) y del comercial medido (0.6–1.3 ms).
En `probe_range` (dos tonos) el 63 % llega a los **0.7 ms**, y con ráfaga súbita de
ese a los **1.33 ms**.

**Liberación: ahora manda la ley del VCA.** Con el mando al máximo medimos
**822 dB/s**, o sea el dato del manual (**925 dB/s**) casi clavado; antes nos
quedábamos en 377 dB/s porque el detector de 10 ms era el cuello de botella.
Vamos **más rápido que el Lindell** (189 dB/s en NORM) — igual que con la rodilla:
es una elección suya de emulación, no un dato del aparato.

## Cuánto actúa (`ese-musical.wav` y voz real)

| material / bicho | % tiempo (eses) | GR media eses | GR p95 | cuerpo (media) |
|---|---|---|---|---|
| ese-musical — L902 norm | 46.4 % | 6.01 dB | 6.78 | 5.92 dB |
| ese-musical — DML norm **antes** | 45.7 % | 3.65 dB | 4.00 | 3.69 dB |
| **ese-musical — DML norm ahora** | **46.0 %** | 3.63 dB | 4.00 | 3.16 dB |
| voz retocada — L902 norm | 21.7 % | 4.40 dB | 6.32 | 3.97 dB |
| **voz retocada — DML norm ahora** | **52.0 %** | 1.52 dB | 3.65 | 1.48 dB |
| **voz natural limpia — DML norm ahora** | **13.9 %** | 0.52 dB | — | — |

Reparto distinto: el detector agudo rápido hace que **actúe más veces y cierre
menos** (más redistribuido, como el carácter del comercial), pero en voz real el
porcentaje sube bastante (52 % frente al 21.7 % del Lindell).

## Curva delta→GR (`ratio-sweep.wav`)

| delta de entrada | L902 norm | DML norm **antes** | **DML norm ahora** |
|---|---|---|---|
| −12.0 dB | 0.14 | 0.00 | 0.26 |
| −6.0 | 1.93 | 0.00 | 0.26 |
| −4.5 | 2.77 | 0.35 | 0.57 |
| −3.0 | 4.02 | 1.53 | 1.63 |
| −1.5 | 4.48 | 2.03 | 2.21 |
| +1.7 | 5.53 | 3.70 | 3.42 |

La cola por encima de −4.5 dB aparece con el detector rápido: el lazo responde a
las **variaciones de timbre** del cuerpo (no solo a las eses), porque la referencia
de banda completa va a 47 ms y la rama aguda va casi en tiempo real. En el mismo
sentido va el `lf-tone`:

| material sin eses | % tiempo | GR media | GR max |
|---|---|---|---|
| L902 norm | 0.0 % | 0.00 | 0.16 dB |
| L902 max | 6.1 % (cuerpo) | 0.62 | 1.19 dB |
| DML norm **antes** | 0.0 % | 0.00 | 0.00 dB |
| **DML norm ahora** | 18.3 % | 0.39 | 0.51 dB |

Es el precio de la detección cuasi-picosa del esquema. Magnitud pequeña (≤0.5 dB),
pero **`THR_DB = -2.0` se calibró a oído con el detector simétrico viejo**: hay que
volver a votarlo con el nuevo (siguiente paso). Hooks `DML_ENV_HIF_MS` /
`DML_ENV_FBW_MS` permiten A/B sin recompilar.

## Arranque / onset

Con la referencia de banda completa lenta, el paso brusco silencio→señal mete un
transitorio ancho por la rama aguda mientras la referencia está baja: el lazo se
cierra sobre él. `probe_range` lo mide acotado (−13 dB el primer bloque de 5 ms y
cerrado en ~20 ms). **No es un defecto nuestro**: es exactamente lo que muestra el
Lindell medido (≈10 dB abajo en el arranque, 30–50 ms en abrir).

## Objetivo (chirimbolo) con los ajustes nuevos

- `sanity 1 kHz` con el lazo clavado a −20 dB: **THD = 0.000 % (−175.9 dB)**, igual
  antes y después del cambio → la reducción estática no introduce distorsión.
- Barrido de impulso (params de fábrica): <1 kHz **−0.00 dB**, ≥5 kHz **−4.00 dB**
  (el tope del RANGE), **fase 0°** en toda la banda, latencia 0. Sigue siendo un
  split coherente en fase.

## Qué deja esta pasada

1. **Ataque: fiel** ✓ (antes era lo que cojeaba, y era lo que se quejó el usuario).
2. **RANGE: se queda como TECHO** (manual: «atenuación máxima 0…20 dB»; el frontal
   etiqueta el mando en dB y la columna de LEDs también). La lectura literal de
   offset del dibujo está implementada con `DML_RANGE_OFF=1`, y medida: con el mando
   en NORM **clava el medidor en 20 dB en el 18.9 % de los frames**, que es justo el
   «tragado» que el manual prohíbe en la zona NORM. Ver `docs/SCHEMATIC-NOTES.md` §6.
3. **Pendiente**: re-votar `THR` a oído con el detector nuevo, y confirmar en
   Debian el valor máximo del RANGE del Lindell.
