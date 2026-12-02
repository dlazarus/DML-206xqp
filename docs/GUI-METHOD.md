# GUI-METHOD — del mockup HTML al plugin real (método híbrido)

Receta de trabajo de interfaz acordada para DML-206xqp y reutilizable en
futuros plugins DML. Consta de 4 pasos y se valida por comparación de
capturas.

## 1. Maqueta en `mockup/index.html` (CSS puro, un archivo)

- Un solo HTML autocontenido (sin fuentes ni imágenes externas: si se quiere
  una tipografía concreta, se busca equivalente del sistema o se vectoriza).
- El panel se dibuja con `div`s absolutos en proporción real (aquí ~1:3,53) y
  **todo valor de diseño vive en variables CSS** (`:root { --panel: …;
  --led-on: …; }`): colores, radios, grosores, sombras, posiciones en %.
- Los widgets tienen dos capas de estado conmutables por clase (`.led.on`,
  `.knob[data-angle]`) para ver el frontal "vivo" en el navegador y ajustar
  brillos/sombras con lógica real (p. ej. la escalera de LEDs sigue un slider
  de GR de prueba).
- Se itera en el navegador hasta dejar el frontal convincente. Esa captura
  congelada es la **especificación**: cualquier duda posterior se responde
  volviendo al mockup, no de memoria.

## 2. Export del fondo estático (placa)

- El mockup separa: *placa* (chapa, tornillos, serigrafías fijas, rótulos) y
  *widgets dinámicos* (knobs, LEDs, lecturas).
- En `build.sh` se renderiza la placa con Chromium headless:
  `chromium --headless --screenshot plate.png --window-size=WxH mockup/index.html#plate`
  a resolución **2×** (HiDPI), recortada al panel.
- La PNG resultante se incrusta en el binario con `xxd -i` (recurso embebido:
  el `.clap` sigue siendo un solo archivo, sin rutas externas). Se puede
  comprimir con PNG optimizado; ~100-300 KB es aceptable.
- Alternativa equivalente si no hay Chromium: `resvg` desde una versión SVG
  del mockup. No usar rsvg en tiempo de ejecución (dependencia).

## 3. Widgets dinámicos vectoriales en Cairo

- LED, knob, puntero, arco NORM y texto de valor se pintan a mano en
  `gui.cpp` (como en DML 1073): escalan con la ventana, se iluminan por
  estado y no añaden recursos.
- Los colores/groses de esos widgets se leen de `src/theme.h`, generado a
  mano (o con un pequeño script) **transcribiendo los tokens CSS** del
  mockup. El theme.h es la copia de la especificación; si cambia el mockup,
  cambia theme.h y se re-exporta la placa.
- Sombras duras (relieve de knob, bisel): se imitan con gradientes radiales
  de Cairo (2-3 paradas). Si una sombra de la placa no se traslada bien a
  gradiente, se queda en la PNG de fondo.

## 4. Validación A/B

- El mini-host renderiza `gui_default.png`/`gui_preview.png` (símbolo
  `dml206xqp_render_png`).
- Se compara lado a lado con la captura del mockup (mismo estado de
  parámetros). Diferencias de tono/posición se corrigen en el mockup y se
  propagan (o en el pintor, si es un efecto solo vectorial).

## Por qué este reparto

- Lo estático (texturas, serigrafía) es lo que más cuesta hacer "bello" en
  Cairo a mano y lo que el navegador (box-shadow, gradientes CSS) resuelve de
  forma excelente: se externaliza a un bitmap.
- Lo dinámico (estado, valores, medidores) debe ser vectorial: barato, nítido
  a cualquier escala y sin recompilar recursos.
- El HTML funciona como "hoja de estilos viva" que el propietario del proyecto
  puede abrir, ver y retocar sin compilar nada.

## Notas de portabilidad

- El HTML es solo herramienta de diseño: no se distribuye (aunque puede
  versionarse: no contiene material de terceros si el diseño es propio).
- `build.sh` hace el export de la placa si hay Chromium disponible; si no,
  usa la última placa exportada que se versiona en `src/assets/` (PNG
  generada, commit explícito).
