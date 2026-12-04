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
  // Frontal (CONGELADO): 7 marcas equiangulas (50 deg) con recorrido -150..150
  // deg. En la placa solo llevan numero IMPRESO la 1a (0dB), la 5a (10) y la 7a
  // (20dB); las intermedias son rayas sin cifra, asi que se pueden reescalar SIN
  // tocar la placa (ver RANGE_MARK_DB). El arco blanco NORM va de -75 a -25 deg,
  // o sea media marca a cada lado de la 3a marca (que esta a -50 deg).
  // De fabrica RANGE = 4.0 dB, que con la escala actual ES la 3a marca: el mando
  // arranca apuntando al CENTRO del arco NORM, la region que el manual manda
  // dejar ("deje RANGE en la region NORMAL").
  // Por que 4 y no 5 dB: dos votos a ciegas (tablas completas en docs/PLAN.md).
  // En la toma con +3 dB de brillo, RANGE 2 y 3.5 pasaron por "ok", el 5 por
  // "eses un pelin apagadas" y 6.5/8 por "demasiado apagadas", mientras la
  // relacion eses/cuerpo media daba el blanco en 5. El oido mira otra cosa: con
  // THR -2, cuando el aparato actua se clava en el techo (17-21% de las frames al
  // tope con cualquier RANGE), asi que RANGE no modula cuanto se cierra sobre
  // cada ese: fija cuanto se APLASTA la peor, y de ~5 dB para arriba la peor ese
  // pierde su caracter. Lo que se ajusto fue LA ESCALA del mando para que el
  // punto bueno caiga en el centro del NORM; el frontal no se toca.
  // Para un caso grave el operador sube el mando -- para eso esta.
  {"Frequency",  800.0, 8000.0, 2500.0, false},
  {"Range",      0.0,   20.0,   4.0,    false},
  {"Mode",       0.0,   1.0,    0.0,    true},
  {"Bypass",     0.0,   1.0,    0.0,    true},
};

// Zona NORM del mando (dB): el arco blanco grabado en la placa va de -75 a
// -25 deg, o sea media marca a cada lado de la 3a marca. Con la escala por
// tramos sus bordes son las medias (mark2+mark3)/2 y (mark3+mark4)/2 =
// 3.0 y 5.0 dB, CENTRADOS en 4.0 dB = 3a marca = valor de fabrica. Marca
// visual (y criterio para leer la posicion); el DSP solo usa el valor 0..20.
static const double RANGE_NORM_MIN = 3.0;
static const double RANGE_NORM_MAX = 5.0;

// ---------------------------------------------------------------------------
// Escala del mando RANGE (no lineal, fiel al frontal):
//   n = fraccion de recorrido del angulo (0 = 7h, 1 = 5h)
//   valor real en dB en las 7 marcas:
//     0, 2, 4, 6, 10, 15, 20   (tramos de 2 dB y luego 4/4/5/5)
// Unicas marcas con cifra impresa en la placa: 1a (0dB), 5a (10) y 7a (20dB) --
// siguen intactas. La zona intermedia se reescalo (antes era
// 0/2.5/5/7.5/10) para que el CENTRO del arco NORM sea 4.0 dB, que es donde el
// oido pidio el optimum (ver PARAM_DEFS arriba y docs/PLAN.md). Con la escala
// vieja el centro del NORM caia en 5 dB, ya apagado a oido.
// El PARAMETRO CLAP sigue siendo 0..20 dB (lineal); la curva solo afecta a
// la conversion angulo<->valor del mando (GUI).
// ---------------------------------------------------------------------------
static const double RANGE_MARK_DB[7] = {0.0, 2.0, 4.0, 6.0, 10.0, 15.0, 20.0};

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
