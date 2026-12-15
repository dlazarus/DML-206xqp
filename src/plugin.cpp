// ---------------------------------------------------------------------------
// DML-206xqp — clon funcional del de-esser clasico del que toma su nombre
// interno (902) en formato CLAP (Linux). C++17 + Cairo + X11, sin framework.
// ---------------------------------------------------------------------------
#include <clap/entry.h>
#include <clap/plugin.h>
#include <clap/factory/plugin-factory.h>
#include <clap/host.h>
#include <clap/id.h>
#include <clap/events.h>
#include <clap/audio-buffer.h>
#include <clap/stream.h>
#include <clap/ext/audio-ports.h>
#include <clap/ext/params.h>
#include <clap/ext/gui.h>
#include <clap/ext/state.h>
#include <clap/ext/log.h>

#include "params.h"
#include "dsp.h"
#include "gui.h"
#include "layout.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <mutex>
#include <vector>

static const char *const PLUGIN_FEATURES[] = {
    CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_COMPRESSOR,
    CLAP_PLUGIN_FEATURE_STEREO, nullptr};

static const clap_plugin_descriptor_t PLUGIN_DESC = {
    CLAP_VERSION,
    "com.DML.206xqp",   // id (15-dic: marca DML en mayúsculas)
    "DML-206xqp",       // name
    "DML",              // vendor
    "", "", "",          // url, manual_url, support_url
    DML_VERSION,         // version (macro en layout.h)
    "De-esser inspirado en el clasico modulo de-esser de los 90; no afiliado",
    PLUGIN_FEATURES,
};

struct MyPlugin : UiSink {
  const clap_host_t *host = nullptr;
  const clap_host_params_t *hostParams = nullptr;
  const clap_host_log_t *hostLog = nullptr;

  std::atomic<double> values[P_COUNT];
  double snap[P_COUNT] = {};   // instantanea usada por el hilo de audio

  std::mutex dspM;             // protege dsp_ desde el hilo main (medidores) —
                               // el audio es el unico escritor real
  DeEsserDSP dsp;

  bool running = false;

  std::mutex qm;
  std::vector<std::pair<clap_id, double>> queue; // cambios emitidos por la GUI

  Editor *editor = nullptr;

  MyPlugin() {
    for (int i = 0; i < P_COUNT; ++i) {
      values[i].store(PARAM_DEFS[i].def);
      snap[i] = PARAM_DEFS[i].def;
    }
  }

  void log(const char *m) {
    if (hostLog && hostLog->log)
      hostLog->log(host, CLAP_LOG_PLUGIN_MISBEHAVING, m);
  }

  // ---- UiSink (hilo GUI)
  double value(int id) override { return values[id].load(); }
  double meterGr() override { return dsp.meterDb(); }   // lectura benigna
  bool meterIn() override { return dsp.inPresent(); }

  void setValueFromGui(int id, double v) override {
    values[id].store(v);
    {
      std::lock_guard<std::mutex> g(qm);
      queue.push_back({(clap_id)id, v});
    }
    if (hostParams && hostParams->request_flush)
      hostParams->request_flush(host);
    if (editor) editor->wake();
  }
};

// ---------------------------------------------------------------------------
// clap.audio-processor
// ---------------------------------------------------------------------------
static bool AP_activate(const clap_plugin_t *p, double sr, uint32_t, uint32_t) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  m->dsp.setSampleRate(sr);
  m->dsp.reset();
  return true;
}
static bool AP_start(const clap_plugin_t *p) { ((MyPlugin *)p->plugin_data)->running = true; return true; }
static void AP_stop(const clap_plugin_t *p) { ((MyPlugin *)p->plugin_data)->running = false; }
static void AP_reset(const clap_plugin_t *p) { ((MyPlugin *)p->plugin_data)->dsp.reset(); }

static void emitQueue(const clap_output_events_t *out,
                      std::vector<std::pair<clap_id, double>> &q) {
  if (out && out->try_push) {
    for (auto &it : q) {
      clap_event_param_value_t ev = {};
      ev.header.size = sizeof ev;
      ev.header.type = CLAP_EVENT_PARAM_VALUE;
      ev.header.time = 0;
      ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
      ev.header.flags = CLAP_EVENT_IS_LIVE;
      ev.param_id = it.first;
      ev.cookie = nullptr;
      ev.note_id = -1;
      ev.port_index = -1;
      ev.channel = -1;
      ev.key = -1;
      ev.value = it.second;
      out->try_push(out, &ev.header);
    }
  }
  q.clear();
}

static clap_process_status AP_process(const clap_plugin_t *p, const clap_process_t *pr) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;

  // 1) Eventos de parametro entrantes (automatizacion del host)
  const clap_input_events_t *in = pr->in_events;
  if (in) {
    uint32_t n = in->size(in);
    for (uint32_t i = 0; i < n; ++i) {
      const clap_event_header_t *h = in->get(in, i);
      if (!h) continue;
      if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE) {
        const clap_event_param_value_t *ev = (const clap_event_param_value_t *)h;
        if (ev->param_id < P_COUNT) m->values[ev->param_id].store(ev->value);
      }
    }
  }

  // 2) Cambios hechos por la GUI -> cola de salida del host
  {
    std::lock_guard<std::mutex> g(m->qm);
    if (!m->queue.empty())
      emitQueue(pr->out_events, m->queue);
  }

  // 3) Snapshot de params para el hilo de audio
  for (int i = 0; i < P_COUNT; ++i) m->snap[i] = m->values[i].load();

  // 4) Audio: puerto 0 = stereo principal, entrada y salida
  if (pr->audio_outputs_count == 0 || !pr->audio_outputs) return CLAP_PROCESS_CONTINUE;
  clap_audio_buffer_t &outB = pr->audio_outputs[0];
  uint32_t nch = outB.channel_count;
  if (nch > 2) nch = 2;

  float *chanIn[2] = {nullptr, nullptr};
  if (pr->audio_inputs_count > 0 && pr->audio_inputs && pr->audio_inputs[0].data32) {
    const clap_audio_buffer_t &inB = pr->audio_inputs[0];
    chanIn[0] = inB.data32[0];
    chanIn[1] = inB.channel_count > 1 ? inB.data32[1] : inB.data32[0];
  } else {
    chanIn[0] = outB.data32[0];
    chanIn[1] = nch > 1 ? outB.data32[1] : outB.data32[0];
  }

  m->dsp.processBlock(chanIn, outB.data32, pr->frames_count, (int)nch,
                      m->snap[P_FREQ], m->snap[P_RANGE],
                      m->snap[P_MODE] > 0.5, m->snap[P_BYPASS] > 0.5);
  return CLAP_PROCESS_CONTINUE;
}

// ---------------------------------------------------------------------------
// clap.audio-ports
// ---------------------------------------------------------------------------
static uint32_t AP_num(const clap_plugin_t *, bool) { return 1; }
static bool AP_portInfo(const clap_plugin_t *, uint32_t index, bool /*isInput*/,
                        clap_audio_port_info_t *info) {
  if (index > 0 || !info) return false;
  memset(info, 0, sizeof *info);
  info->id = 0;
  snprintf(info->name, sizeof info->name, "Stereo");
  info->flags = CLAP_AUDIO_PORT_IS_MAIN;
  info->channel_count = 2;
  info->port_type = nullptr;
  info->in_place_pair = CLAP_INVALID_ID;
  return true;
}
static const clap_plugin_audio_ports_t AUDIO_PORTS = {
    /*count*/ AP_num, /*get*/ AP_portInfo,
};

// ---------------------------------------------------------------------------
// clap.params
// ---------------------------------------------------------------------------
static uint32_t PR_count(const clap_plugin_t *) { return P_COUNT; }

static bool PR_getInfo(const clap_plugin_t *, uint32_t index, clap_param_info_t *info) {
  if (index >= P_COUNT || !info) return false;
  memset(info, 0, sizeof *info);
  info->id = index;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE;
  if (PARAM_DEFS[index].stepped) info->flags |= CLAP_PARAM_IS_STEPPED;
  snprintf(info->name, sizeof info->name, "%s", PARAM_DEFS[index].name);
  info->min_value = PARAM_DEFS[index].min;
  info->max_value = PARAM_DEFS[index].max;
  info->default_value = PARAM_DEFS[index].def;
  return true;
}

static bool PR_getValue(const clap_plugin_t *p, clap_id id, double *out) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (id >= P_COUNT || !out) return false;
  *out = m->values[id].load();
  return true;
}

static bool PR_valueToText(const clap_plugin_t *, clap_id id, double v, char *buf, uint32_t cap) {
  if (id >= P_COUNT || !buf || cap == 0) return false;
  switch (id) {
    case P_FREQ:
      if (v >= 1000) snprintf(buf, cap, "%.2f kHz", v / 1000.0);
      else snprintf(buf, cap, "%.0f Hz", v);
      break;
    case P_RANGE: snprintf(buf, cap, "%.1f dB", v); break;
    case P_MODE: snprintf(buf, cap, "%s", v > 0.5 ? "HF ONLY" : "Normal"); break;
    case P_BYPASS: snprintf(buf, cap, "%s", v > 0.5 ? "Bypass" : "Active"); break;
    default: return false;
  }
  return true;
}

static bool PR_textToValue(const clap_plugin_t *, clap_id id, const char *text, double *out) {
  if (id >= P_COUNT || !text || !out) return false;
  if (id == P_MODE || id == P_BYPASS) {
    if (!strcasecmp(text, "on") || !strcasecmp(text, "true") || !strcmp(text, "1")) { *out = 1; return true; }
    if (!strcasecmp(text, "off") || !strcasecmp(text, "false") || !strcmp(text, "0")) { *out = 0; return true; }
  }
  double v;
  if (sscanf(text, "%lf", &v) != 1) return false;
  const ParamDef &d = PARAM_DEFS[id];
  if (v < d.min || v > d.max) return false;
  *out = v;
  return true;
}

static void PR_flush(const clap_plugin_t *p, const clap_input_events_t * /*in*/,
                     const clap_output_events_t *out) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  std::lock_guard<std::mutex> g(m->qm);
  emitQueue(out, m->queue);
  if (m->editor) m->editor->wake();
}

static const clap_plugin_params_t PARAMS = {
    /*count*/ PR_count,
    /*get_info*/ PR_getInfo,
    /*get_value*/ PR_getValue,
    /*value_to_text*/ PR_valueToText,
    /*text_to_value*/ PR_textToValue,
    /*flush*/ PR_flush,
};

// ---------------------------------------------------------------------------
// clap.state (texto "DML-206xqp <v0> <v1> <v2> <v3>"; lectura acepta el legado "dml206xqp")
// ---------------------------------------------------------------------------
static bool ST_save(const clap_plugin_t *p, const clap_ostream_t *st) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  const char *tag = "DML-206xqp";
  if (st->write(st, tag, 10) != 10) return false;
  char buf[128];
  for (int i = 0; i < P_COUNT; ++i) {
    int n = snprintf(buf, sizeof buf, " %.9g", m->values[i].load());
    if (n <= 0 || st->write(st, buf, (uint64_t)n) != n) return false;
  }
  if (st->write(st, "\n", 1) != 1) return false;
  return true;
}
static bool ST_load(const clap_plugin_t *p, const clap_istream_t *st) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  char buf[256];
  size_t off = 0;
  while (off < sizeof buf - 1) {
    int64_t r = st->read(st, buf + off, sizeof buf - 1 - off);
    if (r <= 0) break;
    off += (size_t)r;
  }
  buf[off] = 0;
  double v[P_COUNT];
  for (int i = 0; i < P_COUNT; ++i) v[i] = PARAM_DEFS[i].def;
  const char *s;
  if (strncmp(buf, "DML-206xqp", 10) == 0) s = buf + 10;        // tag nuevo (15-dic)
  else if (strncmp(buf, "dml206xqp", 9) == 0) s = buf + 9;      // legado pre-15-dic
  else return false;
  int got = 0;
  while (got < P_COUNT) {
    while (*s == ' ' || *s == '\t') s++;
    if (!*s || *s == '\n') break;
    char *end;
    double d = strtod(s, &end);
    if (end == s) break;
    v[got++] = d;
    s = end;
  }
  if (got < 1) return false;
  for (int i = 0; i < P_COUNT; ++i) {
    m->values[i].store(v[i]);
    m->snap[i] = v[i];
  }
  if (m->editor) m->editor->wake();
  return true;
}
static const clap_plugin_state_t STATE = {
    /*save*/ ST_save, /*load*/ ST_load,
};

// ---------------------------------------------------------------------------
// clap.gui (x11)
// ---------------------------------------------------------------------------
static bool G_isApi(const clap_plugin_t *, const char *api, bool /*floating*/) {
  return api && !strcmp(api, CLAP_WINDOW_API_X11);
}
static bool G_pref(const clap_plugin_t *, const char **api, bool *floating) {
  *api = CLAP_WINDOW_API_X11;
  *floating = false;
  return true;
}
static bool G_create(const clap_plugin_t *p, const char *api, bool floating) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (!api || strcmp(api, CLAP_WINDOW_API_X11) != 0) return false;
  if (m->editor) return false;
  m->editor = Editor::create(m, floating);
  if (!m->editor) {
    m->log("DML-206xqp: no se pudo abrir la conexion X11");
    return false;
  }
  return true;
}
static void G_destroy(const clap_plugin_t *p) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (m->editor) { m->editor->destroy(); m->editor = nullptr; }
}
static bool G_getSize(const clap_plugin_t *, uint32_t *w, uint32_t *h) {
  *w = WIN_W; *h = WIN_H;
  return true;
}
static bool G_setParent(const clap_plugin_t *p, const clap_window_t *win) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (!m->editor || !win || strcmp(win->api, CLAP_WINDOW_API_X11) != 0) return false;
  return m->editor->setParent((unsigned long)win->x11);
}
static bool G_setTransient(const clap_plugin_t *p, const clap_window_t *win) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (!m->editor || !win || strcmp(win->api, CLAP_WINDOW_API_X11) != 0) return false;
  m->editor->setTransient((unsigned long)win->x11);
  return true;
}
static bool G_show(const clap_plugin_t *p) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (!m->editor) return false;
  m->editor->show();
  return true;
}
static bool G_hide(const clap_plugin_t *p) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (!m->editor) return false;
  m->editor->hide();
  return true;
}
static const clap_plugin_gui_t GUI = {
    /*is_api_supported*/ G_isApi,
    /*get_preferred_api*/ G_pref,
    /*create*/ G_create,
    /*destroy*/ G_destroy,
    /*set_scale*/ nullptr,
    /*get_size*/ G_getSize,
    /*can_resize*/ nullptr,
    /*get_resize_hints*/ nullptr,
    /*adjust_size*/ nullptr,
    /*set_size*/ nullptr,
    /*set_parent*/ G_setParent,
    /*set_transient*/ G_setTransient,
    /*suggest_title*/ nullptr,
    /*show*/ G_show,
    /*hide*/ G_hide,
};

// ---------------------------------------------------------------------------
// clap_plugin
// ---------------------------------------------------------------------------
static bool PL_init(const clap_plugin_t *p) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (m->host && m->host->get_extension) {
    m->hostParams = (const clap_host_params_t *)m->host->get_extension(m->host, CLAP_EXT_PARAMS);
    m->hostLog = (const clap_host_log_t *)m->host->get_extension(m->host, CLAP_EXT_LOG);
  }
  return true;
}
static void PL_destroy(const clap_plugin_t *p) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (m->editor) { m->editor->destroy(); m->editor = nullptr; }
  delete m;
}
static void PL_deactivate(const clap_plugin_t *p) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (m->editor) m->editor->wake();
}
static void PL_onMainThread(const clap_plugin_t *p) {
  MyPlugin *m = (MyPlugin *)p->plugin_data;
  if (m->editor) m->editor->wake();
}
static const void *PL_getExt(const clap_plugin_t *, const char *id) {
  if (!strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &AUDIO_PORTS;
  if (!strcmp(id, CLAP_EXT_PARAMS)) return &PARAMS;
  if (!strcmp(id, CLAP_EXT_STATE)) return &STATE;
  if (!strcmp(id, CLAP_EXT_GUI)) return &GUI;
  return nullptr;
}

static const clap_plugin_t PLUGIN = {
    /*desc*/ &PLUGIN_DESC,
    /*plugin_data*/ nullptr,
    /*init*/ PL_init,
    /*destroy*/ PL_destroy,
    /*activate*/ AP_activate,
    /*deactivate*/ PL_deactivate,
    /*start_processing*/ AP_start,
    /*stop_processing*/ AP_stop,
    /*reset*/ AP_reset,
    /*process*/ AP_process,
    /*get_extension*/ PL_getExt,
    /*on_main_thread*/ PL_onMainThread,
};

// ---------------------------------------------------------------------------
// factory + entry
// ---------------------------------------------------------------------------
static uint32_t F_count(const clap_plugin_factory_t *) { return 1; }
static const clap_plugin_descriptor_t *F_desc(const clap_plugin_factory_t *, uint32_t i) {
  return i == 0 ? &PLUGIN_DESC : nullptr;
}
static const clap_plugin_t *F_create(const clap_plugin_factory_t *, const clap_host_t *host,
                                     const char *pluginId) {
  if (strcmp(pluginId, PLUGIN_DESC.id) != 0) return nullptr;
  MyPlugin *m = new MyPlugin();
  m->host = host;
  clap_plugin_t *p = new clap_plugin_t(PLUGIN);
  p->plugin_data = m;
  return p;
}
static const clap_plugin_factory_t FACTORY = {F_count, F_desc, F_create};

static bool E_init(const char *) { return true; }
static void E_deinit() {}
static const void *E_getFactory(const char *id) {
  return !strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? &FACTORY : nullptr;
}

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
    CLAP_VERSION, E_init, E_deinit, E_getFactory,
};
