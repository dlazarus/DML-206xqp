#pragma once
#include "params.h"

// Version del plugin: unica fuente. Va al descriptor CLAP y al frontal ("v"+).
#define DML_VERSION "0.1.0"

// ---------------------------------------------------------------------------
// Layout compartido (dibujo, hit-test del raton y render PNG del test).
//
// Unidades de DISENO = px CSS del mockup CONGELADO (mockup/index.html):
// panel 400x1400. El fondo es la placa exportada del mockup
// (src/assets/plate.png, 2x) y lo dinamico se pinta en vector encima.
// Ventana real = diseno x UI_SCALE. Metodo: docs/GUI-METHOD.md.
// ---------------------------------------------------------------------------

static const double DESIGN_W = 400, DESIGN_H = 1400;
static const double UI_SCALE = 0.55;               // ventana 220x770
static const int WIN_W = 220;
static const int WIN_H = 770;

// --- mandos (centro y radio de la manga, del mockup congelado) -------------
struct KnobUI { int param; double cx, cy, r; int style; };  // 0=amarillo,1=negro
static const KnobUI KNOBS[2] = {
  {P_FREQ,  210, 816,  50, 0},
  {P_RANGE, 210, 1111, 50, 1},
};
// recorrido -150..+150 deg (7h..5h); para RANGE el normalizado usa la escala
// por tramos (rangeDbToNorm/rangeNormToDb de params.h)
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

// --- botones: dos circulos concentricos (aro + copa interior) ---------------
// IN (jack): OSCURO=pulsado=IN procesando, CLARO=suelto=OUT bypass
// MODE: claro=suelto=NORMAL, oscuro=pulsado=HF ONLY
static const double IN_BTN_CX = 257, IN_BTN_CY = 139, IN_BTN_R = 33;
static const double MODE_CX = 257, MODE_CY = 466, MODE_R = 33;
static const double BTN_CAP_INSET = 9;   // radio de la copa = r - inset

// --- lecturas de valor (centradas en x=200; baseline) -----------------------
static const double VAL_X = 200, FVAL_Y = 959, RVAL_Y = 1239, VAL_SIZE = 19;
