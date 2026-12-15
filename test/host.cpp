// Mini-host CLAP de pruebas para DML-206xqp (API clap 1.2.x): carga el .clap,
// procesa audio y renderiza la GUI a PNG.
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>

#include <clap/entry.h>
#include <clap/host.h>
#include <clap/events.h>
#include <clap/audio-buffer.h>
#include <clap/process.h>
#include <clap/stream.h>
#include <clap/factory/plugin-factory.h>
#include <clap/ext/audio-ports.h>
#include <clap/ext/params.h>
#include <clap/ext/gui.h>
#include <clap/ext/state.h>

#include "../src/params.h"

static int g_fail = 0;
#define CHECK(cond, msg)                                            \
  do {                                                              \
    if (cond) printf("  ok   : %s\n", msg);                         \
    else { printf("  FALLO: %s\n", msg); g_fail = 1; }              \
  } while (0)

// El hook de calibracion por entorno (DML_THR_DB / DML_SLOPE_X, ver dsp.h)
// cambia las MAGNITUDES de GR que espera esta bateria. Con hook activo, los
// checks de "cuanto" se omiten (con aviso) en lugar de fallar: siguen de
// utilidad para barrer la rodilla sin romper ./build.sh.
static int g_calhook = 0;

// ---- colas de eventos ------------------------------------------------------
static uint32_t zero_size(const clap_input_events_t *) { return 0; }
static const clap_event_header_t *zero_get(const clap_input_events_t *, uint32_t) { return nullptr; }
static const clap_input_events_t EMPTYQ = {nullptr, zero_size, zero_get};

static int g_pushed = 0;
static bool out_push(const clap_output_events_t *, const clap_event_header_t *h) {
  if (h->type == CLAP_EVENT_PARAM_VALUE) g_pushed++;
  return true;
}
static const clap_output_events_t OUTQ = {nullptr, out_push};

static const void *host_getExt(const clap_host_t *, const char *) { return nullptr; }
static void host_noop(const clap_host_t *) {}
static void host_noop2(const clap_host_t *) {}
static void host_noop3(const clap_host_t *) {}
static const clap_host_t HOST = {
    CLAP_VERSION, nullptr, "clap_host_test", "DML", "", "0.1",
    host_getExt, host_noop, host_noop2, host_noop3,
};

// ---- streams de memoria ----------------------------------------------------
struct MemOut { std::string s; };
static int64_t mo_write(const clap_ostream_t *st, const void *b, uint64_t n) {
  ((MemOut *)st->ctx)->s.append((const char *)b, n);
  return (int64_t)n;
}
struct MemIn { const char *p; size_t n, off; };
static int64_t mi_read(const clap_istream_t *st, void *b, uint64_t n) {
  MemIn *m = (MemIn *)st->ctx;
  size_t r = (m->n - m->off) < n ? (m->n - m->off) : n;
  memcpy(b, m->p + m->off, r);
  m->off += r;
  return (int64_t)r;
}

// ---- cola de entrada ad-hoc con N eventos param_value -----------------------
struct InQueue {
  clap_event_param_value_t evs[8];
  int n;
  static uint32_t size(const clap_input_events_t *q) { return ((InQueue *)q->ctx)->n; }
  static const clap_event_header_t *get(const clap_input_events_t *q, uint32_t i) {
    auto *self = (InQueue *)q->ctx;
    return &self->evs[i].header;
  }
};
static void fillEv(clap_event_param_value_t &e, int id, double v) {
  memset(&e, 0, sizeof e);
  e.header.size = sizeof e;
  e.header.type = CLAP_EVENT_PARAM_VALUE;
  e.header.time = 0;
  e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  e.param_id = id;
  e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
  e.value = v;
}

// ---- medidas -----------------------------------------------------------------
static double goertzel(const float *b, uint32_t n, double f, double fs) {
  double w = 2 * M_PI * f / fs, c = 2 * cos(w), s1 = 0, s2 = 0;
  uint32_t st = n / 2;
  for (uint32_t i = st; i < n; ++i) { double s = b[i] + c * s1 - s2; s2 = s1; s1 = s; }
  double re = s1 - s2 * cos(w), im = s2 * sin(w);
  return 2.0 * hypot(re, im) / (double)(n - st);
}
static double rms(const float *p, uint32_t n) {
  double s = 0;
  for (uint32_t i = 0; i < n; ++i) s += (double)p[i] * p[i];
  return sqrt(s / n);
}
static bool finiteBuf(const float *p, uint32_t n) {
  for (uint32_t i = 0; i < n; ++i) if (!std::isfinite(p[i])) return false;
  return true;
}

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "DML-206xqp.clap";
  printf("== DML-206xqp :: mini-host CLAP ==\n");
  g_calhook = (std::getenv("DML_THR_DB") || std::getenv("DML_SLOPE_X")) ? 1 : 0;
  if (g_calhook)
    printf("  AVISO: hook de calibracion por entorno -> se omiten los checks de\n"
           "         magnitud de GR (la bateria por defecto es sin hook)\n");

  void *lib = dlopen(path, RTLD_NOW);
  if (!lib) { printf("dlopen: %s\n", dlerror()); return 1; }
  auto entry = (const clap_plugin_entry_t *)dlsym(lib, "clap_entry");
  CHECK(entry != nullptr, "simbolo clap_entry");
  if (!entry) return 1;

  CHECK(entry->init(path), "entry.init");
  auto factory = (const clap_plugin_factory_t *)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
  CHECK(factory != nullptr, "factory clap.plugin-factory");
  if (!factory) return 1;

  CHECK(factory->get_plugin_count(factory) == 1, "1 plugin en el factory");
  const clap_plugin_descriptor_t *desc = factory->get_plugin_descriptor(factory, 0);
  CHECK(desc && !strcmp(desc->id, "com.DML.206xqp"), "descriptor com.DML.206xqp");
  CHECK(desc && !strcmp(desc->name, "DML-206xqp"), "nombre DML-206xqp");

  const clap_plugin_t *p = factory->create_plugin(factory, &HOST, "com.DML.206xqp");
  CHECK(p != nullptr, "create_plugin");
  if (!p) return 1;
  CHECK(p->init(p), "plugin.init");

  auto ports = (const clap_plugin_audio_ports_t *)p->get_extension(p, CLAP_EXT_AUDIO_PORTS);
  auto prm = (const clap_plugin_params_t *)p->get_extension(p, CLAP_EXT_PARAMS);
  auto stx = (const clap_plugin_state_t *)p->get_extension(p, CLAP_EXT_STATE);
  auto gui = (const clap_plugin_gui_t *)p->get_extension(p, CLAP_EXT_GUI);
  CHECK(ports && prm && stx && gui, "extensiones audio-ports/params/state/gui");
  CHECK(gui && gui->is_api_supported(p, CLAP_WINDOW_API_X11, false), "gui soporta x11 embebido");

  clap_audio_port_info_t pi{};
  CHECK(ports->count(p, true) == 1 && ports->get(p, 0, true, &pi) &&
            pi.channel_count == 2 && (pi.flags & CLAP_AUDIO_PORT_IS_MAIN),
        "puerto de entrada stereo principal");
  CHECK(ports->count(p, false) == 1, "puerto de salida stereo principal");

  const double FS = 48000.0;
  CHECK(p->activate(p, FS, 16, 1024), "activate 48k");
  CHECK(p->start_processing(p), "start_processing");

  const uint32_t N = 512;
  static float inL[N], inR[N], outL[N], outR[N];
  float *inD[2] = {inL, inR};
  float *outD[2] = {outL, outR};
  clap_audio_buffer_t inB = {inD, nullptr, 2, 0, 0};
  clap_audio_buffer_t outB = {outD, nullptr, 2, 0, 0};

  // senales de prueba: tono LF puro / mezcla LF+HF (sibilancia sintetica)
  auto mkTone = [&](double f1, double a1, double f2, double a2) {
    static double ph1 = 0, ph2 = 0;
    for (uint32_t i = 0; i < N; ++i) {
      double s = a1 * sin(ph1);
      ph1 += 2 * M_PI * f1 / FS;
      if (f2 > 0) { s += a2 * sin(ph2); ph2 += 2 * M_PI * f2 / FS; }
      inL[i] = (float)s;
      inR[i] = (float)s;
    }
  };

  auto mkProc = [&](const clap_input_events_t *in) {
    static clap_process_t pr;
    memset(&pr, 0, sizeof pr);
    pr.steady_time = 0;
    pr.frames_count = N;
    pr.audio_inputs = &inB;
    pr.audio_outputs = &outB;
    pr.audio_inputs_count = 1;
    pr.audio_outputs_count = 1;
    pr.in_events = in;
    pr.out_events = &OUTQ;
    return pr;
  };
  auto setParams = [&](std::initializer_list<std::pair<int, double>> vs) {
    InQueue iq{};
    iq.n = 0;
    for (auto &kv : vs) fillEv(iq.evs[iq.n++], kv.first, kv.second);
    const clap_input_events_t INQ = {&iq, InQueue::size, InQueue::get};
    clap_process_t pr = mkProc(&INQ);
    p->process(p, &pr);
  };
  auto settle = [&](int blocks) {
    clap_process_t pr = mkProc(&EMPTYQ);
    for (int k = 0; k < blocks; ++k) p->process(p, &pr);
  };

  CHECK(prm->count(p) == 4, "4 parametros (freq, range, mode, bypass)");

  // ---- escala del mando RANGE y posicion de fabrica -----------------------
  // La placa (congelada) lleva cifras solo en la 1a/5a/7a marca y el arco NORM
  // grabado de -75 a -25 deg, centrado en la 3a marca (-50 deg). El mando ha de
  // arrancar EN el centro de ese arco.
  {
    CHECK(fabs(RANGE_MARK_DB[0] - 0.0) < 1e-12 &&
          fabs(RANGE_MARK_DB[4] - 10.0) < 1e-12 &&
          fabs(RANGE_MARK_DB[6] - 20.0) < 1e-12,
          "marcas impresas en la placa intactas (0 dB, 10, 20 dB)");
    double nDef = rangeDbToNorm(PARAM_DEFS[P_RANGE].def);
    CHECK(fabs(nDef - 2.0 / 6.0) < 1e-12, "RANGE de fabrica apunta a la 3a marca");
    CHECK(fabs(rangeNormToDb(nDef) - PARAM_DEFS[P_RANGE].def) < 1e-12,
          "curva angulo<->dB ida y vuelta en el valor de fabrica");
    CHECK(PARAM_DEFS[P_RANGE].def > RANGE_NORM_MIN &&
          PARAM_DEFS[P_RANGE].def < RANGE_NORM_MAX,
          "el valor de fabrica cae DENTRO de la cuena NORM");
    // El centro del arco NORM (media marca a cada lado de la 3a) ha de ser el
    // valor de fabrica, no otro.
    double mid = rangeNormToDb((rangeDbToNorm(RANGE_NORM_MIN) +
                               rangeDbToNorm(RANGE_NORM_MAX)) * 0.5);
    printf("       RANGE fabrica %.2f dB  NORM %.2f..%.2f  angulo %.1f deg"
           "  centro del arco NORM = %.2f dB\n",
           PARAM_DEFS[P_RANGE].def, RANGE_NORM_MIN, RANGE_NORM_MAX,
           -150.0 + 300.0 * nDef, mid);
    CHECK(fabs(mid - PARAM_DEFS[P_RANGE].def) < 0.01,
          "el centro del arco NORM coincide con el valor de fabrica");
  }

  // ---- defaults: tono LF puro transparente
  {
    mkTone(220, 0.5, 0, 0);
    memset(outL, 0, sizeof outL); memset(outR, 0, sizeof outR);
    clap_process_t pr = mkProc(&EMPTYQ);
    CHECK(p->process(p, &pr) == CLAP_PROCESS_CONTINUE, "process (default)");
    CHECK(finiteBuf(outL, N) && finiteBuf(outR, N), "salida finita (default)");
    settle(20);
    double i0 = rms(inL, N), r0 = rms(outL, N);
    printf("       tono 220 Hz: rms in=%.4f out=%.4f\n", i0, r0);
    CHECK(r0 > i0 * 0.95 && r0 < i0 * 1.05, "tono grave puro: transparente (sin GR)");
  }

  // ---- bypass duro: copia exacta
  {
    setParams({{P_BYPASS, 1.0}});
    mkTone(220, 0.5, 6000, 0.3);
    settle(15);
    memset(outL, 0, sizeof outL);
    clap_process_t pr = mkProc(&EMPTYQ);
    p->process(p, &pr);
    double err = 0;
    for (uint32_t i = N / 2; i < N; ++i) err += fabs(outL[i] - inL[i]);
    printf("       bypass: err medio=%.2e\n", err / (N / 2));
    CHECK(err / (N / 2) < 1e-4, "bypass = copia exacta");
    setParams({{P_BYPASS, 0.0}});
  }

  // ---- sibilancia sintetica: HF dominando, range 20 -> reduce el HF
  double hfOut1, hfIn;
  {
    setParams({{P_FREQ, 2500.0}, {P_RANGE, 20.0}, {P_MODE, 0.0}});
    mkTone(220, 0.2, 6000, 0.4);
    settle(40);
    // seguir alimentando y medir en regime estacionario
    memset(outL, 0, sizeof outL);
    clap_process_t pr = mkProc(&EMPTYQ);
    p->process(p, &pr);
    hfIn = goertzel(inL, N, 6000, FS);
    hfOut1 = goertzel(outL, N, 6000, FS);
    printf("       GR modo NORMAL: amplitud 6k in=%.4f out=%.4f (%.1f dB)\n",
           hfIn, hfOut1, 20 * log10(hfOut1 / hfIn + 1e-12));
    if (g_calhook) printf("  info : HF excesivo: %.1f dB (check de magnitud omitido por hook)\n",
                          20 * (hfOut1 > 0 ? std::log10(hfOut1 / hfIn) : 0.0));
    else CHECK(hfOut1 < hfIn * 0.63, "HF excesivo: al menos -4 dB de GR con RANGE 20");
  }

  // ---- RANGE 0: transparente incluso con sibilancia
  {
    setParams({{P_RANGE, 0.0}});
    settle(40);
    memset(outL, 0, sizeof outL);
    clap_process_t pr = mkProc(&EMPTYQ);
    p->process(p, &pr);
    double hfOut0 = goertzel(outL, N, 6000, FS);
    printf("       RANGE 0: amplitud 6k out=%.4f (in=%.4f)\n", hfOut0, hfIn);
    CHECK(hfOut0 > hfIn * 0.95, "RANGE 0 = sin efecto");
  }

  // ---- HF ONLY: respeta los graves mientras atenua el 8k (y al reves:
  // NORMAL atenúa TAMBIEN los graves, porque es banda ancha)
  {
    setParams({{P_RANGE, 20.0}, {P_MODE, 1.0}, {P_FREQ, 2500.0}});
    mkTone(100, 0.2, 8000, 0.5);
    settle(40);
    memset(outL, 0, sizeof outL);
    clap_process_t pr = mkProc(&EMPTYQ);
    p->process(p, &pr);
    double loIn = goertzel(inL, N, 100, FS), loOut = goertzel(outL, N, 100, FS);
    double hiIn = goertzel(inL, N, 8000, FS), hiOut = goertzel(outL, N, 8000, FS);
    printf("       HF ONLY: 100 Hz %+.1f dB, 8k %+.1f dB\n",
           20 * log10(loOut / loIn + 1e-12), 20 * log10(hiOut / hiIn + 1e-12));
    CHECK(loOut > loIn * 0.85 && loOut < loIn * 1.15, "HF ONLY: graves intactos (+/-1.4 dB)");
    if (g_calhook) printf("  info : HF ONLY 8k: %.1f dB (check de magnitud omitido por hook)\n",
                          hiOut > 0 ? 20 * std::log10(hiOut / hiIn) : -999.0);
    else CHECK(hiOut < hiIn * 0.75, "HF ONLY: el 8k si se atenua");

    // mismo sinal en NORMAL: los 100 Hz caen tambien (GR banda ancha)
    setParams({{P_MODE, 0.0}});
    settle(40);
    memset(outL, 0, sizeof outL);
    p->process(p, &pr);
    double loOutN = goertzel(outL, N, 100, FS);
    printf("       NORMAL: 100 Hz %+.1f dB\n", 20 * log10(loOutN / loIn + 1e-12));
    if (g_calhook) printf("  info : NORMAL 100 Hz: %.1f dB (check de magnitud omitido por hook)\n",
                          loOutN > 0 ? 20 * std::log10(loOutN / loIn) : -999.0);
    else CHECK(loOutN < loIn * 0.8, "NORMAL: la GR banda ancha alcanza a los graves");
  }

  // ---- plumbing de params: eventos del host
  {
    g_pushed = 0;
    setParams({{P_FREQ, 4000.0}});
    double v = 0;
    prm->get_value(p, P_FREQ, &v);
    CHECK(v == 4000.0, "param FREQ = 4000 tras evento del host");
    CHECK(g_pushed == 0, "no se re-emiten eventos que envió el host");
  }

  // value_to_text
  char buf[64];
  prm->value_to_text(p, P_FREQ, 2500.0, buf, sizeof buf);
  CHECK(!strcmp(buf, "2.50 kHz"), "value_to_text freq");
  prm->value_to_text(p, P_RANGE, 6.0, buf, sizeof buf);
  CHECK(!strcmp(buf, "6.0 dB"), "value_to_text range");
  prm->value_to_text(p, P_MODE, 1.0, buf, sizeof buf);
  CHECK(!strcmp(buf, "HF ONLY"), "value_to_text mode");
  prm->value_to_text(p, P_BYPASS, 0.0, buf, sizeof buf);
  CHECK(!strcmp(buf, "Active"), "value_to_text bypass");
  double v2 = 0;
  CHECK(prm->text_to_value(p, P_FREQ, "3000", &v2) && v2 == 3000.0, "text_to_value freq");
  CHECK(prm->text_to_value(p, P_MODE, "on", &v2) && v2 == 1.0, "text_to_value mode on");

  // ---- state round-trip
  {
    setParams({{P_FREQ, 3300.0}, {P_RANGE, 12.5}, {P_MODE, 1.0}, {P_BYPASS, 1.0}});
    MemOut mo;
    clap_ostream_t ost = {&mo, mo_write};
    CHECK(stx->save(p, &ost) && mo.s.find("DML-206xqp") == 0, "state.save");
    setParams({{P_FREQ, 900.0}, {P_RANGE, 2.0}, {P_MODE, 0.0}, {P_BYPASS, 0.0}});
    MemIn mi{mo.s.data(), mo.s.size(), 0};
    clap_istream_t ist = {&mi, mi_read};
    CHECK(stx->load(p, &ist), "state.load");
    double v = 0;
    prm->get_value(p, P_FREQ, &v);
    CHECK(v == 3300.0, "FREQ restaurada");
    prm->get_value(p, P_RANGE, &v);
    CHECK(v == 12.5, "RANGE restaurado");
    prm->get_value(p, P_MODE, &v);
    CHECK(v == 1.0, "MODE restaurado");
    prm->get_value(p, P_BYPASS, &v);
    CHECK(v == 1.0, "BYPASS restaurado");
  }

  // ---- GUI PNG offscreen
  auto render = (int (*)(const char *, const double *))dlsym(lib, "dml206xqp_render_png");
  CHECK(render != nullptr, "simbolo dml206xqp_render_png");
  if (render) {
    double shown[4] = {2500, 8, 1, 0};
    CHECK(render("gui_preview.png", shown) == 0, "render gui_preview.png");
    CHECK(render("gui_default.png", nullptr) == 0, "render gui_default.png");
  }

  p->stop_processing(p);
  p->deactivate(p);
  p->destroy(p);
  entry->deinit();
  dlclose(lib);

  printf(g_fail ? "\nRESULTADO: HAY FALLOS\n" : "\nRESULTADO: TODO OK\n");
  return g_fail;
}
