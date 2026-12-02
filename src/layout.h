#pragma once
#include "params.h"

// Version del plugin: unica fuente. Va al descriptor CLAP y al frontal.
#define DML_VERSION "0.2.0"

// ---------------------------------------------------------------------------
// Layout compartido (dibujo, hit-test del raton y render PNG del test).
//
// Unidades de DISENO = px CSS del mockup (mockup/index.html): panel 400x1400
// con geometria medida sobre la foto del aparato (factor ~1.17 css/px-foto).
// La ventana real = diseno x UI_SCALE; la placa de fondo viene del mockup
// (src/assets/plate.png, export 2x) y LO DINAMICO se pinta en vector encima:
// LEDs, botones, punteros de mando y lecturas. Ver docs/GUI-METHOD.md.
// ---------------------------------------------------------------------------

static const double DESIGN_W = 400, DESIGN_H = 1400;
static const double UI_SCALE = 0.55;               // ventana 220x770
static const int WIN_W = 220;
static const int WIN_H = 770;

// --- mandos (centro y radio de la manga, medidas del mockup) ---------------
struct KnobUI { int param; double cx, cy, r; int style; };  // 0=amarillo,1=negro
static const KnobUI KNOBS[2] = {
  {P_FREQ,  210, 816,  65, 0},
  {P_RANGE, 210, 1111, 68, 1},
};
// recorrido -150..+150 deg (7h..5h), como en el aparato
static inline double knobAngle(double n) { if (n < 0) n = 0; if (n > 1) n = 1;
  return -150.0 + 300.0 * n; }

// --- columna GAIN REDUCTION -------------------------------------------------
static const int LED_N = 10;
static const int LED_DB[LED_N] = {1, 2, 3, 4, 6, 8, 10, 12, 15, 20};
static const double LED_CX = 104, LED_CY0 = 121, LED_DY = 56, LED_R = 10;

// --- luces IN y HF ONLY -----------------------------------------------------
static const double IN_LED_CX = 299, IN_LED_CY = 224;
static const double HF_LED_CX = 300, HF_LED_CY = 550;
static const double SML_LED_R = 10;

// --- botones (centro y radio) ----------------------------------------------
// IN (el jack del aparato): suelto=IN procesado, apretado=OUT bypass
static const double IN_BTN_CX = 257, IN_BTN_CY = 139, IN_BTN_R = 33;
// MODE: suelto=NORMAL, apretado=HF ONLY
static const double MODE_CX = 257, MODE_CY = 466, MODE_R = 38;

// --- lecturas de valor (centradas en x=200; baseline) -----------------------
static const double VAL_X = 200, FVAL_Y = 958, RVAL_Y = 1238, VAL_SIZE = 19;
