# DML-206xqp

> [!WARNING]
> **Fase muy temprana: esto aún no se parece demasiado a la unidad real.**
> Es un primer boceto funcional —la arquitectura y los controles están, y
> suena "a algo"—, pero la calibración a oído contra el aparato de referencia
> no ha hecho más que empezar: el carácter, la respuesta al sibilante real y
> la forma de la reducción todavía no son los del de-esser original. Tómatelo
> como un punto de partida experimental, no como una emulación usable en
> mezcla. Si te interesa el seguimiento, mira `docs/PLAN.md` y los hits de
> `docs/COMPARE-902.md` (ahí está el camino hacia la unidad real).

<table><tr>
<td width="62%" valign="top">

**DML-206xqp** es un plugin de audio en formato **[CLAP](https://clap.audio)** para
**Linux (x86-64)**: un **de-esser** inspirado en el clásico módulo de-esser de rack de
los 90 del que toma su arquitectura (procesado en dominio log, comparación del nivel
agudo contra el de banda completa en dB, **sin control de umbral**).

No está afiliado, autorizado ni respaldado por ningún fabricante; las marcas citadas
en `docs/` pertenecen a sus propietarios.

</td>
<td width="38%" valign="top" align="center">

<img src="screenshot.png" alt="Frontal de DML-206xqp (render del propio plugin)" width="200">

</td>
</tr></table>

## Controles (los del aparato original, sin extras)

- **FREQUENCY** — 800 Hz…8 kHz: punto de división entre la parte "aguda" y el
  resto, para la comparación del detector. 2 polos, 12 dB/oct, coherente en fase.
- **RANGE** — 0…20 dB de atenuación máxima; la zona NORM (arco blanco) es la
  región de uso normal con voz: **3…5 dB**, con el centro (3ª marca) en **4 dB**,
  que es donde arranca el mando de fábrica. El mando no es lineal (marcas
  0 / 2 / 4 / 6 / 10 / 15 / 20 dB); solo la 1ª, la 5ª y la 7ª llevan cifra
  impresa en el frontal.
- **MODE** — NORMAL (reducción de banda ancha) / HF ONLY (solo la banda aguda;
  los graves no se oscurecen).
- Columna de LEDs **GAIN REDUCTION** (1…20 dB), luz **IN**, luz **HF ONLY**.

## Compilar

Dependencias (Arch): `cmake gcc cairo libx11 pkg-config`
(Debian/Ubuntu: `build-essential cmake libcairo2-dev libx11-dev pkg-config`).

```bash
./build.sh           # build/DML-206xqp.clap + mini-host de pruebas
./build.sh install   # además copia a ~/.clap/
```

El mini-host (`build/clap_host_test`) ejecuta la batería de checks (params,
GR, HF ONLY, bypass, estado, render de GUI a PNG) y debe terminar con
`RESULTADO: TODO OK`.

Para **calibrar la rodilla a oído** sin recompilar existen hooks de
depuración (nada que ver con el frontal, que no tiene umbral):
`DML_THR_DB=-2.7 reaper` cambia el umbral de la comparación en esa sesión;
`DML_ENV_HIF_MS` / `DML_ENV_FBW_MS` cambian las constantes de los dos detectadores
(agudo / banda completa), `DML_RECT_MS` la del promedio de ciclo del rectificador
(0 = sin promedio) y `DML_RANGE_OFF` lee el RANGE como offset en lugar de techo.
Valores de fábrica y por qué, en `docs/SCHEMATIC-NOTES.md`. Y
`./docs/COMPARE-902.md` describe el protocolo para **comparar nuestro DSP con el
de otro de-esser** (señales de prueba deterministas con `./tools/sig902.py` y
medición por fuera con `./tools/versus.py`: cuánto actúa, curva delta→GR,
ataque/liberación), más el *baseline* nuestro.

`./tools/natural.sh voz-natural.wav voz-con-eses.wav ["2 5 8"]` dice qué RANGE
devuelve una pista con eses de más al **equilibrio eses/cuerpo** de la natural
(mide bandas 150–3k / 5–10k / 10–20k con `ffmpeg`): el criterio objetivo de
"suena natural".

`./tools/battery.sh voz.wav [outdir]` genera una batería de archivos ya
procesados (matriz `THRS` × `FREQS` × `RANGES`; con `BLIND=1` salen barajados
como `bat01…` y la clave queda en `INDEX.txt`; con `DRY=1` se cuela además la
toma **seca** como control ciego). Detalle en `docs/RESEARCH.md`.

`test/probe_wav` analiza una pista real (una voz de verdad) con el detector del
plugin: `delta` a lo largo de la toma, histograma y barrido de la rodilla; es la
herramienta de la fase de calibración.
`test/probe_range` verifica que la reducción recorre todo el 0…20 dB siguiendo
al mando RANGE, su techo, los transitorios (ataque/release) y la puerta de nivel;
`test/probe_response` imprime tablas de reducción de ganancia;
`test/probe_clicks` verifica que conmutar modo/bypass/frecuencia no produce
clics.

## Estructura

- `src/dsp.h` — el DSP del de-esser (split Butterworth 2º + todo-paso
  complementario, **dos detectadores RMS con constantes distintas: aguda ~25 µs y
  banda completa ~47 ms, las dos secciones del esquema de servicio**, con el
  promedio de ciclo del rectificador delante**, VCA lineal en dB, y puerta de nivel
  a −64 dBFS: por debajo de ese nivel de banda completa no hay reducción, como
  en el aparato — no es un umbral de de-essing, que aquí no existe).
- `src/gui.cpp` — interfaz X11/Cairo (vectorial; la placa estática se
  exportará del mockup HTML — ver `docs/GUI-METHOD.md`).
- `src/plugin.cpp` — la «glue» CLAP (params, state, gui, audio-ports).
- `test/` — mini-host y probes.
- `docs/` — investigación, método GUI y plan.

Las referencias de terceros (fotos, manuales) viven en `docs/ref/`, que está
en `.gitignore`: el historial de git está limpio desde el primer día.

## Licencia y marcas

- Código: **GPL-3.0** (ver `LICENSE`).
- **DML-206xqp es un proyecto independiente, educativo y no comercial.** Está
  *inspirado* en el de-esser de rack de los 90 que emula; no está afiliado,
  autorizado ni respaldado por ningún fabricante. Los nombres de producto de
  terceros citados en `docs/` son marcas de sus respectivos propietarios.
