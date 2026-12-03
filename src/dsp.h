#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <charconv>
#include <string>
#include "params.h"

// ---------------------------------------------------------------------------
// DML-206xqp — DSP del de-esser (modelo segun la documentacion del aparato
// original: procesado en dominio log, comparacion HF-vs-banda-completa en dB,
// crossover Butterworth de 2 polos ajustable 800 Hz..8 kHz "phase coherent",
// deteccion tipo RMS, ataque program-dependent y liberacion ~925 dB/s,
// VCA lineal en dB con reduccion maxima 0..20 dB; modo HF ONLY = reduccion
// solo de la rama aguda).
//
// Constantes marcadas con /*CALIB*/ son puntos de calibracion: se ajustan a
// oido/medida en la fase de pruebas.
// ---------------------------------------------------------------------------

struct Biquad {
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
  double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  double process(double x) {
    double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y;
    return y;
  }
  void reset() { x1 = x2 = y1 = y2 = 0; }
};

// LPF Butterworth 2o (bilinear prewarp)
static inline void setLPF2(Biquad &f, double fc, double fs) {
  double K = tan(M_PI * fc / fs), K2 = K * K, s2 = M_SQRT2 * K, nrm = 1.0 / (1.0 + s2 + K2);
  f.b0 = K2 * nrm; f.b1 = 2.0 * K2 * nrm; f.b2 = K2 * nrm;
  f.a1 = 2.0 * (K2 - 1.0) * nrm; f.a2 = (1.0 - s2 + K2) * nrm;
}

// Todo-paso de 2o COMPLEMENTARIO del LP2 de Butterworth anterior: su
// numerador es el denominador del LP invertido (ceros = polos reflejados).
// Con ese AP, hp = ap - lp es la division complementaria coherente en fase
// (lp + hp = ap, re-suma sin cancelaciones), y hp es un pasa-alto de 2o con
// la forma correcta junto al LP. (Un todo-paso bilineal generico al mismo fc
// NO vale: la energia HF medida saldria sesgada ~5 dB.)
static inline void setAP2FromLP(Biquad &f, const Biquad &lp) {
  f.b0 = lp.a2; f.b1 = lp.a1; f.b2 = 1.0;
  f.a1 = lp.a1; f.a2 = lp.a2;
}

class DeEsserDSP {
public:
  void setSampleRate(double fs) {
    fs_ = fs;
    envK_ = 1.0 - std::exp(-1.0 / (ENV_TC * fs));       // media tipo RMS (~10 ms)
    relStep_ = RELEASE_DBPS / fs;                        // dB por muestra
    meterKUp_ = 1.0 - std::exp(-1.0 / (0.005 * fs));     // subida del medidor
    meterKDn_ = 1.0 - std::exp(-1.0 / (METER_DECAY * fs));
    freqDirty_ = true;
  }
  void reset() {
    lpL_.reset(); apL_.reset(); lpR_.reset(); apR_.reset();
    freqDirty_ = true;
    envFull_ = envHf_ = 1e-9;
    grDb_ = 0; meterDb_ = 0; inDb_ = -120;
    lastFullDb_ = lastHfDb_ = -120.0;
    bypassMix_ = -1.0;  // fuerza rampa desde el estado actual desconocido
    modeMix_ = -1.0;
  }

  // grDbOut(): reduccion actual en dB (positivo = atenuando), para tests.
  double grDb() const { return grDb_; }
  double meterDb() const { return meterDb_; }    // para la columna LED
  bool inPresent() const { return inDb_ > GATE_DB; }
  // Lecturas del detector (ultimo proceso), para sondeos/analisisis: delta es
  // la metrica del aparato, HF_dB - banda_completa_dB.
  double fullDb() const { return lastFullDb_; }
  double deltaDb() const { return lastHfDb_ - lastFullDb_; }

  // --- Curva de comparacion (CALIBRABLES a oido/medida) --------------------
  // El lazo analogo del aparato real suma (HP - FBW) con ganancia 249K/10K =
  // 24.9x y la manda a la comparadora dbx (gain ~39): una rodilla DURISIMA, el
  // VCA se va a saturacion con ~1 dB de exceso. El modelo log-equivalente
  // necesita el mismo comportamiento, o sea un SLOPE ALTO: la metrica
  // delta = HF - banda_completa esta acotada (la HF es subconjunto de la banda
  // completa; su techo medido es ~+1.9 dB por la joroba del split
  // complementario), y con SLOPE=1.6 la GR no pasaba de ~9.4 dB NUNCA, por
  // mucho RANGE que se subiera. Con SLOPE=8 la GR barre los 0..20 dB dentro de
  // la ventana real de delta y RANGE vuelve a mandar en toda la escala.
  // Publicas: los sondeos (probe_wav) las usan para el barrido de la rodilla.
  // THR_DB = -2.0 viene del primer voto a oido (3-dic, bateria a ciegas de 16
  // variantes sobre una toma natural, RANGE 5 = centro del NORM): con FREQ de
  // fabrica (2.5k, las 12 en punto) THR -2 fue la mejor valorada (2a en total, a
  // muy poca distancia de la 1a, que era THR -1 con FREQ 5k) y ademas es el mejor
  // termino medio en las dos frecuencias (-2 a 5k tambien sali6 bien). Con THR -4
  // a 2.5k reducia el 35.7% del tiempo y aparecio "cuerpo de la voz raspado";
  // con THR -1 a 2.5k (15.1%) sonaba "algo tragado": dentro del cumulo de eses la
  // rodilla dura actua a medias y da resultado inconsistente. Medido con THR -2 a
  // 2.5k/RANGE 5: 19.9% del tiempo reduciendo, GR medio 0.92 dB. Pendiente de
  // confirmar con otra voz y con bateria compensada en nivel.
  static constexpr double THR_DB = -2.0;  // delta dB donde empieza la reduccion
  static constexpr double SLOPE_X = 8.0;  // dB de GR por dB de exceso

  // Hook de calibracion (SOLO depuración): las variables de entorno DML_THR_DB
  // y DML_SLOPE_X dejan barrer la rodilla sin recompilar ni reinstalar, para
  // calibrar a oido en la DAW o en los sondeos (probe_wav, tools/battery.sh).
  // NO es un control del frontal: el aparato no tiene umbral que ajustar (el
  // manual: "the 902 does not even have a threshold control to require
  // adjustment"), y aqui tampoco aparece como param CLAP. Sin la variable, o
  // con valor fuera de rango sensato, se usan las constantes de arriba.
  double thrDb() const { return thrDb_; }
  double slopeX() const { return slopeX_; }

  void processBlock(float *const *in, float *const *out, uint32_t n, int nch,
                    double freqHz, double rangeDb, bool hfOnly, bool bypass) {
    // --- coeficientes objetivo + interpolacion por muestra (sin clics al
    // mover FREQUENCY: los biquads cambian suavemente durante el bloque)
    setLPF2(lpTgt, freqHz, fs_);
    setAP2FromLP(apTgt, lpTgt);
    // suavizado de coeficientes entre bloques (~20 ms): mover FREQUENCY o
    // cambiar de bloque no produce clics; la convergencia es de pocas decenas de ms
    const double ck = freqDirty_ ? 1.0
                        : (1.0 - std::exp(-(double)n / (0.020 * fs_)));
    // los biquads por canal comparten coeficientes (interpolados hacia el
    // objetivo); cada canal conserva su propio estado x1/y1/y2
    lerpCoef(lpL_, lpTgt, ck);
    lerpCoef(lpR_, lpTgt, ck);
    lerpCoef(apL_, apTgt, ck);
    lerpCoef(apR_, apTgt, ck);
    freqDirty_ = false;

    // --- bypass con rampa de 5 ms (sin discontinuidades)
    double mixTgt = bypass ? 0.0 : 1.0;
    double mixK = 1.0 - std::exp(-1.0 / (0.005 * fs_));

    double relStep = relStep_;   // la curva usa THR_DB / SLOPE_X (constantes de clase)

    for (uint32_t i = 0; i < n; ++i) {
      double l = in[0][i], r = (nch > 1 ? in[1][i] : l);

      // division por canales (los coeficientes se interpolan por bloque
      // desde los objetivos; el filtro por canal lleva el estado)
      double lpL = lpL_.process(l), apL = apL_.process(l);
      double lpR = lpR_.process(r), apR = apR_.process(r);
      double hpL = apL - lpL, hpR = apR - lpR;

      // --- deteccion (mono suma, como un unico VCA en el aparato)
      double xf = 0.5 * (l + r), xh = 0.5 * (hpL + hpR);
      envFull_ += envK_ * (xf * xf - envFull_);
      envHf_   += envK_ * (xh * xh - envHf_);
      double fullDb = 10.0 * std::log10(envFull_ + 1e-12);
      double hfDb   = 10.0 * std::log10(envHf_ + 1e-12);
      inDb_ = fullDb;

      double excess = (hfDb - fullDb) - thrDb_;        // >0 = agudo excesivo
      lastFullDb_ = fullDb; lastHfDb_ = hfDb;

      // Puerta de nivel: sin señal util en la banda completa no hay reduccion
      // (ver GATE_DB abajo). Sin ella, en silencio las dos bandas leen el suelo
      // logaritmico, delta -> 0 y la curva pide el tope de GR.
      double gate = std::min(std::max((fullDb - GATE_DB) / GATE_SOFT, 0.0), 1.0);
      double demand = excess * slopeX_ * gate;  // GR pedida, antes del tope de RANGE
      double target = demand <= 0.0 ? 0.0 : std::min(demand, rangeDb);

      // Ataque program-dependent (manual): 2 ms con reduccion ligera, 600 us
      // con reduccion profunda. OJO: la cota original iba de excess 10..20 dB,
      // IMPOSIBLE de alcanzar (el span real de excess es ~0..3 dB), asi que el
      // ataque nunca bajaba de 2 ms: codigo muerto. Se reescala a la DEMANDA de
      // reduccion (demand, ya calculada arriba con la puerta): 10 dB pedidos ->
      // ~1.3 ms, 20 dB o mas -> 600 us. Encaja con el "10/20 dB sobre umbral"
      // del manual leido en dB de REDUCCION pedida, que es la unica magnitud
      // alcanzable en el modelo.
      double attMs = 2.0 - 1.4 * std::min(demand / 20.0, 1.0);
      double aK = 1.0 - std::exp(-1.0 / (attMs * 1e-3 * fs_));

      if (target > grDb_) grDb_ += aK * (target - grDb_);
      else grDb_ = std::max(target, grDb_ - relStep);
      if (rangeDb <= 0.0) grDb_ = 0.0;
      if (grDb_ < 1e-4) grDb_ = 0.0;

      // --- VCA lineal en dB; NORMAL y HF ONLY se crossfadean con una rampa
      // de 5 ms (conmutar el modo en plena marcha no produce clics)
      double g = std::pow(10.0, -grDb_ / 20.0);
      if (modeMix_ < 0) modeMix_ = hfOnly ? 1.0 : 0.0;  // primer arranque: sin rampa
      modeMix_ += mixK * ((hfOnly ? 1.0 : 0.0) - modeMix_);
      double oBroadL = l * g,  oBroadR = r * g;           // NORMAL (banda ancha)
      double oHfL = lpL + hpL * g, oHfR = lpR + hpR * g; // HF ONLY
      double oL = oBroadL + modeMix_ * (oHfL - oBroadL);
      double oR = oBroadR + modeMix_ * (oHfR - oBroadR);

      // bypass mix (rampa): out = mix*procesado + (1-mix)*seco
      if (bypassMix_ < 0) bypassMix_ = mixTgt;         // primer arranque: sin rampa
      bypassMix_ += mixK * (mixTgt - bypassMix_);
      out[0][i] = (float)(bypassMix_ * oL + (1.0 - bypassMix_) * l);
      if (nch > 1) out[1][i] = (float)(bypassMix_ * oR + (1.0 - bypassMix_) * r);

      // medidor (subida rapida, caida ~300 ms)
      double m = -grDb_;
      meterDb_ += (m > meterDb_ ? meterKUp_ : meterKDn_) * (m - meterDb_);
    }
  }

private:
  // Puerta de nivel. Spec del manual (SPECIFICATIONS, p. 5): "De-Essing Range:
  // Operates uniformly over input range of -40 dBu to +24 dBu" y "Maximum Input
  // Level: +24 dBu". Anclado 0 dBFS = el techo analogo (+24 dBu), el borde
  // inferior -40 dBu queda 64 dB por debajo -> GATE_DB = -64 dBFS. (El propio
  // manual redondea esa ventana cuando dice "de-essing of signals which change
  // in level by as much as 60 dB"; el valor -60 queda a 4 dB, inaudible.)
  // Sin puerta, con entrada en silencio ambas bandas leen el suelo del log y
  // delta -> 0: el GR se clavaba en el tope y la primera nota tras un silencio
  // salia ~20 dB abajo durante ~22 ms.
  static constexpr double GATE_DB = -64.0;
  static constexpr double GATE_SOFT = 6.0;   // rampa de la puerta (dB), sin clics

  // Lee el hook de calibracion del entorno (ver thrDb() arriba).
  static double calFromEnv(const char *name, double def, double lo, double hi) {
    const char *v = std::getenv(name);
    if (!v || !*v) return def;
    // Parsing INDEPENDIENTE del locale: strtod depende de LC_NUMERIC y en un
    // locale con coma (es_ES) leeria "-2.7" como -2 a secas. from_chars siempre
    // usa punto; se acepta tambien la coma, y un '+' inicial.
    std::string s(v);
    for (char &c : s) if (c == ',') c = '.';
    while (!s.empty() && s[0] == ' ') s.erase(0, 1);
    if (!s.empty() && s[0] == '+') s.erase(0, 1);
    double x = 0.0;
    auto rc = std::from_chars(s.data(), s.data() + s.size(), x);
    if (rc.ec != std::errc() || rc.ptr != s.data() + s.size() ||
        !std::isfinite(x) || x < lo || x > hi) {
      fprintf(stderr, "DML-206xqp: %s='%s' ignorada (valido %g..%g)\n", name, v, lo, hi);
      return def;
    }
    static bool warned = false;
    if (!warned) { fprintf(stderr, "DML-206xqp: CALIBRACION por entorno %s=%g\n", name, x); warned = true; }
    return std::min(std::max(x, lo), hi);
  }
  double thrDb_   = calFromEnv("DML_THR_DB",   THR_DB,  -20.0, 6.0);
  double slopeX_  = calFromEnv("DML_SLOPE_X",  SLOPE_X,   0.25, 60.0);

  static constexpr double ENV_TC = 0.010;  // constante del detector tipo RMS (CALIBRABLE)
  static constexpr double RELEASE_DBPS = 925.0; // del manual original
  static constexpr double METER_DECAY = 0.30;

  double fs_ = 48000.0;
  double envK_ = 0, relStep_ = 0, meterKUp_ = 0, meterKDn_ = 0;
  bool freqDirty_ = true;

  // ramas por canal: comparten coeficientes (lpCur/apCur interpolados), cada
  // canal tiene su propio estado
  Biquad lpL_, apL_, lpR_, apR_;
  Biquad lpTgt, apTgt;
  static void lerpCoef(Biquad &c, const Biquad &t, double k) {
    if (k >= 1) { c.b0=t.b0; c.b1=t.b1; c.b2=t.b2; c.a1=t.a1; c.a2=t.a2; return; }
    c.b0 += k*(t.b0-c.b0); c.b1 += k*(t.b1-c.b1); c.b2 += k*(t.b2-c.b2);
    c.a1 += k*(t.a1-c.a1); c.a2 += k*(t.a2-c.a2);
  }

  double envFull_ = 1e-9, envHf_ = 1e-9;
  double lastFullDb_ = -120.0, lastHfDb_ = -120.0;   // lecturas para sondeos
  double grDb_ = 0, meterDb_ = 0, inDb_ = -120;
  double bypassMix_ = -1.0, modeMix_ = -1.0;
};
