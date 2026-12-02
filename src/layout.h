#pragma once
#include "params.h"

// Version del plugin: unica fuente. Va al descriptor CLAP y al frontal.
#define DML_VERSION "0.1.0"

// ---------------------------------------------------------------------------
// Layout compartido: lo usa el pintor (cairo) y el hit-test del raton (X11),
// y tambien el render PNG standalone del mini-host.
//
// El panel original (medido sobre la foto) es 13.4 cm x 3.8 cm => w/h ~ 0.283.
// Diseno logico 136 x 480; la ventana real se pinta escalada (vector).
// (Geometria PROVISIONAL de esqueleto: se congelara con el mockup HTML.)
// ---------------------------------------------------------------------------

static const double UI_SCALE = 1.5;
static const int UI_W = 136;
static const int UI_H = 480;
static const int WIN_W = 204;   // UI_W * UI_SCALE
static const int WIN_H = 720;   // UI_H * UI_SCALE

struct KnobUI {
  int param;        // param que gira
  double cx, cy, r;
  int style;        // 0 = amarillo (FREQ), 1 = negro (RANGE)
};

// Posiciones logicas (esqueleto; pendiente del mockup):
static const KnobUI KNOBS[2] = {
  {P_FREQ,  68, 300, 22, 0},
  {P_RANGE, 68, 396, 20, 1},
};

// boton MODE (circulo) y luz HF ONLY
static const double MODE_CX = 96, MODE_CY = 176, MODE_R = 11;

// columna GAIN REDUCTION: 10 LEDs, etiquetas 1 2 3 4 6 8 10 12 15 20
static const int LED_N = 10;
static const double LED_X = 26, LED_Y0 = 64, LED_DY = 19, LED_R = 4.5;
static const int LED_DB[LED_N] = {1, 2, 3, 4, 6, 8, 10, 12, 15, 20};

// luz IN
static const double IN_LED_X = 104, IN_LED_Y = 100;

// Angulos de mando estandar: -135 deg (min) .. +135 deg (max), 0 = arriba.
// (El 902 real tiene el RANGE con el 0 dB abajo-izquierda y giro horario
// pasando por NORM; se ajustara al congelar el mockup.)
static inline double knobAngle(double n) {  // n en [0,1]
  if (n < 0) n = 0; if (n > 1) n = 1;
  return -135.0 + 270.0 * n;
}
