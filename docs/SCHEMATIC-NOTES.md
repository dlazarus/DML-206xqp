# Notas del esquema del dbx 902 — rodilla, ataque y release

Investigación (4-dic), **solo lectura**: no se ha cambiado nada en el DSP.
Fuentes: `docs/ref/service/902 VCA and RMS Control Schematic.pdf` (CHK **7/18/80**),
`902 HP & FWB RMS Schematics.pdf` (CHK **10/6/80**) y `902 Block Diagram & Power
Supply.pdf`. Dibujado a mano sobre papel milimetrado; las valores los he leído de
las imágenes renderizadas (`vca-1.png`, `rms-1.png`, `block-1.png`) a resolución
nativa y con recortes ampliados. Marco la confianza de cada punto.

## 1. Cadena de control, tal como está dibujada

```
HIF (agudo del filtro) --[INVERTER 1/2OA5, R44/R45 10K = -1]--R47 10K--.
                                                                       )--> SUMADOR/RECTIFICADOR
FLAT (banda completa)  ----------------------------------------R53 10K-'     1/2OA5 + CR9/CR10
                                                                            feedback R52 = 249K
                                                                            (R54 4.7K "PRECISION RECTIFIER")
                                                                                |
                                                            R55 24.9K --+-- R58 12.4K --+--> 1/2OA6 BUFFER
                                                                        |               |   (C18 10pF + R56 1K)
                                                                        R57 22M -> Q3   |
                                                                        (2N4251, JFET)  |
                                                            R49 820K <--'               +--> CONTROL VOLTAGE
                                                            RANGE (FP) R50 20K          OUTPUT / J1 a LEDs
                                                            (+15V a masa, cursor a R49)      |
                                                            R48 10M + R51 50K                v
                                                            "GAIN OFFSET" (trim) --------> VCA (E+)
                                                                                      (SYM R15 50K; IN via
                                                                                       C5 1uF + R14 11.5K)
```

Notas del propio plano: **diodos dbx #1400-31**, **op-amps LF353**.

## 2. Lo que CONFIRMA nuestro modelo (confianza alta)

1. **Ganancia del lazo 24.9×**: sumador con `R52 = 249K` sobre entradas de `10K`
   (R47 y R53) ✓ es exactamente la ganancia que usamos para justificar `SLOPE`.
2. **Rodilla sin suavizado**: entre la salida del rectificador de precisión (CR10)
   y el nodo de tensión de control del VCA **no hay ningún condensador de tiempo**.
   Lo que hay: `R55 24.9K`, `R58 12.4K`, `R57 22M` con `Q3` (JFET 2N4251, red de
   sujeción/limitación) y **`C18 = 10 pF` en serie con `R56 1K`** en el lazo del
   buffer → un polo a ~16 MHz, es **compensación de estabilidad**, no suavizado.
   ⇒ **No hay evidencia de suavizado entre comparadora y VCA**: nuestra rodilla
   dura no está contradicha por el esquema.
3. **Release**: en esta hoja **no hay ninguna red externa de release**. El dato del
   manual de **925 dB/s** es característica del propio VCA (los dbx son lineales en
   dB). ⇒ `RELEASE_DBPS = 925` sigue bien; no hay que buscarle un RC.
4. **Diagrama de bloques**: `HP RMS SECTION` y `FBW RMS SECTION` → `RMS CONTROL &
   VCA SECTION` → `OUTPUT SECTION`. **No existe bloque de ataque/release**: el
   tiempo vive dentro de los detectores RMS y de la ley del VCA.

## 3. Lo que NO tenemos (y es la pista gorda) — detectadores ASIMÉTRICOS

En la hoja "HP & FBW RMS Sections", los dos detectadores RMS son **casi idénticos
salvo un condensador** (la nota del plano: valores sin paréntesis = sección HIF;
entre paréntesis = sección FBW):

| sección | C deintegrador | R serie | τ ≈ |
|---|---|---|---|
| **HIF (agudo)** | `C13 = 2.2–3.2 nF` | `R33 = 10K 1%` | **~25–30 µs** (casi instantáneo) |
| **FBW (banda completa)** | `C23 = 4.7 µF` | `R73 = 10K 1%` | **~47 ms** (lento) |

El trozo de circuito es C en serie con R entrando a un virtual-ground de un LF353
con `C14 (C22) = 22 pF` de realimentación: la transferencia resultante es un
paso-bajo de un polo con **τ = R·C** (ganancia en DC = C_filtro/C_fb). Confianza
media-alta en la lectura de los valores; media en que ese sea exactamente el
elemento de averaging (podría ser acoplo de entrada del lazo log).

**Consecuencia:** el aparato compara **una envolvente AGUDA muy rápida contra una
referencia de banda completa muy lenta**. Nuestro modelo usa la **misma** constante
(`ENV_TC = 10 ms`) para las dos bandas (`dsp.h`, marcado `CALIB`). Eso explica
exactamente lo medido el 4-dic contra el Lindell:

| | ataque medido | liberación a 1 dB |
|---|---|---|
| Lindell 902 | 0.6–1.3 ms | 30.5 ms |
| DML-206xqp | 1.3–3.9 ms | 46.5 ms |

y encaja con el manual ("ataque program-dependent 2 ms / 600 µs"): si la envolvente
que dispara es casi instantánea, el ataque lo manda solo la ley del VCA (que es
proporcional al sobrepaso → program-dependent, como dice el manual).

Curiosidad que apunta en la misma dirección: nuestra liberación medida (46.5 ms)
coincide con el τ del detectador FBW del aparato (~47 ms). Hoy nuestra combinación de 10 ms + 925 dB/s
imitan la recuperación lenta del aparato **por accidente**, no por diseño.

## 4. RANGE: el esquema sugiere INYECCIÓN DE OFFSET, no tope (confianza media)

`RANGE (FP)` es `R50 = 20K` conectado **entre +15 V y masa**, con el **cursor
mandando a `R49 = 820K`**, que vierte en el **nodo de tensión de control** (el
mismo nodo de `R55`/`R58`, con un trim `R48 10M` + `R51 50K` rotulado **"GAIN
OFFSET"**). Es decir: **RANGE inyecta una corriente continua (un offset) en la
tensión de control del VCA**, no limita la demanda.

Como el VCA es lineal en dB, un offset en ese nodo = **desplazar entera la curva
de reducción**, no recortarla. Eso casa con lo medido en el Lindell:

- con RANGE al máximo, **11 dB de reducción con delta de entrada −12 dB** (material
  sin ningún exceso de agudo), y 0.4–1.2 dB de reducción sobre un tono grave puro;
- con RANGE en NORM (6 dB), 0.14 dB en ese mismo material.

Nuestra implementación (`GR = min(demanda, RANGE)`) **no puede** hacer eso: por
debajo del umbral sale a cero con cualquier RANGE. Las dos semánticas dan "más
de-essing al subir el mando", pero con reparto distinto:

| | nuestro (tope) | esquema (offset) |
|---|---|---|
| subir RANGE | solo aplana el techo; no cambia **cuándo** actúa | desplaza la curva: actúa **antes y más a menudo** |
| techo de 20 dB | lo pone el mando | lo pone el propio VCA (spec del aparato) |
| material sin eses | 0.00 dB (transparente) | algo de reducción (el comercial lo muestra) |

Era una **decisión de diseño pendiente**, no un bug. **Resuelta en el apartado 6**
(el valor de fábrica se quedó en TECHO, con las razones y las medidas de las dos
lecturas; la de offset queda viva con `DML_RANGE_OFF=1`).

## 5. Lo que NO he conseguido aclarar (honestidad sobre el escaneo)

- **Función exacta de la etapa rotulada "COMPARATOR" (1/2OA6)**: entra `R59 2K`
  desde la rama FLAT, realimentación **positiva** `R62 787K`, partición `R63 100K` /
  `R61 2.43K` desde −15 V, y salida con `CR11` hacia el nodo de control. Parece una
  etapa de umbral/limitación con histéresis, pero del escaneo no saco su ley.
- **Peso real del offset de RANGE** en dB: haría falta la ley mV/dB del VCA y del
  conversor RMS (están en otras hojas / datasheet dbx) para cuantificarlo.
- Valor exacto de `C13` (2.2 vs 3.2 nF) y si `C23` es averaging o acoplo del lazo.
- La hoja del filtro (crossover) no la he mirado a fondo: queda pendiente para
  verificar los 2 polos/12 dB/oct y la coherencia de fase del split que usamos.

## 6. LO APLICADO (4-dic tarde) — tras la orden del usuario: «manda el esquema»

**Aplicado: la asimetría de los detectadores.** En `src/dsp.h` hay ahora DOS
constantes de tiempo, una por rama (`ENV_HIF_S = 25 µs`, `ENV_FBW_S = 47 ms`,
citadas en el código), en vez del `ENV_TC = 10 ms` único para las dos. Detrás,
una etapa que en el aparato es el propio rectificador de precisión: **promedia un
periodo de FREQ** (0.4 ms con 2.5 kHz) para dar la lectura RMS y **después** actúa
el filtro del lazo. Sin esa etapa, un τ de 25 µs es más corto que un periodo de la
banda y deja ~14 dB de rizado a 2×F: medido, falsos disparos del 3.7 % sobre
material sin eses. Con la etapa en cascada el rizado desaparece y el ataque sigue
siendo rápido. Hooks de depuración: `DML_ENV_HIF_MS`, `DML_ENV_FBW_MS`,
`DML_RECT_MS` (0 = sin promedio de ciclo, modo histórico).

Medido después (`test/probe_range`, todo `OK`; el detalle en `docs/COMPARE-902.md`):
ataque al 63 % en **0.7 ms** (antes 4 ms) y con ráfaga de ese **1.33 ms** — dentro
del manual (2 ms ligero / 600 µs profundo) y del comercial medido (0.6–1.3 ms). La
referencia de banda completa tarda **70 ms** en leer un salto de +12 dB (era
casi instantánea): el lazo ahora es program-dependent como el del aparato.

**No aplicado como valor de fábrica: RANGE como offset puro.** La lectura literal
del dibujo (offset antes de rectificar) está implementada y accesible con
`DML_RANGE_OFF=1`, pero el valor de fábrica se quedó en **techo**, y no por
preferencia del oído, sino porque la evidencia escrita va por ahí:

- El manual describe RANGE como **«atenuación máxima 0…20 dB»** (`docs/RESEARCH.md`,
  apartado RANGE) y el frontal etiqueta el mando **en dB** con la columna de LEDs
  en dB: si RANGE fuese un offset, la cifra del mando no sería el máximo que
  enseña el medidor.
- En el propio esquema el techo también tiene dónde ponerse: la red **R57 22M +
  Q3 (JFET 2N4251)** sobre el nodo de control es una piqueta de limitación, y el
  mando vierte en ese nodo. Del escaneo no sale cuál de las dos funciones hace.
- Medido (`probe_wav` sobre `ese-musical`, FREQ 2.5k, RANGE 4 = NORM): con la
  lectura de offset **el 18.9 % de los frames se clava en los 20 dB** (el pico del
  medidor con el mando en NORM), mientras que con la de techo el pico es 4.00 dB.
  Eso contradice la etiqueta del frontal y el aviso del manual contra el
  «tragado» en la zona NORM.

**Efecto secundario conocido y documentado:** con el detector agudo rápido, la
GR ya reacciona a las **variaciones de timbre** (no solo a las eses): en
`lf-tone` (cuerpo sin eses) actúa el 18.3 % del tiempo pero solo 0.39 dB de media
(máximo 0.51 dB); el Lindell mide 0.0 % ahí. Y en la voz natural limpia ahora
actúa menos (13.9 % / 0.52 dB de media, antes 19.9 % / 0.92 dB con THR −2 y
RANGE 5). **Consecuencia:** `THR_DB = -2.0` fue calibrado a oído con el detector
simétrico viejo; con el nuevo hay que volver a votarlo (siguiente paso).

## 6-bis. Opciones que se barajaron (histórico, ya no están sobre la mesa)

1. **Detectador asimétrico** (fiel al esquema): envolvente HF rápida + envolvente
   de banda completa lenta. **→ HECHO (4-dic), ver apartado 6.** Redefine la
   métrica delta → hay que recalibrar `THR` (voto a oído otra vez).
2. **RANGE como offset** en lugar de tope: más literal al esquema y al
   comportamiento del comercial, pero cambiaría lo que el oído ya aprobó (hoy actúa
   menos). Se podría implementar como `GR = clamp((delta − THR)·SLOPE + OFFSET(RANGE), 0, 20)`.
3. **No tocar nada** y documentar las dos desviaciones como conocidas (nuestra
   rodilla/umbral son más duros y nuestro ataque más lento que el aparato y que el
   comercial; en voz real los dos empataban a ±0.3 dB del equilibrio natural).

Antes de tocar nada de esto: decidir con el usuario, y si se hace el punto 1,
hacerlo **con hook de depuración** (como `DML_THR_DB`) para poder medir y votar
antes de fijar valores.
