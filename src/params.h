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
  // Frontal (congelado): 7 marcas que dividen 0..20 dB en 6 tramos; la cuena
  // NORM es un sector centrado en la 3a marca (6.67 dB), de -75 a -25 deg
  // (5.0..8.33 dB). De fabrica RANGE = 3a marca (manual: "deje RANGE en la
  // region NORMAL").
  {"Frequency",  800.0, 8000.0, 2500.0, false},
  {"Range",      0.0,   20.0,   20.0/3.0, false},
  {"Mode",       0.0,   1.0,    0.0,    true},
  {"Bypass",     0.0,   1.0,    0.0,    true},
};

// Zona NORM del mando (dB): cuena centrada en la 3a marca, de -75 a -25 deg
// = 5.0..25/3 dB. Marca visual; el DSP solo usa el valor 0..20.
static const double RANGE_NORM_MIN = 5.0;
static const double RANGE_NORM_MAX = 25.0 / 3.0;
