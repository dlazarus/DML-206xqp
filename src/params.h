#pragma once

// Parametros del DML-206xqp (de-esser). Orden = id CLAP = indices de
// PARAM_DEFS = los que pinta paint_ui.
enum {
  P_FREQ = 0,    // frecuencia del crossover, Hz (800..8000, log)
  P_RANGE = 1,   // atenuacion maxima, dB (0..20)
  P_MODE = 2,    // 0 = NORMAL (banda ancha), 1 = HF ONLY (split-band)
  P_BYPASS = 3,  // 0 = procesado, 1 = bypass duro
  P_COUNT = 4
};

struct ParamDef {
  const char *name;
  double min, max, def;
  bool stepped;
};

static const ParamDef PARAM_DEFS[P_COUNT] = {
  // Frontal (congelado): 7 marcas equiangulas; el mando NO es lineal (igual
  // que el aparato, ver la etiqueta "10" en la 5a marca): marcas 1..5 cubren
  // 0..10 dB (2.5 dB/tramo) y marcas 5..7 cubren 10..20 dB (5 dB/tramo).
  // De fabrica RANGE = 4.0 dB: DENTRO de la cuena NORM (3.75..6.25) pero en su
  // borde bajo, no en el centro (5 dB = 3a marca). Motivo: dos votos a ciegas
  // piden MENOS autoridad de la que sugiere la medida de equilibrio (detalle y
  // tablas en docs/PLAN.md). En la toma con +3 dB de brillo, RANGE 2 y 3.5
  // pasaron por "ok", el 5 por "eses un pelin apagadas" y 6.5/8 por "demasiado
  // apagadas" -- mientras la relacion eses/cuerpo media daba el blanco justo en
  // RANGE 5 (+0.09/-0.03 dB vs la toma natural). El oido mira otra cosa: RANGE
  // no modula cuanto se cierra sobre cada ese, fija cuanto se APLASTA la peor
  // (con THR -2, cuando actua se va al techo en todos los ajustes: 17-21% de las
  // frames al tope). De ~5 dB para arriba la peor ese pierde su caracter y suena
  // apagada; la medida contaba el brillo propio de la ese como "exceso".
  // Para un caso grave el operador sube el mando -- para eso esta.
  {"Frequency",  800.0, 8000.0, 2500.0, false},
  {"Range",      0.0,   20.0,   4.0,    false},
  {"Mode",       0.0,   1.0,    0.0,    true},
  {"Bypass",     0.0,   1.0,    0.0,    true},
};

// Zona NORM del mando (dB): cuena centrada en la 3a marca, de -75 a -25 deg.
// Con la escala por tramos eso es 3.75..6.25 dB, centrada en 5 dB. Marca
// visual; el DSP solo usa el valor 0..20.
static const double RANGE_NORM_MIN = 3.75;
static const double RANGE_NORM_MAX = 6.25;

// ---------------------------------------------------------------------------
// Escala del mando RANGE (no lineal, fiel al frontal):
//   n = fraccion de recorrido del angulo (0 = 7h, 1 = 5h)
//   valor real en dB en las 7 marcas:
//     0, 2.5, 5, 7.5, 10, 15, 20   (tramos de 2.5 dB y luego de 5 dB)
// El PARAMETRO CLAP sigue siendo 0..20 dB (lineal); la curva solo afecta a
// la conversion angulo<->valor del mando (GUI).
// ---------------------------------------------------------------------------
static const double RANGE_MARK_DB[7] = {0.0, 2.5, 5.0, 7.5, 10.0, 15.0, 20.0};

static inline double rangeNormToDb(double n) {   // angulo -> dB
  if (n <= 0) return 0.0;
  if (n >= 1) return 20.0;
  double s = n * 6.0;
  int i = (int)s; if (i > 5) i = 5;
  double f = s - i;
  return RANGE_MARK_DB[i] + f * (RANGE_MARK_DB[i + 1] - RANGE_MARK_DB[i]);
}
static inline double rangeDbToNorm(double db) {  // dB -> angulo
  if (db <= 0) return 0.0;
  if (db >= 20) return 1.0;
  for (int i = 0; i < 6; ++i)
    if (db <= RANGE_MARK_DB[i + 1]) {
      double a = RANGE_MARK_DB[i], b = RANGE_MARK_DB[i + 1];
      return (i + (db - a) / (b - a)) / 6.0;
    }
  return 1.0;
}
