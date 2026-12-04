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
#include <cstdlib>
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
  // OJO warm-up: la referencia de BANDA COMPLETA tiene tau ~47 ms (esquema) y
  // arranca desde el suelo logaritmico, asi que durante los primeros ~150 ms el
  // delta lee artificialmente muy positivo y la GR se clava. Eso es un efecto
  // REAL de arranque del lazo (el comercial tambien lo ensena: ~10 dB abajo al
  // empezar), no el regimen que se quiere medir: se mide solo el regimen.
  const int WARM = 30;                                  // ~160 ms
  for (int b = 0; b < 110; ++b) {                       // ~0.59 s
    for (uint32_t i = 0; i < N; ++i) {
      phL += 2 * M_PI * LF / FS; phH += 2 * M_PI * HF / FS;
      double x = aLf * std::sin(phL) + aHf * std::sin(phH);
      i0[i] = i1[i] = (float)x;
    }
    d.processBlock(in, out, N, 1, FC, range, false, false);
    if (b >= WARM && d.grDb() > peak) peak = d.grDb();
  }
  return peak;
}

// GR en regimen con un solo tono (level muy por encima de la puerta).
static double grTone(double amp, double freq, double range) {
  DeEsserDSP d; d.setSampleRate(FS); d.reset();
  const uint32_t N = 256;
  std::vector<float> i0(N), i1(N), o0(N), o1(N);
  float *in[2] = {i0.data(), i1.data()}, *out[2] = {o0.data(), o1.data()};
  double ph = 0, peak = 0;
  const int WARM = 30;                                  // ver grTwoTone: warm-up
  for (int b = 0; b < 110; ++b) {
    for (uint32_t i = 0; i < N; ++i) {
      ph += 2 * M_PI * freq / FS;
      float x = (float)(amp * std::sin(ph));
      i0[i] = i1[i] = x;
    }
    d.processBlock(in, out, N, 1, FC, range, false, false);
    if (b >= WARM && d.grDb() > peak) peak = d.grDb();
  }
  return peak;
}

int main() {
  int fallos = 0;
  auto CHECK = [&](bool ok, const char *msg) {
    printf("  %s : %s\n", ok ? "ok  " : "FALLO", msg);
    if (!ok) ++fallos;
  };
  // Con el hook de calibracion por entorno (DML_THR_DB / DML_SLOPE_X) cambian
  // las MAGNITUDES esperadas: esos checks se omiten con aviso, no fallan.
  const bool calhook = std::getenv("DML_THR_DB") || std::getenv("DML_SLOPE_X") ||
                       std::getenv("DML_RANGE_OFF") || std::getenv("DML_ENV_HIF_MS") ||
                       std::getenv("DML_ENV_FBW_MS");
  if (calhook) printf("AVISO: hook de calibracion activo -> se omiten los checks\n"
                      "       de magnitud (la bateria por defecto es sin hook)\n\n");
  auto CHECKCAL = [&](bool ok, const char *msg) {
    if (calhook) printf("  info : %s (magnitud omitida por hook)\n", msg);
    else CHECK(ok, msg);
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
  // El mando manda hasta donde la senal de prueba pida: GR = min(RANGE, demanda).
  // La demanda depende de THR (calibrable), asi que se mide primero cuanto pide
  // esta senal (GR con RANGE 20) y se comprueba el seguimiento contra eso: el
  // test no vuelve a depender de donde este puesta la rodilla.
  double cap2 = grTwoTone(0.2, 6.0, 20.0);
  printf("\nBarrido de RANGE (agudo +6 dB sobre el grave; esta senal pide %.2f dB)\n"
         "  %6s %8s %10s\n", cap2, "RANGE", "GR", "error");
  double worst = 0;
  for (double r = 0; r <= 20.01; r += 2) {
    double g = grTwoTone(0.2, 6.0, r);
    worst = std::max(worst, std::fabs(g - std::min(r, cap2)));
    printf("  %6.1f %8.2f %10.2f\n", r, g, g - std::min(r, cap2));
  }
  // Cota 1.0 dB (antes 0.5): con el detector agudo de tau ~25 us (esquema) la
  // envolvente HF lleva rizado a 2x la frecuencia de la senal, y ese rizado se
  // traslada a la GR: el pico medido se queda ~0.3-0.5 dB por debajo del techo.
  // Es ripple del lazo rapido, no un fallo de escala del mando.
  CHECKCAL(worst < 1.0, "GR = min(RANGE, demanda) en todo el recorrido");

  // --- 3) techo: con RANGE 20 y material muy agudo hay que llegar a 20 dB.
  // OJO: se hace con un tono REAL a 0.2 (-14 dBFS); con amplitud 0 lo que se
  // mediria es el defecto del suelo logaritmico (hoy tapado por la puerta).
  double top = grTone(0.2, HF, 20.0);                // 7 kHz puro
  printf("\ntecho de GR con tono agudo puro (7 kHz a -14 dBFS) y RANGE 20: %.2f dB\n", top);
  CHECKCAL(top > 19.5, "la GR alcanza el techo de 20 dB (antes se clavaba en 9.4)");

  // --- 4) no se dispara con material grave
  double lowGr = grTwoTone(0.2, -24.0, 20.0);        // agudo 24 dB por debajo
  printf("GR con agudo -24 dB (material grave): %.2f dB\n", lowGr);
  CHECKCAL(lowGr < 0.2, "material grave puro: sin reduccion falsa");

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
    printf("ataque 63%%: %.1f ms (detector AGUDO tau ~25 us + VCA) | release total: %.1f ms\n",
           t63, tRel);
    // Con la deteccion asimetrica del esquema el ataque era 3.9-6.1 ms (las dos
    // bandas con 10 ms). Ahora debe caer al orden de 1 ms, que es lo que mide el
    // comercial (0.6-1.3 ms) y lo que admite el manual ("2 ms con reduccion
    // ligera, 600 us con profunda").
    CHECKCAL(t63 > 0 && t63 < 4.0, "el ataque alcanza el 63% en menos de 4 ms");
    CHECKCAL(tRel < 60.0, "la liberacion completa por debajo de 60 ms (925 dB/s)");
  }

  // --- 5b) LA ASIMETRIA DE LOS DOS DETECTADORES (los dos tau del esquema:
  // agudo R33 10K x C13 ~2.5 nF ~25 us; banda completa R73 10K x C23 4.7 uF
  // ~47 ms). Dos medidas separadas, cada una mira UNA sola envolvente.
  {
    DeEsserDSP d; d.setSampleRate(FS); d.reset();
    const uint32_t N = 32;
    std::vector<float> i0(N), i1(N), o0(N), o1(N);
    float *in[2] = {i0.data(), i1.data()}, *out[2] = {o0.data(), o1.data()};
    double phL = 0, phH = 0;
    auto feed = [&](double aLf, double aHf) {   // grave + agudo (0 = sin agudo)
      for (uint32_t i = 0; i < N; ++i) {
        phL += 2 * M_PI * LF / FS; phH += 2 * M_PI * HF / FS;
        double x = aLf * std::sin(phL) + aHf * std::sin(phH);
        i0[i] = i1[i] = (float)x;
      }
    };
    // (a) envolvente de BANDA COMPLETA: salto de nivel x4 (solo grave, sin
    // eses). Cuanto tarda fullDb (la referencia del lazo) en leer el salto.
    for (int b = 0; b < 400; ++b) { feed(0.2, 0.0); d.processBlock(in, out, N, 1, FC, 20, false, false); }
    double refLow = d.fullDb(), refHi = 0, tFbw = -1, tAcc = 0;
    for (int b = 0; b < 600; ++b) {
      feed(0.8, 0.0);                            // +12 dB de programa
      d.processBlock(in, out, N, 1, FC, 20, false, false);
      tAcc += N * 1000.0 / FS;
      refHi = d.fullDb();
      if (tFbw < 0 && refHi >= refLow + 11.0) tFbw = tAcc;   // a 1 dB del salto
    }
    printf("\n(a) referencia de BANDA COMPLETA: salto de +12 dB -> leido (a 1 dB) a los %.1f ms\n", tFbw);
    CHECKCAL(tFbw > 20.0 && tFbw < 200.0, "la referencia de banda completa es LENTA (~47 ms)");
    // (b) envolvente AGUDA: con el programa ya estabilizado, entra una ese
    // subita -> el lazo tiene que cerrarse en ~1 ms (antes eran 4-6 ms).
    double t63 = -1; tAcc = 0;
    for (int b = 0; b < 300; ++b) { feed(0.8, 0.0); d.processBlock(in, out, N, 1, FC, 20, false, false); tAcc += N*1000.0/FS; }
    double base = d.grDb();
    tAcc = 0;                              // el cronometro parte del onset de la ese
    for (int b = 0; b < 100 && t63 < 0; ++b) {
      feed(0.8, 1.6);                            // ese subita (+6 dB sobre el grave)
      d.processBlock(in, out, N, 1, FC, 20, false, false);
      tAcc += N * 1000.0 / FS;
      if (d.grDb() >= base + 0.63 * (20.0 - base)) t63 = tAcc;
    }
    printf("(b) envolvente AGUDA: ese subita -> 63%% de GR a los %.2f ms\n", t63);
    CHECKCAL(t63 > 0 && t63 < 4.0, "la rama aguda es RAPIDA (<4 ms a 63%% de GR)");
  }

  // --- 6) puerta de nivel (GATE_DB del DSP, -64 dBFS: el -40 dBu del manual,
  // con 0 dBFS anclado al techo analogo de +24 dBu). Antes de la puerta, con
  // silencio las dos bandas leian el suelo logaritmico, delta -> 0 y la curva
  // pedia el TOPE: GR clavado en 20 dB y la primera nota tras el silencio salia
  // ~20 dB abajo durante ~22 ms.
  {
    DeEsserDSP d; d.setSampleRate(FS); d.reset();
    const uint32_t N = 256;                 // >1 periodo de 200 Hz: RMS fiable
    std::vector<float> i0(N), i1(N), o0(N), o1(N);
    float *in[2] = {i0.data(), i1.data()}, *out[2] = {o0.data(), o1.data()};
    for (uint32_t i = 0; i < N; ++i) { i0[i] = i1[i] = 0.0f; }
    for (int b = 0; b < 120; ++b) d.processBlock(in, out, N, 1, FC, 20, false, false);
    printf("\nGR con ENTRADA EN SILENCIO: %.2f dB (puerta a -64 dBFS)\n", d.grDb());
    CHECK(d.grDb() < 0.05, "silencio: sin reduccion (puerta de nivel)");

    // ONSET TRAS SILENCIO. Con los dos tau del esquema (agudo ~25 us, banda
    // completa ~47 ms) el paso brusco silencio->nota mete un transitorio ancho
    // por la rama aguda mientras la referencia de programa aun esta baja: el
    // lazo se cierra sobre ese transitorio y el primer trozo de la nota sale
    // atenuado, hasta que la referencia (lenta) llega. ESO ES EL APARATO: es lo
    // que mide tambien el comercial (docs/COMPARE-902.md: ~10 dB abajo en la
    // arranque, 30-50 ms en abrir). Lo que se comprueba aqui es que el hoyo
    // queda acotado por el techo del lazo y que se cierra en ~tau_FBW, no que
    // no exista.
    double phL = 0, worst = 0;
    for (int b = 0; b < 8; ++b) {           // primera nota tras el silencio
      for (uint32_t i = 0; i < N; ++i) {
        phL += 2 * M_PI * LF / FS;
        i0[i] = i1[i] = (float)(0.2 * std::sin(phL));
      }
      d.processBlock(in, out, N, 1, FC, 20, false, false);
      double e = 0; for (uint32_t i = 0; i < N; ++i) e += (double)o0[i]*o0[i];
      double g = 20 * std::log10(std::sqrt(e/N) / (0.2/std::sqrt(2.0)) + 1e-12);
      printf("  bloque %d tras el silencio: salida/entrada = %+6.2f dB\n", b, g);
      if (g < worst) worst = g;
    }
    CHECK(worst > -21.0, "el hoyo del onset no pasa del techo del lazo (20 dB)");
    CHECKCAL(worst > -16.0, "hoyo del onset por debajo de 16 dB (acotado, como el comercial)");
    CHECKCAL(d.grDb() < 0.5, "el hoyo se cierra: la GR vuelve a 0 tras el onset");
  }

  // --- 7) la puerta es de NIVEL, no de relacion: material muy debil no reduce
  // (con el mismo contenido espectral). -80 dBFS fuera, -50 dBFS dentro.
  {
    double quiet = grTwoTone(1e-4, 6.0, 20.0);    // LF a -80 dBFS, agudo +6 dB
    double low   = grTwoTone(3.2e-3, 6.0, 20.0);  // mismo contenido a -50 dBFS
    double ref   = grTwoTone(0.2,   6.0, 20.0);   // ... y a -14 dBFS
    printf("material agudo a -80 dBFS: GR %.2f dB | a -50 dBFS: %.2f | a -14 dBFS: %.2f\n",
           quiet, low, ref);
    CHECK(quiet < 0.05, "por debajo de la puerta (-64 dBFS): sin reduccion");
    // La metrica es una RELACION: por encima de la puerta, el nivel no debe
    // cambiar la GR (independencia de nivel del aparato).
    CHECKCAL(std::fabs(low - ref) < 0.3, "por encima de la puerta la GR no cambia con el nivel");
  }

  printf("\nRESULTADO: %s\n", fallos ? "HAY FALLOS" : "OK (RANGE manda 0..20 dB)");
  return fallos ? 1 : 0;
}
