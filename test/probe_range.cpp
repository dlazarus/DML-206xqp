// test/probe_range.cpp — techo de la curva de comparacion y escala del RANGE.
//
// Regresion del bug detectado a oido por el usuario (2026-12-03): con
// SLOPE=1.6 la reduccion maxima era (techo_delta - THR)*SLOPE = ~9.4 dB, asi
// que por mucho RANGE que se subiera los LEDs de GAIN REDUCTION no pasaban de
// la 4a luz. La metrica delta = HF_dB - Full_dB esta acotada (la banda HF es
// subconjunto de la banda completa), luego la pendiente tiene que ser dura
// (rodilla dura, como el lazo analogo con su ganancia 24.9x) para que RANGE
// mande de verdad en toda la escala 0..20 dB.
//
// Senales: dos tonos (200 Hz de referencia grave + 7 kHz agudo) con la
// relacion HF/LF barrida — el experimento que se hizo a oido en el DAW.

#include <cstdio>
#include <cmath>
#include <vector>
#include "dsp.h"

static const double FS = 48000.0, FC = 2500.0, LF = 200.0, HF = 7000.0;

// GR en regimen con dos tonos; relDb = nivel del agudo relativo al grave.
static double grTwoTone(double aLf, double relDb, double range) {
  DeEsserDSP d; d.setSampleRate(FS); d.reset();
  const uint32_t N = 256;
  std::vector<float> i0(N), i1(N), o0(N), o1(N);
  float *in[2] = {i0.data(), i1.data()}, *out[2] = {o0.data(), o1.data()};
  double phL = 0, phH = 0, aHf = aLf * std::pow(10.0, relDb / 20.0);
  double peak = 0;
  for (int b = 0; b < 80; ++b) {                       // ~0.43 s
    for (uint32_t i = 0; i < N; ++i) {
      phL += 2 * M_PI * LF / FS; phH += 2 * M_PI * HF / FS;
      double x = aLf * std::sin(phL) + aHf * std::sin(phH);
      i0[i] = i1[i] = (float)x;
    }
    d.processBlock(in, out, N, 1, FC, range, false, false);
    if (d.grDb() > peak) peak = d.grDb();
  }
  return peak;
}

int main() {
  int fallos = 0;
  auto CHECK = [&](bool ok, const char *msg) {
    printf("  %s : %s\n", ok ? "ok  " : "FALLO", msg);
    if (!ok) ++fallos;
  };

  printf("== probe_range: techo de la curva y escala del RANGE ==\n");
  printf("fc=%.0f Hz, tono grave %.0f Hz a 0.2 + agudo %.0f Hz (rel barrida)\n\n",
         FC, LF, HF);

  // --- 1) el agudo manda: GR segun la relacion HF/LF, con RANGE a tope
  printf("RANGE=20  GR (dB) segun nivel del agudo relativo al grave\n  %8s %8s\n",
         "rel(dB)", "GR");
  for (double rel = -18; rel <= 6.1; rel += 3)
    printf("  %+8.1f %8.2f\n", rel, grTwoTone(0.2, rel, 20.0));

  // --- 2) RANGE manda en toda la escala con material claramente agudo
  printf("\nBarrido de RANGE (agudo +6 dB sobre el grave)\n  %6s %8s %10s\n",
         "RANGE", "GR", "error");
  double worst = 0;
  for (double r = 0; r <= 20.01; r += 2) {
    double g = grTwoTone(0.2, 6.0, r);
    worst = std::max(worst, std::fabs(g - r));
    printf("  %6.1f %8.2f %10.2f\n", r, g, g - r);
  }
  CHECK(worst < 0.5, "GR sigue al RANGE en toda la escala 0..20 dB");

  // --- 3) techo: con RANGE 20 y material muy agudo hay que llegar a 20 dB
  double top = grTwoTone(0.0, 0.0, 20.0);            // tono agudo puro
  printf("\ntecho de GR con tono agudo puro y RANGE 20: %.2f dB\n", top);
  CHECK(top > 19.5, "la GR alcanza el techo de 20 dB (antes se clavaba en 9.4)");

  // --- 4) no se dispara con material grave
  double lowGr = grTwoTone(0.2, -24.0, 20.0);        // agudo 24 dB por debajo
  printf("GR con agudo -24 dB (material grave): %.2f dB\n", lowGr);
  CHECK(lowGr < 0.2, "material grave puro: sin reduccion falsa");

  // --- 5) transitorios: el ataque y el release quedan dentro de lo medible.
  // El "antes/despues" es el tono GRAVE solo (voz sonorada sin eses): si se
  // usara silencio puro se mediría el defecto del suelo logaritmico (punto 6).
  {
    DeEsserDSP d; d.setSampleRate(FS); d.reset();
    const uint32_t N = 32;
    std::vector<float> i0(N), i1(N), o0(N), o1(N);
    float *in[2] = {i0.data(), i1.data()}, *out[2] = {o0.data(), o1.data()};
    double phL = 0, phH = 0;
    auto feed = [&](double aHf) {           // 0.0 = solo grave, 0.4 = con ese
      for (uint32_t i = 0; i < N; ++i) {
        phL += 2 * M_PI * LF / FS; phH += 2 * M_PI * HF / FS;
        double x = 0.2 * std::sin(phL) + aHf * std::sin(phH);
        i0[i] = i1[i] = (float)x;
      }
    };
    for (int b = 0; b < 40; ++b) { feed(0.0); d.processBlock(in, out, N, 1, FC, 20, false, false); }
    double t63 = -1;
    for (int b = 0; b < 300 && t63 < 0; ++b) {
      feed(0.4); d.processBlock(in, out, N, 1, FC, 20, false, false);
      if (d.grDb() >= 0.63 * 20.0) t63 = (b + 1) * N * 1000.0 / FS;
    }
    double tRel = 0;
    for (int b = 0; b < 400; ++b) {
      feed(0.0); d.processBlock(in, out, N, 1, FC, 20, false, false);
      tRel += N * 1000.0 / FS;
      if (d.grDb() < 0.05) break;
    }
    printf("ataque 63%%: %.1f ms (con detector RMS de 10 ms) | release total: %.1f ms\n",
           t63, tRel);
    CHECK(t63 > 0 && t63 < 25.0, "el ataque alcanza el 63% en menos de 25 ms");
    CHECK(tRel < 60.0, "la liberacion completa por debajo de 60 ms (925 dB/s)");
  }

  // --- 6) AVISO (sin fallo): con entrada en SILENCIO el detector logaritmico
  // se apoya en el suelo 1e-12 de las dos bandas, delta -> 0 y la curva pide el
  // techo: el GR se clava y la primera nota tras un silencio sale ~20 dB abajo
  // durante ~22 ms. Falta decidir la puerta de nivel (gate) -> ver docs/PLAN.md.
  {
    DeEsserDSP d; d.setSampleRate(FS); d.reset();
    const uint32_t N = 256;
    std::vector<float> i0(N), i1(N), o0(N), o1(N);
    float *in[2] = {i0.data(), i1.data()}, *out[2] = {o0.data(), o1.data()};
    for (uint32_t i = 0; i < N; ++i) { i0[i] = i1[i] = 0.0f; }
    for (int b = 0; b < 120; ++b) d.processBlock(in, out, N, 1, FC, 20, false, false);
    printf("\nAVISO (defecto conocido, sin corregir): GR con ENTRADA EN SILENCIO = %.2f dB\n",
           d.grDb());
  }

  printf("\nRESULTADO: %s\n", fallos ? "HAY FALLOS" : "OK (RANGE manda 0..20 dB)");
  return fallos ? 1 : 0;
}
