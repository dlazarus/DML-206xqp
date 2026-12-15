# PLAN / ESTADO — DML-206xqp (clone dbx 902, CLAP)

> Al reanudar: leer esto + `docs/ARRANQUE.md` si existe. Verdad de campo =
> `./build.sh` (debe acabar en `RESULTADO: TODO OK`) y REAPER con
> `~/.clap/DML-206xqp.clap` (`./build.sh install`).

## Estado (último cierre de sesión)

### Interfaz: CONGELADA y portada ✔
- El usuario dio el OK explícito al mockup (`mockup/index.html`) como
  **interfaz de salida**. No se cambia sin pedido explícito.
- Portada al plugin con el **método híbrido** (docs/GUI-METHOD.md):
  placa PNG exportada del mockup (`src/assets/plate.png`, 2×, incrustada por
  CMake vía `tools/embed.py` → `build/plate_png.h`) + dinámico en vector
  (LEDs con glow, botones, punteros, lecturas). Ventana 220×770.
- Regenerar placa tras tocar el mockup: `tools/export_plate.sh`
  (usa Chromium; sin Chromium deja la placa versionada).
- Geometría en unidades de diseño del mockup (400×1400) en `src/layout.h`.
- Detalles fijados a pulso por el usuario (no "arreglar" sin pedir):
  - DML en mayúsculas; versión `v0.1.0` (rótulo = "v" + DML_VERSION).
  - Botones IN y MODE: mismo dibujo, 66 px, **dos círculos concéntricos**
    (gradientes 50/50), aro oscuro; **IN invertido: oscuro=pulsado=IN
    procesando, claro=suelto=bypass**; MODE oscuro=HF ONLY.
  - Perilla FREQ y RANGE **mismo tamaño** (100 px, r=50); ticks de 15 px
    **tocando** la perilla; FREQ 5 ticks equidistantes 7h–5h.
  - Cuña NORM = sector centrado en la **3ª marca** (−50°), recorre un tramo
    (−75°…−25°), sobresale lo mismo que las marcas (r51–65).
  - Etiquetas medidas de la foto y luego ajustadas al gusto del usuario
    (1.8K/4K sin tocar marcas; NORM algo baja; "10" pegado a su marca +4/+4).

### Escala del RANGE: NO lineal (fiel al frontal) ✔
- Marcas 1..5 = 0..10 dB (2,5/tramo); marcas 5..7 = 10..20 dB (5/tramo).
  La etiqueta "10" cae en la 5ª marca (por eso el frontal no es lineal).
- Helpers `rangeNormToDb`/`rangeDbToNorm` en `src/params.h` (angulo↔valor).
  El **parámetro CLAP sigue 0..20 dB lineal**; la curva solo afecta al mando.
- Default RANGE = 3ª marca = **5.0 dB** (centro de la cuña NORM).
  Zona NORM documentada: 3.75–6.25 dB.

### DSP: implementado, **pendiente de calibrar a oreja** ← siguiente paso
- `src/dsp.h`: LP2 Butterworth + todo-paso complementario, detectores RMS en
  dB, relación Δ con THR/SLOPE, attack program-dependent 2 ms→600 µs, release
  925 dB/s, VCA lineal en dB, NORMAL/HF ONLY con crossfade 5 ms, bypass 5 ms.
- Constants CALIBRABLES: `THR=-4.0`, **`SLOPE=8.0`** (y afinar zona NORM a oído).

### Techo de la curva de comparación: **CORREGIDO (3-dic, OK del usuario = opción A)**
- Síntoma oído: subiendo RANGE y el nivel del agudo, los LEDs **nunca llegaban
  a los 20 dB**.
- Causa (estructural, no de LEDs): Δ = HF − banda_completa **está acotado** (la
  HF es subconjunto de la completa; techo medido **+1.9 dB** a ~2×FC por la
  joroba del split complementario). Con `SLOPE=1.6` el techo de la curva era
  (1.9−THR)·SLOPE = **9.4 dB** y RANGE solo sujetaba por encima de ~9 dB.
  Medido entonces: RANGE 8/12/16/20 daban todos GR 6.16 dB.
- Arreglo fiel al aparato: **SLOPE 1.6 → 8** (rodilla dura, como el lazo real
  con su 249K/10K = 24.9× + comparadora ~39). Ahora la GR barre 0..20 dB y
  **RANGE manda en toda la escala** (error < 0.01 dB en el barrido 0..20).
- Fix extra del **ataque program-dependent**: la cota antigua (excess 10→20 dB)
  era inalcanzable (excess real ≲ 6 dB) ⇒ el ataque **nunca** bajaba de 2 ms
  (código muerto). Reescalado a la demanda de reducción (`excess*SLOPE`):
  10 dB pedidos → ~1.3 ms, ≥20 dB → 600 µs. Medido: 63 % en 4 ms (lo domina el
  detector RMS de 10 ms), release total 21.3 ms (20 dB / 925 dB/s ✓).
- Regresión en repo: **`test/probe_range.cpp`** (nuevo, en `./build.sh`): tabla
  GR vs relación HF/LF, barrido de RANGE con error, techo 20 dB, material grave
  transparente, ataque/release.
- Consecuencia a vigilar a oreja: con rodilla dura **THR es la perilla
  sensible** (una senoidal pura en la zona de la joroba, ~2×FC, pide tope de
  GR). El 1 kHz con FREQ 2.5k cae justo en la rodilla (delta ≈ −4.2 dB).

### Pruebas ciegas de RANGE — lección de diseño y 3ª tanda (en curso)

**Tanda 1 (`dml-range-ciego`, descartada):** natural procesada contra la propia
natural. No vale: la que tiene más eses gana por definición.

**Tanda 2 (`dml-esser-natural`, votada el 4-dic):** se procesa `test-s.wav` (eses
subidas a propósito) y el control ciego es `original-s.wav` (natural).
**Voto: ganó el control (la natural) y «las 6 con las eses demasiado marcadas;
ninguna me valdría en una mezcla».** Y el oido tenia razón — medido con
`tools/natural.sh` (relación eses/cuerpo, no nivel absoluto):

- `test-s.wav` trae **+3.46 dB (5–10k) y +4.72 dB (10–20k)** sobre la natural.
- Desvío del equilibrio **respecto a la natural** tras procesar (0.00 = igual):

| RANGE | THR −4 | THR −2 | THR −1 |
|---|---|---|---|
| 5 | +0.60 / +1.22 | +0.77 / +1.16 | +0.99 / +1.44 |
| 6 | +0.13 / +0.58 | +0.41 / +0.60 | +0.68 / +0.97 |
| 7 | −0.28 / −0.01 | **+0.09 / +0.11** | +0.41 / +0.55 |
| 8 | −0.65 / −0.56 | −0.17 / −0.33 | +0.19 / +0.21 |

Con THR −2 hacen falta **RANGE ≈ 7** para devolver el equilibrio natural — **fuera
de la región NORM** (que acaba en 6.25). O sea: la tanda 2 no discriminaba porque
el objetivo estaba **fuera de la autoridad de la herramienta**; con RANGE ≤ 6
sobraban eses de verdad. Y un estante de EQ de +4 dB no es un problema de eses
real: es brillo permanente, no transitorio.

**Lección:** una prueba a ciegas solo discrimina si el problema es del tamaño que
la herramienta puede resolver, y el criterio correcto es la **relación
eses/cuerpo** (bandas 150–3k / 5–10k / 10–20k), no el nivel absoluto.

**Tanda 3 (`dml-natural-3`, votada el 4-dic):** problema fabricado a la medida de la
herramienta = natural + highshelf **+3.0 dB @ 6 kHz** → exceso medido
+1.44 / +2.16 dB. Grid **RANGE 2 / 3.5 / 5 / 6.5 / 8** (THR −2, FREQ 2.5k) + la
**natural como control ciego** (`CONTROL=`). Predicción por medida:

| RANGE | eses–cuerpo | brillo–cuerpo | |
|---|---|---|---|
| sin procesar | +1.44 | +2.16 | sobran eses |
| 2 | +0.76 | +1.12 | sobran eses |
| 3.5 | +0.37 | +0.48 | sobran eses |
| **5** | **+0.09** | **−0.03** | **en su sitio** |
| 6.5 | −0.13 | −0.43 | de-ess de más |
| 8 | −0.28 | −0.73 | de-ess de más |

**RANGE 5 — el centro del NORM *con la escala de entonces* — cae clavado en el equilibrio natural.** Si al
oir la tanda sale que el ítem «más natural» es ese, queda confirmado a la vez el
THR −2.0 y el centro del NORM. Escalón ~0.4 dB por paso: es una prueba fina.

**Voto de la tanda 3** (clave revelada después de puntuar):

| ítem | qué era | veredicto del oyente |
|---|---|---|
| bat01 | **CONTROL (voz natural)** | ok — **el mejor** |
| bat03 | RANGE 3.5 | ok — 2º |
| bat06 | RANGE 2 | ok — 3º |
| bat04 | RANGE 5 | «eses un pelín apagadas» |
| bat02 | RANGE 6.5 | «eses demasiado apagadas» |
| bat05 | RANGE 8 | «eses demasiado apagadas» |

El oído eligió **menos autoridad de la que marcaba la medida** (el blanco estaba
en RANGE 5; los «ok» fueron 2 y 3.5). Se entiende bien: la medida de
relación eses/cuerpo trata el brillo propio de la ese como «exceso que quitar»,
pero ese brillo es precisamente lo que hace que una ese suene a ese. Y con THR −2
cuando el aparato actúa **se va al techo siempre** (17–21 % de las frames al tope
en todos los ajustes), o sea RANGE no modula cuánto se cierra sobre cada ese:
fija cuánto se **aplasta la peor**. De ~5 dB hacia arriba la peor ese pierde su
carácter y suena «apagada».

**Decisión: RANGE de fábrica 5.0 → 4.0 dB, y el centro del NORM pasa a ser
4.0 dB.** El usuario quiso que el mando **arranque en el centro del arco NORM**
(la posición que el manual recomienda), así que no se movió el valor al borde de
la zona: se **reescaló la curva mando→dB** para que ese centro valga 4 dB. Las
marcas 2ª–4ª no llevan cifra impresa en la placa (solo están impresos 0 dB, 10
y 20 dB), luego la placa congelada **no se toca**: `RANGE_MARK_DB` pasa de
0/2.5/5/7.5/10/15/20 a **0/2/4/6/10/15/20**, el arco NORM (−75°…−25°, media
marca a cada lado de la 3ª) queda en **3.0–5.0 dB centrado en 4.0**, y el
mandito arranca apuntando a la 3ª marca, en medio del NORM. Check nuevo en
`host.cpp`: «el centro del arco NORM coincide con el valor de fábrica».

Que el NORM sea ahora 3–5 dB encaja con lo oído: los «ok» fueron 2 y 3.5, el 5
ya sonaba «un pelín apagado», y 6.5/8 (fuera del NORM) «demasiado apagados».
Para un caso serio el operador sube RANGE — para eso está el mando.

Herramientas nuevas: `tools/natural.sh` (la tabla de desíos anterior, para
cualquier par objetivo/problema) y `CONTROL=<fichero>` en `tools/battery.sh`
(control ciego metido en el barajado, pasado a float32 por ffmpeg — audio bit a
bit el original, verificado con MD5 — para no delatarse por tamaño ni formato).

### Voto a oído de la batería a ciegas (3-dic) → **THR_DB = −2.0**

16 variantes, toma natural, escucha atenta del usuario (categorías: "S
tragadas" = eses flojas/artificiales; "voz raspada" = vaivén del cuerpo).
Clave revelada después de puntuar:

| bat | THR | FREQ | RANGE | %reduc | GR medio | eses | voz |
|---|---|---|---|---|---|---|---|
| 02 | −1.0 | 5k | 5 | 12.8 % | 0.62 | **bien** | bien |
| 09 | −2.0 | 2.5k | 5 | 19.9 % | 0.92 | **casi bien** | bien |
| 16 | −4.0 | 5k | 5 | 19.6 % | 0.95 | **práct. bien** | bien |
| 07 | −2.0 | 5k | 5 | 14.7 % | 0.69 | ligerísimamente | bien |
| 08 | −2.7 | 2.5k | 5 | 24.9 % | 1.14 | parecen bien | muy leve raspada |
| 05 | −2.7 | 5k | 5 | 16.6 % | 0.79 | ligeramente | bien |
| 04 | −1.0 | 2.5k | 5 | 15.1 % | 0.70 | algo | bien |
| 01 | −4.0 | 2.5k | 5 | 35.7 % | 1.62 | tragadas | **cuerpo raspado** |
| 15 | −1.0 | 2.5k | 12 | 15.1 % | 1.41 | algo | algo raspada |
| 03 | −1.0 | 5k | 12 | 12.8 % | 1.39 | demasiado | bien |
| 11 | −2.0 | 5k | 12 | 14.7 % | 1.58 | muy tragadas | muy raspada |
| 13 | −2.7 | 5k | 12 | 16.6 % | 1.76 | tragadas | algo raspada |
| 14 | −2.0 | 2.5k | 12 | 19.9 % | 1.96 | muy tragadas | lige. raspada |
| 06 | −4.0 | 5k | 12 | 19.6 % | 2.15 | tragadas | bien, peor que 3/4/5 |
| 12 | −2.7 | 2.5k | 12 | 24.9 % | 2.41 | muy tragadas | muy raspada |
| 10 | −4.0 | 2.5k | 12 | 35.7 % | 3.48 | **muy tragada** | **muy raspada** |

Lo que deja claro (con las cautelas de n=1 oyente y 1 toma):

1. **RANGE 5 ≫ RANGE 12 en las 8 parejas** con mismo THR×FREQ, y 7 de las 8
   variantes con RANGE 12 trajeron "voz raspada" (vaivén del cuerpo por la GR
   de banda ancha). Es exactamente el aviso del manual: pasado la región
   NORMAL las eses se "trag" y se nota. **Queda validado a oído estar en el NORM
   y no fuera** (el valor entonces era 5 dB; hoy el centro del NORM es 4 dB, ver
   la tanda 3 abajo).
2. **Decision: `THR_DB = -2.0`** (antes −4.0). Es la mejor con FREQ de fábrica
   (2.5k) y 2a del total, y el mejor compromiso entre 2.5k y 5k. Con THR −4 a
   2.5k: 35.7 % del tiempo reduciendo y "cuerpo raspado" (peor de RANGE 5).
3. **Hipótesis nueva**: con rodilla dura, un THR *dentro* del cumulo de eses da
   acción a medias (unas eses sí, vecinas no) y suena inconsistente; con THR en
   el borde del cumulo (-2) la acción es coherente. Por eso -1 a 2.5k (más
   perezoso) no ganó pese a reducir menos.
4. **Confusión que queda**: las variantes que reducen más suenan más bajas (GR
   medio hasta 3.48 dB). El voto castiga el "tragado", que es justo lo que hace
   bajar el nivel, así que parte del resultado puede ser sonoridad. Falta
   ronda con **nivel compensado** y con **otra voz** para confirmar.

### Calibración de THR: batería generada y votada (ver arriba)
- Batería a ciegas generada (3-dic): 16 variantes (THR −4.0/−2.7/−2.0/−1.0 ×
  FREQ 2.5k/5k × RANGE 5/12) sobre la toma **natural** alineada, en
  `~/Documents/REAPER Media/dml-bateria/` (fuera del git), barajadas como
  `bat01…bat16`; la clave, en su `INDEX.txt`.
- Medido de cada variante (instantáneo, SLOPE 8): GR medio 0.62…3.48 dB,
  % del tiempo reduciendo 12.8…35.7 %. El oído decide; con el voto se fija
  `THR_DB` (y en su caso FREQ de fábrica) en `src/dsp.h` + docs.
- Cuidado con el **sesgo de sonoridad**: las variantes que reducen más suenan
  más bajas (RMS −0.6…−2.6 dB por debajo del original). Vale comparar el
  *carácter* de la ese y del cuerpo de la voz, no el nivel; si hace falta, se
  genera otra batería con compensación de RMS.

### Baseline de calibración con voz real (3-dic, `~/Documents/REAPER Media/test-s.wav`)

Pista de terceros (16 s, 48 kHz, 24 bit, estéreo; el usuario retocó a mano el
nivel de las eses para probar). Analizada con `probe_wav` (FREQ 2.5k, fuera de
la DAW). **OJO: no es una toma natural — las eses están exageradas a propósito,
así que sus estadísticas sirven como estrés, no para fijar THR definitivo.**

- Nivel: peak −11.1 dBFS, RMS(mono) −27.1 dBFS.
- `delta` (HF − banda completa) cada 2.7 ms: min −19.4 | p05 −13.0 | p25 −7.5 |
  **mediana −5.0** | p75 −2.6 | p90 **+0.3** | p95 +0.6 | p99 +0.8 | max **+1.6**.
- El histograma es **bimodal**: cuerpo de voz sonorada en −5…−9 dB y un pico
  aparte en 0…+1.6 dB (11.2 % del tiempo). El techo +1.6 coincide con el techo
  medido del split (+1.9): en los momentos HF-dominantes la demanda es siempre
  ≥ tope, luego **RANGE fija la profundidad y THR solo decide cuándo**.
- El pico 0…+1.6 no son solo eses: la traza muestra frames de nivel muy bajo
  (−45…−55 dBFS, colas de palabra/respiración) con delta ≈ −1 → también pillan
  el tope. Un THR pegado a 0 seguiría pillando esas colas.
- Barrido de rodilla (curva instantánea, SLOPE 8, RANGE 5): con THR −4 reduce el
  36.4 % del tiempo; con THR −2 el 20.8 %; con THR −1 el 15.8 %. La voz limpia
  (delta −5…−9) queda fuera con THR ≥ −2.
- Δ por FREQ (mediana): 1.2k −1.8 | 1.8k −3.3 | 2.5k −5.0 | 3.5k −7.2 |
  5k −9.7 | 8k −13.3 → ~−4 dB por octava; el pico de las eses sigue en ~0…+1.6
  a todas las frecuencias.
- ~~Pendiente: hace falta la misma toma sin retocar~~ **Hecho**: ver la sección
  siguiente (par alineado original/retocada).

### Comparacion voz natural vs eses retocadas (3-dic, original-s.wav / test-s.wav)

**Alineacion verificada** (la primera version del original NO estaba alineada —
silencios en 0.5/0.75/8.9 s frente a 5.4/9.9 s—; el usuario la re-renderizo a
mano). Con la version nueva: **correlacion de envolvente 0.977 con desfase
0 ms**, asi que SI hay comparacion frame a frame. Herramienta:
`probe_wav A.wav [freq] [range] [mode] --diff B.wav`.

- Niveles equivalentes: peak −11.6 / −11.1 dBFS, RMS −27.6 / −27.1 dBFS.
- El refuerzo aplicado, **banda por banda** (ffmpeg `volumedetect`, media/RMS):
  | banda | original | retocado | delta |
  |---|---|---|---|
  | 20–250 | −35.5 | −35.1 | +0.4 |
  | 250–1k | −30.4 | −30.1 | +0.3 |
  | 1k–2.5k | −33.9 | −33.5 | +0.4 |
  | 2.5–5k | −39.8 | −39.6 | +0.2 |
  | **5–10k** | −44.6 | −41.2 | **+3.4** |
  | **10–20k** | −48.8 | −44.0 | **+4.8** |
  O sea: las eses realzadas viven por encima de 5 kHz.
- `delta` a FREQ 2.5k es **casi igual en los dos** (mediana −5.0 en ambos; p90
  +0.1 vs +0.3). Explicacion: con split de 2 polos en 2.5k, la banda HF la
  domina la zona 2.5–5k (−40 dB), que no se tocó; el refuerzo de 5–20k, con menos
  energia, solo mueve el total HF ~+1.7 dB y el banda-completa ~+0.5 dB.
- **Medida frame a frame con la toma ya alineada** (`delta(B) − delta(A)`,
  6000 pares de 2.7 ms, RANGE 5):

  | FREQ | media \|dif\| | pares con \|dif\|>1 dB | en esos pares: ΔA / ΔB | con THR −4: reduce A / B |
  |---|---|---|---|---|
  | 2.5k | 0.11 dB | 3.2 % (193) | −3.7 / −2.1 dB | 52 % / 70 % |
  | 5k   | 0.16 dB | 5.2 % (309) | −3.8 / −2.8 dB | 51 % / 59 % |

  Desfase medio en esos pares **+1.3 dB** (mediana +1.5, p90 +3.4, max +5.1 en
  2.5k; max +6.4 en 5k).
  **Correccion**: la tabla «p90 +1.2 dB a 5k» que puse antes estaba medida sobre
  la toma **desalineada**; con la alineada la mediana de `dif` es ~0.00 dB y el
  efecto queda **concentrado** en el 3–5 % de los frames, que son los de la ese.
- Que un refuerzo de +3.4/+4.8 dB mueva Δ solo ~+1.3 dB **es propio del diseño
  en log**, no un fallo: Δ es una relación contra la banda completa y la energía
  realzada es minoritaria en las dos bandas. El aparato, igual: no «persigue» el
  nivel de la ese, pregunta *¿manda el agudo?* y aplica el RANGE.
- Consecuencia de disenio (fiel, no es un defecto): **FREQUENCY no solo elige
  "donde", tambien "cuanto"** — delta cae ~4 dB por octava al subir FREQUENCY,
  y el umbral es UNA constante sin compensacion (en el aparato es el trim unico
  "THR OFFSET", con el offset fijo HP 10K / FBW 7K3 ≈ 2.7 dB). Subir FREQUENCY
  vuelve la maquina mas perezosa; por eso el manual manda "barrer" el mando.
- Candidatos de THR, con su razon:
  - **−4.0** (actual): máxima sensibilidad a la diferencia entre natural y realzado
    (el histograma tiene su maxima densidad en −5..−3, ahi un +1 dB cruza la
    rodilla); pero actua ~36 % del tiempo a FREQ 2.5k, colas de palabra incluidas.
  - **−2.7**: ancla analogica — el offset de entrada HP(+2.7 dB) contra FBW
    pone el balance del comparador ahi (ver esquemas de servicio).
  - **−2.0**: la voz sonorada (−5..−9) queda fuera y solo entran los momentos
    HF-dominantes (~20 % del tiempo).
- Sesion de oido con este material: **FREQ 2.5k (las 12 en punto del manual),
  RANGE 5 (NORM), THR −4 tal cual**. Con la toma alineada se ve que los pares de
  la ese caen en Δ ≈ −3.7, justo encima de la rodilla: THR −4 pilla ~la mitad de
  las eses naturales y ~70 % de las realzadas. Subir FREQUENCY a 5k (Δ medio
  −9.3) sirve para comprobar el acople FREQUENCY↔umbral, no como punto de
  partida. THR −2 dejaria pasar casi todas las eses naturales (solo reduce el
  ~20 % del tiempo).

### Puerta de nivel: **CORREGIDO (3-dic)**
- Defecto medido antes de arreglarlo: con **entrada en silencio** el GR se
  clavaba en el tope (20 dB con RANGE 20) y la primera nota tras un silencio
  salía **−19 dB** y tardaba ~22 ms en recuperarse.
- Causa: `reset()` siembra los dos acumuladores en 1e-9 y los `log10` llevan
  `+1e-12`; con silencio ambas bandas leen igual ⇒ Δ→0 ⇒ excess=+4 ⇒ GR al tope.
- Arreglo fiel: **puerta de nivel** sobre el detector de banda completa, con la
  ventana documentada en el manual (ver RESEARCH.md): "operates uniformly over
  input range of **−40 dBu to +24 dBu**". Con 0 dBFS anclado en el techo
  analógico (+24 dBu), −40 dBu = **−64 dBFS** ⇒ `GATE_DB = -64.0`, rampa suave
  `GATE_SOFT = 6.0` dB (la demanda se escala con `gate`, no se corta en seco).
  El `-60 dBu` que recordaba el usuario es el "60 dB" del manual (la misma
  ventana redondeada): −60 dBFS queda a 4 dB, inaudible.
- La puerta es de **nivel**, no de relación: sigue sin haber umbral que tocar
  (principio del aparato). `inPresent()` (LED IN) ahora comparte `GATE_DB`.
- Verificado en `probe_range`: silencio → GR 0.00 dB; la nota tras el silencio
  sale a su nivel (peor bloque −0.24 dB, era −19 dB); material agudo a
  −80 dBFS → GR 0.00, a −50 dBFS → GR 20.00 (la puerta no depende del espectro).
- Efecto colateral sano: el probe de "techo de GR" ya no puede hacerse con
  amplitud 0 (eso medía el defecto del suelo log); se hace con 7 kHz real a
  −14 dBFS.

## Investigación calibración de la comparación (sesión GUI, fin)
- **THR=-4 / SLOPE=1.6 son estimaciones iniciales mías**, sin fuente. No
  existe spec publicada de la curva de comparación del 902 (el manual no la da;
  los preprints AES de dbx son de pago/sin PDF abierto).
- Conseguído el **juego completo de esquemas de servicio del 902** (espejo
  polaco bee.mif.pg.gda.pl + archive.org) → guardados en `docs/ref/service/`
  (gitignored). Lectura del esquema "RMS Control & VCA" (rev. 7/1980):
  - Los 2 detectores son dbx **146221** (RMS-DC con salida ~logarítmica).
  - El drive de entrada **no es igual**: HP con 10K, FBW con 7K3 → ≈**2.7 dB**
    de offset ya integrado en la comparación.
  - La diferencia (HP−FBW) se suma con ganancia **249K/10K ≈ 24.9x** y hay una
    rama comparadora (gain ~39, diode dbx 140031) que define la rodilla.
  - **RANGE (panel) inyecta el umbral** en el nodo sumador vía 820K (más
    RANGE = más CV). El trim de fábrica se llama literalmente **"THR OFFSET"**
    (R51 50K) + trims "SYM": dbx calibraba la comparación a mano por unidad.
  - HF ONLY = conmutador S2 que manda HP (en vez de la banda completa) a la
    entrada del VCA — coincide con nuestro modelo DSP.
- Falta el PDF "dbx 902 Calibration Procedure (1990)" (attachment de groupdiy
  que exige registro; sin copia pública encontrada ni en Wayback). Opción: que
  el usuario se registre gratis en groupdiy y lo descargue.
- Conclusiones para la calibración: THR debería arrancar cerca del offset
  analógico (≈2.5-3 dB, no -4), y SLOPE 1.6 es plausible de orden de magnitud
  pero a ajustar. La pieza que manda es el oído + chirimbolo.

### Detectadores ASIMÉTRICOS (4-dic tarde): **CORREGIDO EL ATAQUE** ← lo más importante de la pasada
- Queja del usuario: «el ataque del nuestro es lento». Confirmado por el esquema de
  servicio: los dos conversores RMS del aparato **no** comparten constante — rama
  aguda **τ ≈ 25 µs** (R33 10K × C13 ≈ 2.5 nF) y banda completa **τ ≈ 47 ms**
  (R73 10K × C23 4.7 µF). Nosotros teníamos un `ENV_TC = 10 ms` para las dos.
- Aplicado en `src/dsp.h`: dos constantes + **promedio de ciclo del rectificador**
  (1/FC) delante del filtro del lazo (sin él, 25 µs < un periodo ⇒ ~14 dB de
  rizado ⇒ falsos disparos). Todo con hooks: `DML_ENV_HIF_MS`, `DML_ENV_FBW_MS`,
  `DML_RECT_MS`, `DML_RANGE_OFF`.
- Medido (`probe_range` OK, `versus.py` contra los renders del Lindell):
  ataque **3.9–6.1 ms → 1.2–1.5 ms** (manual: 600 µs–2 ms; comercial: 0.6–1.3 ms);
  liberación con el mando al máximo **822 dB/s** (el 925 dB/s del manual);
  referencia de banda completa tarda **70 ms** en leer +12 dB (program-dependent ✔).
- Efecto secundario documentado: actúa **más veces y cierre menos** (voz retocada:
  52 % del tiempo, media 1.52 dB; `lf-tone` sin eses: 18.3 % a 0.39 dB). THD sigue
  en −176 dB y la respuesta en frecuencia/fase no cambia (chirimbolo).
- **RANGE se queda como TECHO** (manual «atenuación máxima 0…20 dB» + frontal en dB);
  la lectura de offset literal del dibujo está implementada (`DML_RANGE_OFF=1`) y
  medida: clava el medidor en 20 dB con el mando en NORM. Ver `docs/SCHEMATIC-NOTES.md` §6.
- Regresiones nuevas en `test/probe_range.cpp`: la referencia de banda completa es
  LENTA (20–200 ms), la rama aguda es RÁPIDA (<4 ms), y el hoyo del onset tras
  silencio queda **acotado** por el techo y se cierra (antes se comprobaba que no
  hubiera hoyo: el aparato y el comercial sí lo tienen, ~10 dB / 30–50 ms).

## Siguiente sesión (plan)
0. **Re-votar `THR_DB` a oído con el detector nuevo** (el −2.0 actual se calibró con
   el detector simétrico viejo). Herramientas: `DML_ENV_HIF_MS`/`DML_ENV_FBW_MS`,
   `./tools/battery.sh`, `./tools/natural.sh`. Decidir también si se quiere seguir
   con el RANGE de techo (recomendado, ver arriba) y confirmar en Debian el máximo
   del RANGE del Lindell.
1. **Calibración de THR a oreja en REAPER** con grabaciones vocales reales con
   sibilancia (el usuario aún no tiene buenas señales: conseguirlas primero):
   - Barrer RANGE/FREQ a oído; ajustar **THR** en `src/dsp.h` (SLOPE ya dura).
   - Comprobar: NORM natural, HF ONLY no oscurece graves, ataque sin pomadez,
     release creíble, LEDs coherentes con la GR real (ahora sí llegan a 20 dB).
2. **Verificación objetiva** con el chirimbolo
   (`~/mygits/DML-Chirimbolo/build/chirimbolo-cli`): carga + params + 1 kHz
   transparente ya OK; falta barrido de nivel/respuesta y THD.
3. Documentación de publicación: `docs/ARRANQUE.md`, `docs/PUBLISH-CHECKLIST.md`
   (limpieza legal: sin referencias "dbx/902" de usuario; `docs/ref/` gitignored).
   Nota: `third_party/` está gitignoreado pero **`build.sh` clona el SDK CLAP
   1.2.9 si falta**, así que un clon limpio sí compila (verificado en el flujo
   de build).

## Comandos rápidos
- `./build.sh` → compila + mini-host (escribe `build/gui_preview.png` y
  `build/gui_default.png`, renders 400×1400 comparables al mockup). Ejecuta los
  3 probes y el mini-host; la última línea debe ser `RESULTADO: TODO OK`.
  Con `pipefail`, un probe que falla corta el build.
- `./build/probe_range` → techo de la curva, escala del RANGE, ataque/release,
  puerta de nivel (silencio y niveles) y la tabla GR vs relación HF/LF.
- `./build/probe_wav pista.wav [freq=2500] [range=5] [mode=0] [-o out.wav]` →
  sondeo de **pistas reales**: nivel, `delta` (HF − banda completa) a lo largo
  de la toma, histograma, barrido de la rodilla THR (% de tiempo reduciendo,
  GR medio/p95/% al tope), traza cada 250 ms y, con `-o`, el procesado en
  float32 para oír fuera de la DAW. No entra en `./build.sh` (necesita un WAV).
  No versionar pistas de terceros: analizarlas desde fuera del repo (`~/Documents`).
- Hook de calibración (solo depuración): `DML_THR_DB=-2.7 ./build/probe_wav …`
  o `DML_THR_DB=-2.7 reaper` — y `DML_SLOPE_X`, `DML_ENV_HIF_MS`, `DML_ENV_FBW_MS`
  (las dos constantes de detección), `DML_RECT_MS` (promedio de ciclo; 0 = sin
  promedio), `DML_RANGE_OFF` (RANGE como offset en vez de techo). Avisa por stderr;
  sin la variable usa los valores del código. No son parámetros ni controles del
  frontal. Con cualquier hook activo, `probe_range` omite los checks de magnitud
  (siguen los de estructura) y el build sigue dando `TODO OK`.
- `./tools/battery.sh voz.wav [outdir]` → batería de archivos procesados
  (matriz `THRS` × `FREQS` × `RANGES`); `BLIND=1` los baraja como `bat01…` y
  deja la clave en `INDEX.txt`. Salida fuera del git (por defecto
  `/tmp/dml-bateria`).
- `./build.sh install` → `~/.clap/DML-206xqp.clap`.
- Mockup en el navegador: `file://.../mockup/index.html`
  (Firefox flatpak falla a veces a la primera; reintentar o pegar la URL).
- Captura headless del mockup: chromium flatpak `--headless=new
  --screenshot=/tmp/x.png --window-size=470,810 ...`
- Estado reproducible del mockup: `?gr=6&mode=1&b=1&f=4000&r=3`.

## Avisos duros (lecciones de esta fase)
- **No portar/cambiar nada del plugin sin OK explícito del usuario** (hubo una
  salida de madre: se portó sin congelar y hubo que revertir; el trabajo
 descartado vivió en la rama `exploracion-gui`, que ya estaba contenida en
 `main` (su tip era 5c2a552) y se **borró** el 3-dic, local y remota, con OK
 del usuario).
- Micro-posiciones de etiquetas: guiarse por el ojo del usuario, no por medir
  la foto (la foto está torcida y con perilla de otro tamaño).
- Commits con mensajes en español sin ideogramas (colaron 2 veces caracteres
  CJK por dictado; revisar antes de commitear).
