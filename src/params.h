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
  // El NORM del aparato es el PRIMER TRAMO del recorrido (el frontal tiene 7
  // marcas que lo dividen en 6 partes; NORM = 0..20/6 dB). De fabrica 3 dB,
  // dentro de NORM (manual: "deje RANGE en la region NORMAL").
  {"Frequency",  800.0, 8000.0, 2500.0, false},
  {"Range",      0.0,   20.0,   3.0,    false},
  {"Mode",       0.0,   1.0,    0.0,    true},
  {"Bypass",     0.0,   1.0,    0.0,    true},
};

// Zona NORM del mando (dB): el arco blanco del frontal va de 0 a NORM_MAX
// (primer sexto del recorrido). Marca visual; el DSP solo usa el valor 0..20.
static const double RANGE_NORM_MAX = 20.0 / 6.0;
