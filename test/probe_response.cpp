// probe_response: tablas de respuesta del de-esser — GR en regime estacionario
// frente a sibilancia sintetica, para RANGE y para la frecuencia del crossover,
// y verificacion de que HF ONLY no toca los graves.
#include "../src/dsp.h"
#include <cstdio>
#include <cmath>
#include <vector>

static double goertzel(const float *b, uint32_t n, double f, double fs) {
  double w = 2 * M_PI * f / fs, c = 2 * cos(w), s1 = 0, s2 = 0;
  uint32_t st = n / 2;
  for (uint32_t i = st; i < n; ++i) { double s = b[i] + c * s1 - s2; s2 = s1; s1 = s; }
  double re = s1 - s2 * cos(w), im = s2 * sin(w);
  return 2.0 * hypot(re, im) / (double)(n - st);
}

int main() {
  const double FS = 48000.0;
  const uint32_t N = 512;
  DeEsserDSP d;
  d.setSampleRate(FS);
  d.reset();

  std::vector<float> inL(N), inR(N), outL(N), outR(N);
  float *inD[2] = {inL.data(), inR.data()};
  float *outD[2] = {outL.data(), outR.data()};

  // sibilancia sintetica: voz falsa (220+880 Hz) + ruido MOLDEADO AL AGUDO
  // (ruido blanco pasado por un pasa-alto de 1 polo en ~3 kHz: energy HF
  // dominante cuando hay "ess", como una ese real)
  auto feed = [&](int block) {
    static double ph1 = 0, ph2 = 0, hpSt = 0, xPrev = 0;
    const double a = 0.985;   // polo ~ 3 kHz @ 48k
    for (uint32_t i = 0; i < N; ++i) {
      double s = 0.35 * sin(ph1) + 0.15 * sin(ph2);
      ph1 += 2 * M_PI * 220.0 / FS;
      ph2 += 2 * M_PI * 880.0 / FS;
      double wn = 0.42 * ((((block * 7919 + i * 104729) % 997) / 997.0) - 0.5) * 2.0;
      hpSt = a * (hpSt + wn - xPrev); xPrev = wn;
      s += hpSt;
      inL[i] = inR[i] = (float)s;
    }
  };

  auto measureGr = [&](double freq, double range, bool hf) {
    d.reset();
    for (int b = 0; b < 60; ++b) {   // ~0.6 s: regime estacionario
      feed(b);
      d.processBlock(inD, outD, N, 2, freq, range, hf, false);
    }
    // ultima pasada: comparar energia HF entrada/salida
    return d.grDb();
  };

  printf("GR (dB) con sibilancia sintetica, modo NORMAL\n");
  printf("RANGE:   ");
  for (double r = 0; r <= 20.01; r += 4) printf("%6.0f", r);
  printf("\nfreq\\R  ");
  double grid[5] = {800, 1800, 2500, 4000, 8000};
  double prevRow = -1;
  bool mono = true;
  for (double f : grid) {
    printf("%5.0fHz ", f);
    for (double r = 0; r <= 20.01; r += 4) {
      double g = measureGr(f, r, false);
      printf("%6.1f", g);
      if (r > 0 && g < prevRow - 0.5) mono = false;
      prevRow = g;
    }
    printf("\n");
  }

  printf("\nHF ONLY (freq 2500, RANGE 20): balance LF/HF\n");
  d.reset();
  double loIn = 0, loOut = 0, hiIn = 0, hiOut = 0;
  for (int b = 0; b < 60; ++b) {
    static double ph = 0, hpSt = 0, xPrev = 0;
    const double a = 0.985;   // ruido moldeado al agudo (~3 kHz)
    for (uint32_t i = 0; i < N; ++i) {
      double wn = 0.45 * ((((b * 31 + i * 17) % 97) / 97.0) - 0.5) * 2.0;
      hpSt = a * (hpSt + wn - xPrev); xPrev = wn;
      double s = 0.35 * sin(ph) + hpSt;
      ph += 2 * M_PI * 120.0 / FS;
      inL[i] = inR[i] = (float)s;
    }
    d.processBlock(inD, outD, N, 2, 2500, 20, true, false);
    loIn += goertzel(inL.data(), N, 120, FS);
    hiIn += goertzel(inL.data(), N, 8000, FS);
    loOut += goertzel(outL.data(), N, 120, FS);
    hiOut += goertzel(outL.data(), N, 8000, FS);
  }
  printf("  120 Hz: %+.1f dB   ruido HF: %+.1f dB\n",
         20 * log10(loOut / loIn + 1e-12), 20 * log10(hiOut / hiIn + 1e-12));

  bool ok = mono;
  printf("\nRESULTADO: %s\n", ok ? "OK (GR monota con RANGE)" : "HAY FALLOS");
  return ok ? 0 : 1;
}
