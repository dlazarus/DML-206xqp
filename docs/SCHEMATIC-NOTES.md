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

## 7. ¿Y el THR? Lo que dice (y lo que NO puede decir) el esquema

Segunda pasada (4-dic), con los tres sitios que gobiernan el **cero del lazo**
(localizado en los planos; los PDFs del servicio no tienen capa de texto: `pdfinfo`
dice 1 página por archivo y `pdftotext` no saca nada, o sea no existe hoja de
*adjustments* que copiar).

### 7a. Dónde está el cero — EVIDENCIA (confianza alta)

El lazo suma en un nodo y **rectifica con diodos** (CR9/CR10 en el lazo del
sumador de precisión ½OA5, `R52 = 249K`). Eso pone un **cero DURO** donde la
corriente resultante del nodo cruza el 0:

| contribución al nodo | componente | peso |
|---|---|---|
| RMS aguda (HIF) | `R47 10K` (precedida del INVERTER ½OA5) | 249K/10K = 24.9× |
| RMS banda completa (FLAT) | `R53 10K` | 24.9× con signo opuesto |
| **mando RANGE** | `R50 20K` (cursor 0…+15 V) → `R49 820K` | corriente inyectada |
| **bias de fábrica** | `R48 10M` → `R51 50K`, rotulado **«GAIN OFFSET»** | corriente ínfima (10 MΩ) |
| etapa «COMPARATOR» | `½OA6` + `R59 2K` desde FLAT + `R62 787K` (+) + `R63 100K`/`R61 2.43K` desde −15 V, salida por `CR11` | ver 7c |

Es decir: **un "umbral" en dB NO es una constante de diseño del circuito**; es el
punto donde se equilibran esas corrientes.

### 7b. El valor numérico está **ajustado a mano en fábrica** — EVIDENCIA (confianza alta)

Tres trims regulan el punto de trabajo DC, y ninguno lleva valor "teórico":

1. `R51 50K` **«GAIN OFFSET»** (con `R48 10M`) sobre el nodo de control.
2. **`SYM` de cada conversor RMS**: `R41 (R68) 50K` con `R40 (R66) 4.7M` — uno por
   sección (HIF y FBW).
3. **`SYM` del propio VCA**: `R15 50K` entre +15 y −15 entrando al pin `SYM` del
   bloque `VCA` (pines `SYM / E / +V / IN / OUT / GND / −V`).

Un trim `SYM` en un conversor logarítmico dbx es la nulificación del offset (que
0 dB de señal dé 0 V de salida DC). **Conclusión honesta: el THR en dB del aparato
no se puede leer del esquema, porque por diseño es lo que el técnico deje ajustado
en cada unidad** (dos 902 distintos no tienen por qué tener el mismo umbral). Lo
que sí es fijo es el *mecanismo* (cero duro en el nodo + corrientes de bias) y que
**el RANGE mueve ese cero**.

Y falta la conversión voltios↔dB: la **ley mV/dB** de los conversores RMS y del VCA
NO está en los planos. Comprobado mirando la salida de los conversores: es un
seguidor de emisor `Q7` con `R43 (R60) 100K` a −15 V yendo «TO RMS CONTROL / VCA
SECTION» — eso da la *forma* (negativo con niveles bajos) pero no la *pendiente*.
El bloque `VCA` y el array `146221` son partes propietarias dbx (en el plano solo
cajas con números de pieza tipo «…0031»).

### 7c. La etapa «COMPARATOR» — probable detector de NIVEL de programa (confianza media)

`½OA6`: entrada por `R59 2K` **desde la rama FLAT** (no desde la diferencia),
partición `R63 100K` / `R61 2.43K` desde −15 V (⇒ V+ ≈ −15·2.43/102.4 ≈ **−0.36 V**),
realimentación **positiva** `R62 787K` (⇒ enclavamiento/histéresis) y salida por
`CR11` al nodo de control. Leo ahí un **disparador de nivel de programa** (con
histéresis) más que un umbral de la comparación eses-vs-cuerpo: la entrada es la
banda completa, y el 2K es una inyección fuerte. Si eso es lo que hace, el aparato
tiene su propio «no reduzcas si el programa está por debajo de X», que es lo que
nosotros modelamos con la **puerta de nivel** (`GATE_DB = −64 dBFS`, derivada de la
ventana −40…+24 dBu del manual, no del esquema). Encaja; no lo prueba.

### 7d. Orden de magnitud del offset del RANGE (para el hook `DML_RANGE_OFF`)

Con la piqueta del rango: con el cursor a tope, RANGE inyecta
`15 V / 820K = 18.3 µA` en el nodo; una diferencia de 1 dB entre las dos ramas
aporta `S / 10K`, siendo `S` la ley mV/dB de los conversores (no publicada aquí).
La autoridad del mando en equivalentes-dB es entonces `0.183 / S` dB: **≈18 dB si
S = 10 mV/dB, ≈9 dB si S = 20 mV/dB**. Es del mismo orden que los **20 dB** del
recorrido del frontal, lo cual es coherente con que el mando esté desplazando el
cero del lazo (lectura de *offset*). Pero como depende de `S`, **es una
comprobación de orden de magnitud, no una medida**.

### 7e. Qué hacemos con `THR_DB` en el plugin

- El esquema **no da un número**: da el mecanismo (cero duro + biases) y dice que
  ese cero **se trims en fábrica**. Nuestro `THR_DB` es el modelo de ese cero
  trimado; `−2.0 dB` viene del voto a ciegas (3-dic) con el detector simétrico viejo.
- Con los detectadores asimétricos nuevos (4-dic) el valor hay que **volver a
  medirlo/votarlo**: la métrica delta cambió (actúa el 52 % del tiempo en voz
  retocada frente al 21.7 % del Lindell). Eso no es «preferencia de oído contra
  evidencia»: es que el número no está en el papel y hay que sacarlo de medida.
- Lo que **sí** quedaría fiel al esquema es la *dependencia* del cero con el RANGE
  (hook `DML_RANGE_OFF=1`), no su valor absoluto.

## 8. Autoridad de cada mando, medida con el lazo nuevo (4-dic)

Batería ciega de THR (0 / −1 / −2 / −3 / −4, FREQ 2.5k, RANGE 4) sobre `test-s.wav`
(exceso de eses **+3.46 dB** respecto a la toma natural). Equilibrio **eses−cuerpo**
medido con `ffmpeg` (bandas 150–3k y 5–10k), desvío respecto a la natural (0 = natural):

| variante | desvío eses−cuerpo |
|---|---|
| entrada (sin procesar) | **+3.46** |
| THR 0 | +2.32 |
| THR −1 | +2.03 |
| THR −2 | +1.88 |
| THR −3 | +1.84 |
| THR −4 | +1.87 |
| toma natural (control) | **0.00** |
| RANGE 4 / 8 / 12 / 16 / 20 (THR −2) | +1.88 / +0.74 / −0.22 / −0.94 / −1.36 |

**Lectura (reportado por el oyente y confirmado por la medida):** con el lazo fiel al
esquema el **THR casi no oye** — toda la barrida 0…−4 mueve **0.48 dB** y se satura
(−3 y −4 idénticos). La razón es estructural: con **rodilla dura (SLOPE 8)** y Δ
saturando, el lazo es **binario**; el THR solo cambia *cuántas frames* se enganchan
(9.3 % → 26.7 %) porque la *profundidad* de cada una la fija el techo (RANGE): en
todas las variantes casi el 100 % de las frames enganchadas están **al tope**
(`%tope ≈ %reduc` en el INDEX). El mando con autoridad de verdad es **RANGE**
(**3.2 dB** de recorrido audible, 4 → 20).

Despiece de por qué el lazo nuevo es **más suave** que el viejo en esta toma
(`% tiempo reduciendo / GR media`, THR −2, RANGE 4, misma pista):

| configuración | % reduciendo | GR media | desvío eses−cuerpo |
|---|---|---|---|
| viejo simétrico 10 ms / 10 ms | 20.9 % | 0.77 | +1.20 |
| nuevo 25 µs / 47 ms | 17.4 % | 0.65 | +1.88 |
| **solo cambiar FBW a 10 ms** (HF sigue rápida) | **21.5 %** | **0.81** | — |
| solo cambiar HIF a 10 ms (FBW sigue 47 ms) | 13.2 % | 0.49 | — |
| promedio de ciclo 0.1 / 0.03 ms (más cuasi-picosa) | 17.4 % | 0.65 | — (sin cambio) |

O sea: **la autoridad perdida la pone la referencia de banda completa lenta (47 ms)**
— durante voz sostenida la referencia "recuerda" las partes fuertes ~50 ms y no cierra
sobre las eses flojas que vienen después. Es el comportamiento del esquema, pero hay
que tratar **`C23 = 4.7 µF` con la cautela de §5** (puede ser acoplo y no averaging):
si la lectura está mal, el aparato real cerraría más. El promedio de ciclo del
rectificador, en cambio, **no** mueve nada aquí (0.4 / 0.1 / 0.03 ms dan lo mismo),
así que no es un candidato de ajuste.

**Consecuencia para las pruebas a ciegas:** no tiene sentido votar THR con el mando
en NORM. Se vota **RANGE** (que es el que mueve 3 dB), y el THR se vota **después**,
con el RANGE ya elegido, donde el enganche/desenganche sí se oye. Con esta toma, el
equilibrio natural cae en **RANGE ≈ 11 dB** (fuera del NORM 3–5): el NORM deja
+1.88 dB de eses de más cuando el retoque es de +3.5 dB.

## 9. Hoja "Input & Filter Section" (CHK 7/18/80) — leída (4-dic, noche)

Fuente: `docs/ref/service/902 Filter section schematic.pdf` (sin capa de texto;
renderizada a 220 dpi y ampliada). **Resumen: nuestra definición de bandas es FIEL;
la falta de selectividad frente al comercial NO está en el filtro.**

### 9a. Topología real del crossover — CONFIRMA el modelo

- **Entrada**: amp diferencial (½OA1 LF353, dbx #146241) con `R1/R4 1K` + `C1/C2 100 pF`
  y `R2/R5 10K 1%`, `R3/R6 7.5K 1%`. Los 100 pF dan polos a ~1.6 MHz: es supresión de
  RF, **no hay ninguna pre-énfasis aguda** en la entrada.
- **Pasa-bajos = Sallen-Key de 2 polos con buffer unitario** (½OA1 en seguidor: pin 6 a
  la salida 7):
  - `R1 = R9A (potencia del FREQ) + R8 1.54K 1%`
  - `R2 = R7B (potencia del FREQ) + R9 1.54K 1%`
  - **`C3 = 12 nF`** del nodo intermedio a la **salida** (realimentación que fija la Q)
  - **`C4 = 6.8 nF`** del nodo del `+` a masa
  - Nota del plano: los **pots de 20K "reverse log-taper" van conjugados en el mismo
    eje** (`R9A` y `R7B`, trazados con línea discontinua) → el mando FREQUENCY mueve
    las dos ramas a la vez y mantiene la Q.
- **Q = √(C1·C2)/(2·C2) = √(12·6.8)/(2·6.8) ≈ 0.664** (ligeramente *menos* picado que
  nuestra Butterworth 0.7071 → ≈0.3 dB de diferencia cerca de FC; **despreciable**, no
  toca cambiar el `setLPF2`).
- **Comprobación de la gama 800 Hz–8 kHz** con `fc = 1/(2π·R·√(C3·C4))`, √(C3·C4)=9.03 nF:
  fc 2.5 kHz ⇒ R ≈ 7.06 K (pot ≈ 5.5 K + 1.54 K ✔); R máx ≈ 21.5 K ⇒ fc ≈ **820 Hz**;
  R mín ≈ 2.2 K ⇒ fc ≈ **8 kHz**. Cuadra con el manual ✔.
- **HP**: nota ② del plano, literal — *"The 'High-Pass Filter' is a difference amp that
  subtracts the Low-Pass signal from the flat signal, giving the equivalent of a
  high-pass output"*: **HP = FLAT − LP** con `½OA2` (`R10/R13 10K`, `R11 10K 1%` de
  realimentación, `R12 10K 1%`). Es **exactamente** nuestro split complementario
  (`hp = ap − lp`, con `ap` = señal de banda completa) ✔, y explica el "phase coherent"
  del manual (es una resta, no un filtro aparte).
- **FLAT (FBW)** sale **directamente de la salida del amp diferencial** y va "TO S2 &
  FBW RMS" → la referencia de banda completa es la señal entera de entrada ✔ (no es
  LP+HP re-sumados).

### 9b. Lo que descarta

No hay **banda estrecha, shelving ni pre-énfasis** en la ruta del detector HIF: el
aparato escucha un pasa-alto complementario de 2 polos, igual que nosotros. Así que la
selectividad que el Lindell enseña medido (−0.02 dB de cuerpo con +0.14 dB de desvío,
mientras nosotros necesitamos RANGE ≈ 11 y rompemos la voz) **no viene de la forma del
filtro**: o es una decisión de su emulación (rodilla suave, enganche 16 % vs 39-46 %),
o está en los conversores RMS (hoja aparte, §7/§5: `C23 = 4.7 µF`, el `SYM`, la red
`4.7 M`, el array QA1/QA2 146221 y el seguidor `Q7` con `R43 100K` a −15 V), que aún no
están leídos a fondo.

### 9c. Estado de las pruebas a ciegas (para mañana, con oído fresco)

- **Votada y decodificada** (`/tmp/dml-range-2`): ganó la **toma natural sin procesar**.
  RANGE 3/5 = eses aún altas y voz OK; RANGE 7 = eses casi bien pero voz "raspada";
  RANGE 9/11 = "voz rota / pista rota". Medido el porqué: 102/272/474 caídas de ≥6 dB
  en ≤10 ms (`/tmp/jump.py`, métricas en §8) frente a 31 del Lindell en NORM.
- **Pendiente de escuchar** (`/tmp/dml-tau-4`, factorial 2×2×2): HIF {25 µs, 10 ms} ×
  FBW {47 ms, 10 ms} × RANGE {5, 7}, THR −2, con la natural como control. Regenerable
  si se pierde `/tmp`:
  `BLIND=1 THRS="-2.0" FREQS="2500" RANGES="5 7" HIFS="0.025 10" FBWS="47 10" CONTROL=~/Documents/REAPER\ Media/original-s.wav ./tools/battery.sh ~/Documents/REAPER\ Media/test-s.wav /tmp/dml-tau-4`
- **Decisión de método**: con fatiga no se discriminan diferencias de 0.3–1 dB; las
  tandas se rehacen con oído fresco. Nada fijado en `src/dsp.h` a partir de la tanda
  de RANGE (el default de fábrica sigue en 4 dB).
