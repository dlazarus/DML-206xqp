# PLAN / ESTADO — DML-206xqp (clone dbx 902, CLAP)

> Al reanudar: leer esto + `docs/ARRANQUE.md` si existe. Verdad de campo =
> `./build.sh` (debe acabar en `RESULTADO: TODO OK`) y REAPER con
> `~/.clap/dml206xqp.clap` (`./build.sh install`).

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
- Constants CALIBRABLES: `THR=-4.0`, `SLOPE=1.6` (y afinar zona NORM a oído).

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

## Siguiente sesión (plan)
1. **Calibración a oreja en REAPER** con grabaciones vocales reales con
   sibilancia (el usuario aún no tiene buenas señales: conseguirlas primero):
   - Barrer RANGE/FREQ a oído; ajustar THR/SLOPE en `src/dsp.h`.
   - Comprobar: NORM natural, HF ONLY no oscurece graves, attack rápido sin
     pomadez, release 925 dB/s creíble, LEDs coherentes con la GR real.
2. **Verificación objetiva** con el chirimbolo
   (`~/mygits/dml-chirimbolo/build/chirimbolo-cli`): respuesta en frecuencia,
   THD, comportamiento del VCA en dB.
3. `test/probe_response.cpp` y `test/probe_clicks.cpp` como apoyo (ya existen).
4. Documentación de publicación: `docs/ARRANQUE.md`, `docs/PUBLISH-CHECKLIST.md`
   (limpieza legal: sin referencias "dbx/902" de usuario; `docs/ref/` gitignored).

## Comandos rápidos
- `./build.sh` → compila + mini-host (escribe `build/gui_preview.png` y
  `build/gui_default.png`, renders 400×1400 comparables al mockup).
- `./build.sh install` → `~/.clap/dml206xqp.clap`.
- Mockup en el navegador: `file://.../mockup/index.html`
  (Firefox flatpak falla a veces a la primera; reintentar o pegar la URL).
- Captura headless del mockup: chromium flatpak `--headless=new
  --screenshot=/tmp/x.png --window-size=470,810 ...`
- Estado reproducible del mockup: `?gr=6&mode=1&b=1&f=4000&r=3`.

## Avisos duros (lecciones de esta fase)
- **No portar/cambiar nada del plugin sin OK explícito del usuario** (hubo una
  salida de madre: se portó sin congelar y hubo que revertir; el trabajo
 descartado quedó en la rama `exploracion-gui`, ya obsoleta — se puede borrar).
- Micro-posiciones de etiquetas: guiarse por el ojo del usuario, no por medir
  la foto (la foto está torcida y con perilla de otro tamaño).
- Commits con mensajes en español sin ideogramas (colaron 2 veces caracteres
  CJK por dictado; revisar antes de commitear).
