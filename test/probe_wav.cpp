// test/probe_wav.cpp — analiza una pista REAL con el detector del plugin.
//
// Por que existe: la metrica del aparato es una RELACION, delta = HF_dB -
// banda_completa_dB, y la unica constante sin fuente es donde esta puesta la
// rodilla (THR_DB). Con una voz de verdad se puede medir: cuanto vale delta en
// la voz limpia y cuanto en las eses. Eso convierte la calibracion a oido en un
// barrido acotado en vez de una conjetura.
//
// Uso:
//   ./build/probe_wav pista.wav [freq=2500] [range=5] [mode=0] [-o out.wav]
//   ./build/probe_wav A.wav [freq] [range] [mode] --diff B.wav
//
// Con --diff se alinean las dos tomas por correlacion de envolvente y se
// compara frame a frame: cuanto mueve delta el retoque, y cuantos frames cruzan
// la rodilla en una toma y en la otra (a THR candidatos).

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include "dsp.h"

// ---------------- lector WAV (RIFF, PCM 16/24/32 o float32) ----------------
struct Wav { double sr = 48000; int nch = 1; std::vector<double> s; };

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1]<<8 | p[2]<<16 | (uint32_t)p[3]<<24; }
static uint16_t rd16(const uint8_t *p) { return p[0] | p[1]<<8; }
static int32_t rd24(const uint8_t *p) {
  int32_t v = p[0] | p[1]<<8 | p[2]<<16;
  return (v & 0x800000) ? (v | (int32_t)0xFF000000) : v;
}

static bool readWav(const char *path, Wav &w) {
  FILE *f = fopen(path, "rb");
  if (!f) { printf("no se puede abrir %s\n", path); return false; }
  fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
  std::vector<uint8_t> buf(sz);
  if (fread(buf.data(), 1, sz, f) != (size_t)sz) { fclose(f); return false; }
  fclose(f);
  if (sz < 12 || memcmp(buf.data(), "RIFF", 4) || memcmp(buf.data()+8, "WAVE", 4)) {
    printf("no es RIFF/WAVE: %s\n", path); return false;
  }
  int bits = 0; uint16_t fmt = 1;
  long pos = 12, dataStart = -1, dataLen = 0;
  while (pos + 8 <= sz) {
    char id[5] = {0}; memcpy(id, buf.data()+pos, 4);
    uint32_t len = rd32(buf.data()+pos+4);
    if (!strcmp(id, "fmt ")) {
      fmt   = rd16(buf.data()+pos+8);
      w.nch = rd16(buf.data()+pos+10);
      w.sr  = rd32(buf.data()+pos+12);
      bits  = rd16(buf.data()+pos+22);
    } else if (!strcmp(id, "data")) {
      dataStart = pos + 8; dataLen = (long)len;
      if (dataStart + dataLen > sz) dataLen = sz - dataStart;
    }
    pos += 8 + (long)len + (len & 1);          // los chunk impares paddean a par
  }
  if (dataStart < 0 || w.nch < 1) { printf("sin chunk data util\n"); return false; }
  int bytes = bits / 8;
  long frames = dataLen / (bytes * w.nch);
  w.s.resize((size_t)frames * w.nch);
  const uint8_t *p = buf.data() + dataStart;
  for (long i = 0; i < frames; ++i)
    for (int c = 0; c < w.nch; ++c) {
      const uint8_t *q = p + (i * w.nch + c) * bytes;
      double v = 0;
      if (fmt == 3 && bits == 32) { float x; memcpy(&x, q, 4); v = x; }
      else if (bits == 16) v = (int16_t)rd16(q) / 32768.0;
      else if (bits == 24) v = rd24(q) / 8388608.0;
      else if (bits == 32) v = (int32_t)rd32(q) / 2147483648.0;
      else { printf("profundidad no soportada: %d bits\n", bits); return false; }
      w.s[(size_t)i*w.nch + c] = v;
    }
  return true;
}

// ---------------- escritor WAV float32 (para -o) ---------------------------
static void wr32(FILE *f, uint32_t v) { uint8_t b[4] = {v&255,(v>>8)&255,(v>>16)&255,(v>>24)&255}; fwrite(b,1,4,f); }
static void wr16(FILE *f, uint16_t v) { uint8_t b[2] = {v&255,(v>>8)&255}; fwrite(b,1,2,f); }
static bool writeWav(const char *path, double sr, const std::vector<float> &il,
                     const std::vector<float> &ir) {
  FILE *f = fopen(path, "wb"); if (!f) return false;
  size_t n = il.size();
  uint32_t dataBytes = (uint32_t)(n * 2 * 4);
  fwrite("RIFF",1,4,f); wr32(f, 36 + dataBytes); fwrite("WAVE",1,4,f);
  fwrite("fmt ",1,4,f); wr32(f, 16); wr16(f, 3); wr16(f, 2);
  wr32(f, (uint32_t)sr); wr32(f, (uint32_t)(sr*8)); wr16(f, 8); wr16(f, 32);
  fwrite("data",1,4,f); wr32(f, dataBytes);
  for (size_t i = 0; i < n; ++i) { fwrite(&il[i],4,1,f); fwrite(&ir[i],4,1,f); }
  fclose(f); return true;
}

// ---------------- pasada del DSP sobre un fichero entero -------------------
struct Run {
  std::vector<double> t, delta, full, gr;
  std::vector<float> il, ir, ol, orr;
  double sr = 48000, peak = 0, rms = 0, thr = 0, slope = 0;
  long frames = 0;
};

static bool runFile(const char *path, double freq, double range, bool hfOnly, Run &r,
                    long skip = 0) {
  Wav w; if (!readWav(path, w)) return false;
  long frames = (long)(w.s.size() / w.nch) - skip;
  if (frames < 1) { printf("toma demasiado corta tras el recorte de alineacion\n"); return false; }
  r.sr = w.sr; r.frames = frames;
  r.il.resize((size_t)frames); r.ir.resize((size_t)frames);
  r.ol.assign((size_t)frames, 0.f); r.orr.assign((size_t)frames, 0.f);
  double e = 0; r.peak = 0;
  for (long i = 0; i < frames; ++i) {
    double l = w.s[(size_t)(i+skip)*w.nch], rr = w.nch > 1 ? w.s[(size_t)(i+skip)*w.nch+1] : l;
    r.il[i] = (float)l; r.ir[i] = (float)rr;
    r.peak = std::max({r.peak, std::fabs(l), std::fabs(rr)});
    e += 0.25 * (l + rr) * (l + rr);
  }
  r.rms = std::sqrt(e / frames);

  DeEsserDSP d; d.setSampleRate(w.sr); d.reset();
  r.thr = d.thrDb(); r.slope = d.slopeX();
  const uint32_t N = 128;
  std::vector<float> b0(N), b1(N), o0(N), o1(N);
  float *in[2] = {b0.data(), b1.data()}, *outp[2] = {o0.data(), o1.data()};
  for (long off = 0; off < frames; off += N) {
    uint32_t n = (uint32_t)std::min<long>(N, frames - off);
    for (uint32_t i = 0; i < n; ++i) { b0[i] = r.il[off+i]; b1[i] = r.ir[off+i]; o0[i] = o1[i] = 0; }
    d.processBlock(in, outp, n, 2, freq, range, hfOnly, false);
    for (uint32_t i = 0; i < n; ++i) { r.ol[off+i] = outp[0][i]; r.orr[off+i] = outp[1][i]; }
    r.t.push_back((double)(off + n) / w.sr);
    r.delta.push_back(d.deltaDb());
    r.full.push_back(d.fullDb());
    r.gr.push_back(d.grDb());
  }
  return true;
}

// ------------- alineacion: retardo que maximiza la correlacion de la envolvente
static double correl(const std::vector<double> &a, const std::vector<double> &b, long lag) {
  // lag>0: b desplazado a la derecha (b[i] contra a[i+lag])
  long n = (long)a.size();
  long i0 = std::max(0L, lag), i1 = std::min(n, n + lag);
  if (i1 - i0 < 10) return -1;
  double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
  for (long i = i0; i < i1; ++i) {
    double x = a[i], y = b[i - lag];
    sa += x; sb += y; saa += x*x; sbb += y*y; sab += x*y;
  }
  long m = i1 - i0;
  double ca = saa - sa*sa/m, cb = sbb - sb*sb/m, cc = sab - sa*sb/m;
  if (ca <= 0 || cb <= 0) return -1;
  return cc / std::sqrt(ca * cb);
}

static const char *base(const char *p) { const char *s = strrchr(p, '/'); return s ? s+1 : p; }

int main(int argc, char **argv) {
  if (argc < 2) {
    printf("uso: %s pista.wav [freq=2500] [range=5] [mode=0] [-o out.wav] [--diff otra.wav]\n",
           argv[0]);
    return 2;
  }
  double freq = argc > 2 ? atof(argv[2]) : 2500.0;
  double range = argc > 3 ? atof(argv[3]) : 5.0;
  bool hfOnly = argc > 4 ? atof(argv[4]) > 0.5 : false;
  const char *out = nullptr, *diff = nullptr;
  for (int i = 1; i < argc; ++i) {
    if (!strcmp(argv[i], "-o") && i+1 < argc) out = argv[i+1];
    if (!strcmp(argv[i], "--diff") && i+1 < argc) diff = argv[i+1];
  }

  printf("== probe_wav ==\n");

  Run A; if (!runFile(argv[1], freq, range, hfOnly, A)) return 1;
  printf("ajuste : FREQ=%.0f Hz  RANGE=%.1f dB  %s   (rodilla THR=%.2f, SLOPE=%.2f)\n",
         freq, range, hfOnly ? "HF ONLY" : "NORMAL", A.thr, A.slope);
  printf("\nA: %s\n   sr %.0f  dur %.2f s  peak %6.2f dBFS  RMS %6.2f dBFS\n",
         base(argv[1]), A.sr, (double)A.frames / A.sr,
         20*std::log10(A.peak + 1e-12), 20*std::log10(A.rms + 1e-12));

  // --- informe de una sola toma
  auto report = [&](const Run &r) {
    std::vector<double> sd = r.delta; std::sort(sd.begin(), sd.end());
    auto q = [&](double p) { return sd[(size_t)(p * (sd.size()-1))]; };
    printf("\ndelta = HF - banda_completa (cada %.1f ms, %zu muestras)\n",
           1000.0 * 128 / r.sr, r.delta.size());
    printf("  min %6.1f | p05 %6.1f | p25 %6.1f | mediana %6.1f | p75 %6.1f | "
           "p90 %6.1f | p95 %6.1f | p99 %6.1f | max %6.1f dB\n",
           sd.front(), q(0.05), q(0.25), q(0.5), q(0.75), q(0.90), q(0.95), q(0.99), sd.back());

    printf("\nhistograma de delta (bin de 1 dB, %% = tiempo)\n");
    int lo = (int)std::floor(sd.front()), hi = std::min((int)std::ceil(sd.back()), 3);
    for (int b = lo; b <= hi; ++b) {
      size_t cnt = 0; for (double v : r.delta) if (v >= b && v < b+1) ++cnt;
      if (!cnt) continue;
      double pc = 100.0 * cnt / r.delta.size();
      printf("  %+4d..%+4d  %5.1f%%  %s\n", b, b+1, pc, std::string((int)(pc*1.2), '#').c_str());
    }

    printf("\nsweep de THR (curva instantanea, RANGE=%.1f dB)\n", range);
    printf("  %6s %8s %9s %8s %7s\n", "THR", "%reduc", "GR medio", "GR p95", "%tope");
    for (double thr = -14; thr <= 0.5; thr += 1) {
      double sum = 0, atop = 0; size_t nRed = 0; std::vector<double> gs;
      for (double dl : r.delta) {
        double ex = dl - thr, g = ex <= 0 ? 0.0 : std::min(ex * r.slope, range);
        gs.push_back(g); sum += g; if (g > 0.05) ++nRed; if (g >= range - 0.05) ++atop;
      }
      std::sort(gs.begin(), gs.end());
      printf("  %+6.1f %7.1f%% %9.2f %8.2f %6.1f%%\n", thr, 100.0*nRed/r.delta.size(),
             sum/r.delta.size(), gs[(size_t)(0.95*(gs.size()-1))], 100.0*atop/r.delta.size());
    }

    printf("\ntraza (cada 250 ms): t(s)  banda_completa  delta  GR\n");
    size_t step = std::max<size_t>(1, (size_t)(0.25 * r.sr / 128));
    for (size_t i = 0; i < r.t.size(); i += step)
      printf("  %6.2f  %8.1f  %+8.1f %7.2f\n", r.t[i], r.full[i], r.delta[i], r.gr[i]);

    double sg = 0; for (double g : r.gr) sg += g;
    printf("\nGR con este ajuste: medio %.2f dB  maximo %.2f dB  (RANGE %.1f)\n",
           sg / r.gr.size(), *std::max_element(r.gr.begin(), r.gr.end()), range);

    // Una linea maquina, con el THR/SLOPE EFECTIVOS (incluye el hook por
    // entorno): la usa tools/battery.sh para su indice.
    {
      double sum = 0, atop = 0; size_t nRed = 0;
      for (double dl : r.delta) {
        double ex = dl - r.thr, g = ex <= 0 ? 0.0 : std::min(ex * r.slope, range);
        sum += g; if (g > 0.05) ++nRed; if (g >= range - 0.05) ++atop;
      }
      printf("RESUMEN thr=%.2f slope=%.2f freq=%.0f range=%.1f reduc=%.1f%% "
             "grmed=%.2f grmax=%.2f tope=%.1f%%\n",
             r.thr, r.slope, freq, range, 100.0*nRed/r.delta.size(), sum/r.delta.size(),
             *std::max_element(r.gr.begin(), r.gr.end()), 100.0*atop/r.delta.size());
    }
  };
  report(A);

  // --- modo comparacion
  if (diff) {
    Run B; if (!runFile(diff, freq, range, hfOnly, B)) return 1;
    printf("\nB: %s\n   sr %.0f  dur %.2f s  peak %6.2f dBFS  RMS %6.2f dBFS\n",
           base(diff), B.sr, (double)B.frames / B.sr,
           20*std::log10(B.peak + 1e-12), 20*std::log10(B.rms + 1e-12));

    // envolvente de |mono| para alinear (los Run ya tienen il/ir)
    auto env = [](const Run &r) {
      std::vector<double> ev; ev.reserve(r.il.size() / 48 + 2);
      double s = 0, a = 1.0 - std::exp(-1.0 / (0.010 * 1000.0));  // 10 ms a 1 kHz
      for (size_t i = 0; i < r.il.size(); i += 48) {
        double m = std::fabs(r.il[i]);
        if (i + 1 < r.ir.size()) m = 0.5 * (std::fabs(r.il[i]) + std::fabs(r.ir[i]));
        s += a * (m - s); ev.push_back(s);
      }
      return ev;
    };
    std::vector<double> ea = env(A), eb = env(B);
    double best = -2; long lag = 0;
    for (long L = -500; L <= 500; ++L) {
      double c = correl(ea, eb, L);
      if (c > best) { best = c; lag = L; }
    }
    printf("\nalineacion: correlacion de envolvente %.4f; desfase buscado %+ld ms\n", best, lag);
    if (lag > 0) printf("  B va por delante: se descartan %ld ms del principio de A\n", lag);
    else if (lag < 0) printf("  A va por delante: se descartan %ld ms del principio de B\n", -lag);
    else printf("  sin desfase: se comparan tal cual\n");
    if (best < 0.90)
      printf("  AVISO: correlacion baja: las tomas NO son comparable frame a frame.\n");

    // recolocar: si lag>0, B va detras -> saltar muestras del principio de A
    Run A2 = A, B2 = B;
    if (lag > 0) { if (!runFile(argv[1], freq, range, hfOnly, A2, lag)) return 1; }
    else if (lag < 0) { if (!runFile(diff, freq, range, hfOnly, B2, -lag)) return 1; }
    size_t n = std::min(A2.delta.size(), B2.delta.size());

    std::vector<double> dif; dif.reserve(n);
    for (size_t i = 0; i < n; ++i) dif.push_back(B2.delta[i] - A2.delta[i]);
    std::vector<double> sd = dif; std::sort(sd.begin(), sd.end());
    auto q = [&](double p) { return sd[(size_t)(p * (sd.size()-1))]; };
    printf("\ndelta(B) - delta(A)  [%zu pares de %.1f ms]\n", n, 1000.0*128/A.sr);
    printf("  min %6.2f | p25 %6.2f | mediana %6.2f | p75 %6.2f | p95 %6.2f | max %6.2f dB\n",
           sd.front(), q(0.25), q(0.5), q(0.75), q(0.95), sd.back());
    double mov = 0; size_t sobre = 0;
    for (double v : dif) { mov += std::fabs(v); if (std::fabs(v) > 1.0) ++sobre; }
    printf("  media |dif| %.2f dB ; frames con |dif| > 1 dB: %.1f%%\n",
           mov/n, 100.0*sobre/n);

    printf("\nhistograma de delta(B)-delta(A) (bin 1 dB)\n");
    for (int b = -8; b <= 8; ++b) {
      size_t cnt = 0; for (double v : dif) if (v >= b && v < b+1) ++cnt;
      if (!cnt) continue;
      double pc = 100.0 * cnt / n;
      printf("  %+4d..%+4d  %5.1f%%  %s\n", b, b+1, pc, std::string((int)(pc*1.2), '#').c_str());
    }

    // --- donde vive la ese: los frames que SI cambian entre las dos tomas
    {
      std::vector<size_t> idx;
      for (size_t i = 0; i < n; ++i) if (std::fabs(dif[i]) > 1.0) idx.push_back(i);
      printf("\nframes afectados (|dif| > 1 dB): %zu de %zu (%.1f%% del tiempo)\n",
             idx.size(), n, 100.0*idx.size()/n);
      if (!idx.empty()) {
        std::vector<double> da, db, dd;
        for (size_t i : idx) { da.push_back(A2.delta[i]); db.push_back(B2.delta[i]); dd.push_back(dif[i]); }
        std::sort(da.begin(), da.end()); std::sort(db.begin(), db.end()); std::sort(dd.begin(), dd.end());
        printf("  dif: mediana %+.2f | p90 %+.2f | max %+.2f dB\n",
               da.size() ? dd[dd.size()/2] : 0.0, dd[(size_t)(0.9*(dd.size()-1))], dd.back());
        printf("  en esos frames: delta(A) mediana %+.1f dB | delta(B) mediana %+.1f dB\n",
               da[da.size()/2], db[db.size()/2]);
        double dA = 0, dB = 0, mov = 0;
        size_t actA = 0, actB = 0;
        for (size_t i : idx) {
          dA += A2.delta[i]; dB += B2.delta[i]; mov += dif[i];
          if (A2.delta[i] > A2.thr) ++actA;
          if (B2.delta[i] > A2.thr) ++actB;
        }
        double thr = A2.thr;
        printf("  con THR=%.1f (estado actual): reducia en A %.0f%% de esos frames, en B %.0f%%\n",
               thr, 100.0*actA/idx.size(), 100.0*actB/idx.size());
        printf("  (media delta en esos frames: A %+.1f, B %+.1f; desfase medio %+.2f dB)\n",
               dA/idx.size(), dB/idx.size(), mov/idx.size());
      }
    }

    printf("\ncruce de la rodilla (instantaneo, RANGE=%.1f dB)\n", range);
    printf("  %6s %9s %9s %10s %10s %9s %9s\n",
           "THR", "A %reduc", "B %reduc", "solo B", "solo A", "GR medio A", "GR medio B");
    for (double thr = -6; thr <= 0.5; thr += 0.5) {
      size_t ra = 0, rb = 0, soloB = 0, soloA = 0; double ga = 0, gb = 0;
      for (size_t i = 0; i < n; ++i) {
        double exa = A2.delta[i] - thr, exb = B2.delta[i] - thr;
        double gxa = exa <= 0 ? 0.0 : std::min(exa * A2.slope, range);
        double gxb = exb <= 0 ? 0.0 : std::min(exb * B2.slope, range);
        ga += gxa; gb += gxb;
        bool a = gxa > 0.05, b = gxb > 0.05;
        if (a) ++ra; if (b) ++rb; if (b && !a) ++soloB; if (a && !b) ++soloA;
      }
      printf("  %+6.1f %8.1f%% %8.1f%% %9.1f%% %9.1f%% %9.2f %9.2f\n", thr,
             100.0*ra/n, 100.0*rb/n, 100.0*soloB/n, 100.0*soloA/n, ga/n, gb/n);
    }
    printf("  (A = %s ; B = %s)\n", base(argv[1]), base(diff));
  }

  if (out) {
    if (writeWav(out, A.sr, A.ol, A.orr)) printf("\nprocesado de A escrito en %s\n", out);
    else printf("\nno se pudo escribir %s\n", out);
  }
  return 0;
}
