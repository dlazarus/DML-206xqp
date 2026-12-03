// test/probe_wav.cpp — analiza una pista REAL con el detector del plugin.
//
// Por que existe: la metrica del aparato es una RELACION, delta = HF_dB -
// banda_completa_dB, y la unica constante sin fuente es donde esta puesta la
// rodilla (THR_DB). Con una voz de verdad se puede medir: cuanto vale delta en
// la voz limpia y cuanto en las eses. Eso convierte la calibracion a oido en
// un barrido acotado en vez de una conjetura.
//
// Uso:
//   ./build/probe_wav pista.wav [freq=2500] [range=5] [mode=0] [-o out.wav]
//   (mode 1 = HF ONLY; -o escribe el procesado en float32 para oir fuera)

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include "dsp.h"

// ---------------- lector WAV (RIFF/RF64, PCM 16/24/32 o float32) -----------
struct Wav {
  double sr = 48000; int nch = 1; std::vector<double> s;  // intercalado
};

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
      fmt  = rd16(buf.data()+pos+8);
      w.nch = rd16(buf.data()+pos+10);
      w.sr = rd32(buf.data()+pos+12);
      bits = rd16(buf.data()+pos+22);
    } else if (!strcmp(id, "data")) {
      dataStart = pos + 8; dataLen = (long)len;
      if (dataStart + dataLen > sz) dataLen = sz - dataStart;
    }
    pos += 8 + (long)len + (len & 1);        // los chunk impares paddean a par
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

int main(int argc, char **argv) {
  if (argc < 2) {
    printf("uso: %s pista.wav [freq=2500] [range=5] [mode=0] [-o out.wav]\n", argv[0]);
    return 2;
  }
  double freq = argc > 2 ? atof(argv[2]) : 2500.0;
  double range = argc > 3 ? atof(argv[3]) : 5.0;
  bool hfOnly = argc > 4 ? atof(argv[4]) > 0.5 : false;
  const char *out = nullptr;
  for (int i = 1; i < argc; ++i) if (!strcmp(argv[i], "-o") && i+1 < argc) out = argv[i+1];

  Wav w; if (!readWav(argv[1], w)) return 1;
  long frames = (long)(w.s.size() / w.nch);
  printf("== probe_wav ==\nfichero : %s\nsr      : %.0f Hz  canales: %d  duracion: %.2f s\n",
         argv[1], w.sr, w.nch, (double)frames / w.sr);
  printf("ajuste  : FREQ=%.0f Hz  RANGE=%.1f dB  %s\n\n", freq, range,
         hfOnly ? "HF ONLY" : "NORMAL");

  // mono para analizar; el procesado se escribe en estereo si se pide -o
  std::vector<double> mono((size_t)frames);
  std::vector<float> il((size_t)frames), ir((size_t)frames), ol((size_t)frames), orr((size_t)frames);
  double peak = 0;
  for (long i = 0; i < frames; ++i) {
    double l = w.s[(size_t)i*w.nch], r = w.nch > 1 ? w.s[(size_t)i*w.nch+1] : l;
    mono[i] = 0.5 * (l + r);
    il[i] = (float)l; ir[i] = (float)r;
    peak = std::max({peak, std::fabs(l), std::fabs(r)});
  }
  double e = 0; for (double x : mono) e += x*x;
  printf("nivel   : peak %6.2f dBFS   RMS(mono) %6.2f dBFS\n",
         20*std::log10(peak + 1e-12), 20*std::log10(std::sqrt(e/frames) + 1e-12));

  // --- pasada con el DSP real, mostrando cada 10 ms
  DeEsserDSP d; d.setSampleRate(w.sr); d.reset();
  const uint32_t N = 128;
  std::vector<float> b0(N), b1(N), o0(N), o1(N);
  float *in[2] = {b0.data(), b1.data()}, *outp[2] = {o0.data(), o1.data()};
  std::vector<double> deltas, fulls, grs, times;
  std::vector<float> OL((size_t)frames), OR((size_t)frames);
  for (long off = 0; off < frames; off += N) {
    uint32_t n = (uint32_t)std::min<long>(N, frames - off);
    for (uint32_t i = 0; i < n; ++i) {
      b0[i] = il[(size_t)off+i]; b1[i] = ir[(size_t)off+i];
      o0[i] = 0; o1[i] = 0;
    }
    d.processBlock(in, outp, n, 2, freq, range, hfOnly, false);
    for (uint32_t i = 0; i < n; ++i) { OL[(size_t)off+i] = outp[0][i]; OR[(size_t)off+i] = outp[1][i]; }
    times.push_back((double)(off + n) / w.sr);
    deltas.push_back(d.deltaDb());
    fulls.push_back(d.fullDb());
    grs.push_back(d.grDb());
  }

  // --- estadisticas de delta (la metrica del aparato)
  std::vector<double> sd = deltas; std::sort(sd.begin(), sd.end());
  auto q = [&](double p) { return sd[(size_t)(p * (sd.size()-1))]; };
  printf("\ndelta = HF - banda_completa (cada 2.7 ms, %zu muestras)\n", deltas.size());
  printf("  min %6.1f | p05 %6.1f | p25 %6.1f | mediana %6.1f | p75 %6.1f | "
         "p90 %6.1f | p95 %6.1f | p99 %6.1f | max %6.1f dB\n",
         sd.front(), q(0.05), q(0.25), q(0.5), q(0.75), q(0.90), q(0.95), q(0.99), sd.back());

  printf("\nhistograma de delta (bin de 1 dB, %% = tiempo)\n");
  int lo = (int)std::floor(sd.front()), hi = (int)std::ceil(sd.back());
  hi = std::min(hi, 3);
  for (int b = lo; b < hi + 1; ++b) {
    size_t cnt = 0; for (double v : deltas) if (v >= b && v < b+1) ++cnt;
    if (!cnt) continue;
    double pc = 100.0 * cnt / deltas.size();
    printf("  %+4d..%+4d  %5.1f%%  %s\n", b, b+1, pc,
           std::string((int)(pc * 1.2), '#').c_str());
  }

  // --- barrido de la rodilla: que pasaria si THR estuviera en otro sitio
  printf("\nsweep de THR (curva instantanea, SLOPE=%.1f, RANGE=%.1f dB)\n",
         DeEsserDSP::SLOPE_X, range);
  printf("  %6s %8s %8s %8s %8s\n", "THR", "%reduc", "GR medio", "GR p95", "%tope");
  for (double thr = -14; thr <= 0.5; thr += 1) {
    double sum = 0, atop = 0; size_t nRed = 0;
    std::vector<double> gs;
    for (double dl : deltas) {
      double ex = dl - thr;
      double g = ex <= 0 ? 0.0 : std::min(ex * DeEsserDSP::SLOPE_X, range);
      gs.push_back(g); sum += g; if (g > 0.05) ++nRed; if (g >= range - 0.05) ++atop;
    }
    std::sort(gs.begin(), gs.end());
    printf("  %+6.1f %7.1f%% %8.2f %8.2f %7.1f%%\n", thr,
           100.0*nRed/deltas.size(), sum/deltas.size(), gs[(size_t)(0.95*(gs.size()-1))],
           100.0*atop/deltas.size());
  }

  // --- traza compacta: donde estan los momentos mas "eses"
  printf("\ntraza (cada 250 ms): t(s)  banda_completa  delta  GR\n");
  size_t step = std::max<size_t>(1, (size_t)(0.25 * w.sr / N));
  for (size_t i = 0; i < times.size(); i += step)
    printf("  %6.2f  %8.1f  %+8.1f %7.2f\n", times[i], fulls[i], deltas[i], grs[i]);

  printf("\nGR con este ajuste: medio %.2f dB  maximo %.2f dB  (RANGE %.1f)\n",
         [&]{ double s=0; for (double g : grs) s+=g; return s/grs.size(); }(),
         *std::max_element(grs.begin(), grs.end()), range);

  if (out) {
    if (writeWav(out, w.sr, OL, OR)) printf("procesado escrito en %s\n", out);
    else printf("no se pudo escribir %s\n", out);
  }
  return 0;
}
