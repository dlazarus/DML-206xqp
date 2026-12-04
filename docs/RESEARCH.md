# RESEARCH — DML-206xqp (de-esser)

Investigación sobre el de-esser clásico en el que nos inspiramos (módulo de
1/2 U de rakrack de los años 90). Este documento es **resumen propio**: las
fuentes y fotos de terceros viven en `docs/ref/` (fuera de git por
`.gitignore`).

## Fuente principal: manual de operación oficial (Harman/dbx, doc. 18-2015-B, 1996)

Obtenido de `adn.harmanpro.com` (en `docs/ref/902 Owners Manual.pdf`). Datos
textuales del manual y su interpretación para el port:

### Principio de funcionamiento ("Log-Domain Processing")

- El aparato **compara en dB** el nivel de la porción aguda contra el nivel de
  banda completa de la señal. "When the high frequency level is excessive
  relative to the full bandwidth level, the 902 will de-ess."
- Al trabajar en dB respecto de la propia señal, **no hay umbral que ajustar**:
  "allowing de-essing of signals which change in level by as much as **60 dB**".
- **Ventana de nivel documentada** (SPECIFICATIONS, p. 5): "De-Essing Range:
  Operates uniformly over input range of **−40 dBu to +24 dBu** without
  requiring adjustment", con "Maximum Input Level: **+24 dBu**". O sea: la
  independencia de nivel del aparato está documentada sobre una ventana de
  **64 dB** (los "60 dB" del texto es la misma ventana redondeada).
  Otros datos de nivel del mismo bloque: Equivalent Input Noise **−90 dBu**
  (20 Hz–20 kHz, no ponderado) y Dynamic Range **115 dB**.
  → En el plugin, con 0 dBFS anclado al techo analógico (+24 dBu), el borde
  inferior −40 dBu son **−64 dBFS**: ahí está la **puerta de nivel** del DSP
  (`GATE_DB = -64`, con rampa de 6 dB). El "60 dB" del manual daría −60 dBFS,
  4 dB más arriba; es inaudible y no cambia el comportamiento.
- Detección **RMS** (detectores de nivel RMS patentados): "sense level on the
  same basis as the human ear".

### Crossover / filtro

- Filtro de separación HF/total: **2 polos, Butterworth ("maximally flat"),
  12 dB/octave, "phase coherent"**, ajustable **800 Hz…8 kHz** con el mando
  FREQUENCY.
- Para voz: mando en la posición de las 12 en punto ≈ **2.5 kHz**.

### Modos

- **NORMAL** (banda ancha): la reducción afecta a **todo el ancho de banda**
  (un VCA sobre la señal completa). Es el modo de uso con voz.
- **HF ONLY**: la reducción afecta **solo a las altas frecuencias** (por
  encima del crossover). El manual lo orienta a "de-edging" y "de-clicking"
  de material instrumental (p. ej. púa de guitarra).

### RANGE

- Atenuación máxima **0…20 dB**. En voz, dejar el mando en la **región NORMAL**
  (zona inferior del recorrido, arco blanco del frontal). Pasarla "traga"
  excesivamente las sibilancias ("swallowed").
- El aparato es efectivamente inaudible en de-essing normal: la reducción
  correcta hace que las eses suenen *normales*, no apagadas.

### Tiempo (spec del manual, página 5)

- **Ataque program-dependent**: 2 ms para 10 dB sobre umbral, 600 µs para
  20 dB sobre umbral (para alcanzar 63 % de la reducción).
- **Liberación (Release): 925 dB/s.**
- VCA dbx: ganancia lineal en dB, **−100…+40 dB con 1 % de precisión**;
  CV de control 50 mV/dB (referencia: el control de ganancia es lineal en log).

### Frontal

- Columna LED de ganancia de reducción: **1, 2, 3, 4, 6, 8, 10, 12, 15, 20 dB**
  ("expanded scale metering").
- Luz **IN** (señal procesada en línea) y luz **HF ONLY**.
- Interruptor **IN/OUT** (bypass duro, cablea la entrada directo a la salida;
  "introduces no noise into the signal path when it is switched").

### Resto de specs (contexto)

- Respuesta 20 Hz–20 kHz (+0/−3 dB); distorsión típica 0.008 % @ 1 kHz;
  rango dinámico 115 dB; ganancia unity; entrada 20 kΩ balanceada.

## Interpretación de diseño para el port

1. **Split coherente**: LP = Butterworth 2º orden en fc; la rama HF se toma
   como `HP = todo-paso2(fc) − LP` (suma LP+HP = todo-pasos ⇒ "phase coherent",
   sin sumas en contrafase al re-mezclar en HF ONLY).
2. **Detectores tipo RMS en dominio log**: media de un polo de la energía de
   la banda (HF sobre suma mono de la rama HP; total sobre la suma mono),
   convertida a dB; constante ~10 ms (a calibrar: el detector RMS de dbx
   promedia como el oído; el ataque rápido lo pone el suavizado de GR, no el
   detector).
3. **Relación** Δ = (HF_dB − Full_dB). Con voz normal Δ ≈ −15 dB; con
   sibilancia Δ ≈ 0. Reducción objetivo: `GR = clamp((Δ − THR)·SLOPE, 0, RANGE)`
   con THR/SLOPE calibrables (estado actual: **THR=−2.0 dB, SLOPE=8**).

   **LOS DOS DETECTADORES TIENEN CONSTANTES DISTINTAS (4-dic, del esquema de
   servicio — `docs/SCHEMATIC-NOTES.md` §3):** la envolvente **aguda** va con
   τ ≈ **25 µs** (`ENV_HIF_S`, R33 10K × C13 ≈ 2.5 nF: casi en tiempo real,
   cuasi-picosa) y la de **banda completa** con τ ≈ **47 ms** (`ENV_FBW_S`,
   R73 10K × C23 4.7 µF: referencia de programa lenta). Antes había un único
   `ENV_TC = 10 ms` para las dos, y por eso el ataque medido era lento
   (3.9–6.1 ms). Delante del filtro del lazo va el **promedio de ciclo del
   rectificador** (1 periodo de FREQ ≈ 0.4 ms con 2.5 kHz): sin él, un τ de
   25 µs no abarca ni un periodo de la banda y deja ~14 dB de rizado a 2×F
   (falsos disparos). Consecuencia: Δ ahora refleja **variaciones de timbre**
   además de eses → actúa más veces y cierre menos; `THR` se votó con el
   detector viejo y **pendiente de re-votar**.

   **RANGE = TECHO, no offset** (decisión 4-dic): el manual lo describe como
   «atenuación máxima 0…20 dB» y el frontal etiqueta el mando en dB con los LEDs
   en dB. En el esquema el RANGE vierte en el nodo de control (R50 20K + R49 820K),
   que admite la lectura de *offset* antes de rectificar —implementada y medible
   con `DML_RANGE_OFF=1`—, pero esa lectura **clava el medidor en 20 dB con el
   mando en NORM** (18.9 % de los frames en `ese-musical`), contra el aviso del
   manual contra el «tragado» en la zona NORM. La red R57 22M + Q3 (JFET) sobre el
   nodo es, en cambio, una piqueta de limitación: el techo también tiene dónde
   ponerse. Ver `docs/SCHEMATIC-NOTES.md` §4 y §6.
   THR pasó de −4 a **−2.0** por el primer voto a oído (batería a ciegas de 16
   variantes sobre una voz natural con RANGE en el NORM; ver `docs/PLAN.md`):
   con −4 a FREQ 2.5 kHz el aparato reducía el 35.7 % del tiempo y el oyente
   oyó "cuerpo de la voz raspado"; con −2.0 (19.9 % del tiempo, GR medio
   0.92 dB) fue la mejor valorada en la frecuencia de fábrica. El voto también
   confirmó el manual: con RANGE 12 (fuera del NORM) las eses se «tragan» y el
   cuerpo va a vaivenes.

   **RANGE de fábrica: 5.0 → 4.0 dB, y el centro del arco NORM pasa a ser
   4 dB.** Como el frontal está congelado pero las marcas 2ª–4ª **no llevan
   cifra impresa** (en la placa solo están impresos 0 dB, 10 y 20 dB), lo que se
   reescalar fue **la curva mando→dB**, no la placa: las 7 marcas pasan de
   0/2.5/5/7.5/10/15/20 a **0/2/4/6/10/15/20**. El arco NORM (grabado de −75° a
   −25°, media marca a cada lado de la 3ª marca) queda así en **3.0–5.0 dB,
   centrado en 4.0 dB**, y el valor de fábrica coincide con la 3ª marca: el mando
   arranca en el centro del NORM, como manda el manual. Check en `host.cpp`
   («el centro del arco NORM coincide con el valor de fábrica»).
   Segunda tanda ciega: sobre una toma con +3 dB de brillo (exceso medido
   +1.44/+2.16 dB), RANGE 2 y 3.5 pasaron por «ok», RANGE 5 por «eses un pelín
   apagadas» y 6.5/8 por «demasiado apagadas», **aunque la relación
   eses/cuerpo media el blanco justo en RANGE 5**. Lectura: esa métrica cuenta el
   brillo propio de la ese como exceso, pero ese brillo es lo que hace que una
   ese suene a ese. Con THR −2 el aparato, cuando actúa, se clava en el techo
   (17–21 % de las frames al tope con cualquier RANGE), así que RANGE no modula
   cuánto se cierra sobre cada ese: **fija cuánto se aplasta la peor**. De ~5 dB
   para arriba la peor ese pierde su carácter. Caso grave = el operador sube el
   mando. Y ojo con la métrica de bandas: para «suena natural» vale como guía de
   cuánto *sobra* HF, no como objetivo de ajuste fino.
   **Δ está acotado**: la banda HF es subconjunto de la banda completa, así que
   Δ no sube de ~0 dB (medido: **+1.9 dB** de techo, la joroba del split
   complementario hacia 2×FC). Por eso la **pendiente tiene que ser dura**: con
   SLOPE=1.6 el techo de la curva era (1.9−THR)·SLOPE ≈ **9.4 dB** y RANGE
   dejaba de mandar por encima de ~9 dB (bug oído por el usuario, corregido).
   El análogo justifica SLOPE alto: la diferencia (HP−FBW) se suma con ganancia
   **249K/10K = 24.9×** y entra a la comparadora (gain ~39) → rodilla durísima,
   el VCA se satura con ~1 dB de Δ.
4. **Suavizado asimétrico de GR**: ataque 2 ms→600 µs, release 925 dB/s lineal
   en dB (como el VCA real). El «2 ms con 10 dB sobre umbral / 600 µs con 20 dB»
   del manual está medido sobre el error **ya amplificado** (×24.9 en el sumador),
   o sea **menos de 1 dB de Δ**: leerlo como Δ puro hacía la cota inalcanzable y
   el ataque se quedaba siempre en 2 ms. En el modelo se reesala a la **demanda de
   reducción** (`excess·SLOPE`, antes del tope de RANGE): 10 dB pedidos → ~1.3 ms,
   ≥20 dB → 600 µs. Medido en `probe_range` **tras los dos tau del esquema**:
   63 % en **0.7 ms** (dos tonos) y **1.33 ms** con ráfaga súbita de ese —antes
   4 ms, lo dominaba el detector de 10 ms—, y release total ~20.7 ms ≈ 20 dB /
   925 dB/s ✓. En `hf-step` contra el Lindell: subida al 90 % **1.5 ms** (NORM) y
   **1.2 ms** (máximo), y con el mando al máximo **822 dB/s** de liberación, el
   925 dB/s del manual casi clavado (`docs/COMPARE-902.md` §6).
5. **Aplicación**: NORMAL → ganancia (lineal en dB) sobre toda la señal;
   HF ONLY → ganancia solo sobre la rama HP y suma con la LP intacta.

## Hook de calibración (solo depuración, no es control)

`DML_THR_DB` y `DML_SLOPE_X` (variables de entorno, leídas al crearse el DSP)
dejan **barrer la rodilla de la comparación sin recompilar**, para calibrar a
oído en la DAW o en los sondeos:

```bash
DML_THR_DB=-2.7 reaper        # REAPER con la rodilla en -2.7 dB
DML_THR_DB=-2.7 ./build/probe_wav voz.wav 2500 5   # y la misma medida offline
```

Reglas del hook (para que no se convierta en un "extra" del port):
- **No** es parámetro CLAP ni aparece en la GUI: el aparato no tiene umbral
  ajustable ("the 902 does not even have a threshold control").
- Locale-independiente (`from_chars`; acepta punto o coma). Valor inválido o
  fuera de rango (THR −20…+6, SLOPE 0.25…60) → se ignora y avisa por stderr.
- Avisa por stderr una sola vez (`CALIBRACION por entorno …`) para que se vea
  en la consola de la DAW y no haya dudas de con qué se está sonando.

`tools/battery.sh` genera con él una **batería de archivos procesados** para
elegir a oído (matriz `THRS` × `FREQS` × `RANGES`, con `BLIND=1` los baraja y
los llama `bat01…`, dejando la clave en `INDEX.txt`; con `DRY=1` se cuela la
toma **seca** como control ciego, generada por el mismo camino con RANGE 0 —
sale bit a bit igual a la entrada y en el mismo formato, así que no se delata;
con `CONTROL=otro.wav` el control ciego es **otro fichero**, pasado a float32
por ffmpeg —audio bit a bit el original, verificado con MD5—).
Salida fuera del git.

**Nota metodológica (aprendida a golpes).** Meter una toma natural contra su
propia versión procesada **no vale como prueba**: la que tiene más eses gana por
definición. El control ciego tiene que ser el **objetivo** (la voz natural) y el
material de entrada, el **problema** (la misma toma con las eses subidas).
Así se pregunta de verdad si el aparato *devuelve* la voz a su estado natural:

```bash
# RANGE a prueba, con la voz natural como control ciego metido en el barajado
BLIND=1 CONTROL=~/Documents/REAPER\ Media/original-s.wav \
  THRS="-2.0" FREQS="2500" RANGES="3 4 5 6 8" \
  ./tools/battery.sh ~/Documents/REAPER\ Media/test-s.wav \
  ~/Documents/REAPER\ Media/dml-esser-natural
```

## Extras del aparato NO portados (decisión: sin extras)

- CV in/out (50 mV/dB), bypass trasero con re-cableo balanceado, entradas de
  rakrack (F900A/FS900). El bypass del plugin es electrónico con rampa (el
  del aparato es un conmutador hard-wired que además reconfigura la masa de
  salida).

## Fuentes (enlaces; no incrustar material ajeno en git)

- Manual de operación oficial (PDF, Harman ADN):
  `https://adn.harmanpro.com/product_documents/documents/502_1323992524/902%20Owners%20Manual_original.pdf`
- Página de soporte del producto (descargas, firmware nada): `dbxpro.com` → producto 502.
- Hilos de groupdiy sobre la circuitería y clones (detector RMS dbx, adaptaciones
  con THAT43xx): threads "dbx902 anyone know much about the dbx rms module" (2008),
  "xs902 de-esser first prototype" (2009) y "dbx 902 de-esser" (2018).
- Artículo "View from the bench: de-esser" (Andy Szikla, Audio Technology, 2018):
  contexto de cómo funciona un de-esser con refinamientos modernos.
- Catálogo dbx 900 series (1983, Preservation Sound): contexto de la familia.

## Fotos de referencia (SOLO disco, `docs/ref/`, nunca en git)

- `dbx-902-de-esser-900-series-module-4-1.jpg` (foto del aparato, RetroSonic).
- `productimage-...webp` (captura del plugin comercial Lindell 902: el panel
  izquierdo replica el frontal del aparato; sus paneles centrales/derechos son
  extras modernos que NO portamos).

## Pendiente de investigar (fases siguientes)

- Detalles del detector RMS dbx (constantes de promediado) vía groupdiy/Esquemáticas si aparecen.
- Curva real NORM del RANGE (¿pendiente y "zona" exactas?): se ajustará a oído con señales reales.
- ¿El 902 añade realce al re-mezclar en HF ONLY? El manual no lo dice: asumir no.
