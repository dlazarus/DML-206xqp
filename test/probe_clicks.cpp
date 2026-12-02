// probe_clicks: conmutar MODE/BYPASS/frecuencia en plena marcha no debe
// anadir discontinuidades.
//
// Metrica: "exceso de salto" = |y[n]-y[n-1]| - |x[n]-x[n-1]| (la salida no
// puede saltar mas de lo que salta la propia entrada sin un clic... salvo en
// el modo HF ONLY, donde el retardo de grupo del todo-paso hace que la salida
// reproduzca los oblicuos del burst DESFAZADOS: eso es topologia del filtro,
// no un clic, y ocurre igual sin conmutar nada).
// Por eso se mide primero la LINEA BASE en regimen estable (todo NORMAL, todo
// HF ONLY) y la conmutacion solo falla si ANADE exceso por encima de esa
// linea base.
#include "../src/dsp.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <cmath>
#include <algorithm>
#include <functional>

int main() {
  const double FS = 48000.0;
  const uint32_t N = 512;
  std::vector<float> inL(N), inR(N), outL(N), outR(N);
  float *inD[2] = {inL.data(), inR.data()};
  float *outD[2] = {outL.data(), outR.data()};

  // senal lisa: 220 Hz + burst de "ess" de 6 kHz con fades de 3 ms (la
  // entrada no tiene escalones)
  auto feed = [&](int block) {
    static double ph1 = 0, ph2 = 0, env = 0;
    double step = 1.0 / (0.003 * FS);
    for (uint32_t i = 0; i < N; ++i) {
      double tgt = ((block % 8) < 4) ? 1.0 : 0.0;
      if (env < tgt) env = std::min(tgt, env + step);
      else           env = std::max(tgt, env - step);
      double s = 0.3 * sin(ph1) + 0.4 * env * sin(ph2);
      ph1 += 2 * M_PI * 220.0 / FS;
      ph2 += 2 * M_PI * 6000.0 / FS;
      inL[i] = inR[i] = (float)s;
    }
  };

  // mide el peor exceso de salto alimentando el DSP con un programa fijo
  // (misma senal de entrada: los static de feed avanzan identicos porque el
  // numero de bloques es el mismo)
  auto worstExcess = [&](int blocks, double freqAt, std::function<void(int,double&,bool&,bool&)> sched) {
    DeEsserDSP d;
    d.setSampleRate(FS);
    d.reset();
    double worst = 0, prevL = 0, prevR = 0, prevIn = 0;
    bool first = true;
    bool hf = false, byp = false;
    double freq = freqAt;
    for (int b = 0; b < blocks; ++b) {
      sched(b, freq, hf, byp);
      feed(b);
      d.processBlock(inD, outD, N, 2, freq, 10.0, hf, byp);
      for (uint32_t i = 0; i < N; ++i) {
        if (!first) {
          double dIn = fabs(inL[i] - prevIn);
          worst = std::max(worst, fabs(outL[i] - prevL) - dIn);
          worst = std::max(worst, fabs(outR[i] - prevR) - dIn);
          if (!std::isfinite(outL[i]) || !std::isfinite(outR[i])) return 999.0;
        }
        prevL = outL[i]; prevR = outR[i]; prevIn = inL[i];
        first = false;
      }
    }
    return worst;
  };

  // fases estables (linea base de la topologia)
  double baseNormal = worstExcess(64, 2500,
      [&](int, double &, bool &hf, bool &byp) { hf = false; byp = false; });
  double baseHf = worstExcess(64, 2500,
      [&](int, double &, bool &hf, bool &byp) { hf = true; byp = false; });
  double baseByp = worstExcess(64, 2500,
      [&](int, double &, bool &hf, bool &byp) { hf = false; byp = true; });

  // conmutaciones violentas en plena marcha
  double sw = worstExcess(100, 2500, [&](int b, double &freq, bool &hf, bool &byp) {
    if (b == 20) hf = true;        // NORMAL -> HF ONLY
    if (b == 40) byp = true;       // -> bypass (con modo HF puesto)
    if (b == 55) byp = false;      // -> active
    if (b == 64) hf = false;       // HF ONLY -> NORMAL
    if (b >= 72) freq = 800.0 + (b - 72) * 800.0;  // barrido 800..8000
  });

  printf("base NORMAL=%.4f  base HFONLY=%.4f  base BYPASS=%.4f\n",
         baseNormal, baseHf, baseByp);
  printf("conmutaciones: %.4f\n", sw);

  double baseline = std::max({baseNormal, baseHf, baseByp});
  bool ok = sw < baseline + 0.02;   // la conmutacion no anade >2% de escalon
  printf(ok ? "RESULTADO: OK (la conmutacion no anade clics sobre la base)\n"
            : "RESULTADO: HAY FALLOS\n");
  return ok ? 0 : 1;
}
