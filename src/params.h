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
  // De fabrica 5 dB: mitad de la region NORM (manual: "deje RANGE en la
  // region NORMAL"). NORM = segundo tramo del mando, ver mas abajo.
  {"Frequency",  800.0, 8000.0, 2500.0, false},
  {"Range",      0.0,   20.0,   5.0,    false},
  {"Mode",       0.0,   1.0,    0.0,    true},
  {"Bypass",     0.0,   1.0,    0.0,    true},
};

// Zona NORM del mando (dB): la cuena blanca del frontal es el SEGUNDO tramo
// de las 7 marcas (entre la 2a y la 3a: 20/6..40/6 dB = 3.3..6.7 dB), medido
// sobre la foto. Marca visual; el DSP solo usa el valor 0..20.
static const double RANGE_NORM_MIN = 20.0 / 6.0;
static const double RANGE_NORM_MAX = 40.0 / 6.0;
