// ---------------------------------------------------------------------------
// DML-206xqp — GUI hibrida (metodo en docs/GUI-METHOD.md):
//   * placa de fondo = PNG exportada del mockup HTML (src/assets/plate.png,
//     incrustada en el binario vía build/plate_png.h generado por CMake);
//   * lo dinamico (LEDs, botones, punteros de mando, lecturas) se pinta en
//     vector sobre la placa.
// Editor X11 con el mismo patron que DML 1073 (doble buffer, coalescedo de
// motions, reparent para REAPER/Bitwig).
// ---------------------------------------------------------------------------
#include "gui.h"
#include "layout.h"

#include <cairo/cairo.h>
#include <cairo/cairo-xlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>

#if __has_include("plate_png.h")
#  include "plate_png.h"
#else
static const unsigned char g_plate_png[1] = {0};
static const unsigned g_plate_png_len = 0;
#endif

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <poll.h>
#include <thread>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define EXPORT __attribute__((visibility("default")))

namespace {

// Paleta de los widgets dinamicos (los tokens del fondo viven en la placa)
const double COL_TEXT[3] = {0.851, 0.843, 0.812};   // --scr
const double COL_DIM[3]  = {0.561, 0.553, 0.525};   // --scr-dim

void setRgb(cairo_t *cr, const double c[3]) { cairo_set_source_rgb(cr, c[0], c[1], c[2]); }

void text(cairo_t *cr, const char *s, double x, double y, double size,
          const double col[3], bool center = false) {
  cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size(cr, size);
  if (center) {
    cairo_text_extents_t te;
    cairo_text_extents(cr, s, &te);
    x -= te.width / 2 + te.x_bearing;
  }
  setRgb(cr, col);
  cairo_move_to(cr, x, y);
  cairo_show_text(cr, s);
}

// ---- placa (PNG incrustado, decodificado y cacheado una vez) ----
cairo_surface_t *plate_surface() {
  static cairo_surface_t *s = nullptr;
  static bool tried = false;
  if (!tried) {
    tried = true;
    struct Ctx { const unsigned char *p; size_t n, off; } ctx = {g_plate_png, g_plate_png_len, 0};
    auto readCb = [](void *cl, unsigned char *d, unsigned int len) -> cairo_status_t {
      Ctx *c = (Ctx *)cl;
      if (c->off + len > c->n) return CAIRO_STATUS_READ_ERROR;
      memcpy(d, c->p + c->off, len); c->off += len;
      return CAIRO_STATUS_SUCCESS;
    };
    if (g_plate_png_len > 8) {
      s = cairo_image_surface_create_from_png_stream(readCb, &ctx);
      if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s); s = nullptr;
      }
    }
  }
  return s;
}

// ---- LED con glow ----
void drawLed(cairo_t *cr, double x, double y, double r, bool on) {
  if (on) {
    cairo_pattern_t *g = cairo_pattern_create_radial(x - r*0.3, y - r*0.35, r*0.1, x, y, r*2.2);
    cairo_pattern_add_color_stop_rgba(g, 0.0, 1, 0.35, 0.28, 0.55);
    cairo_pattern_add_color_stop_rgba(g, 1.0, 1, 0.15, 0.10, 0.0);
    cairo_set_source(cr, g);
    cairo_arc(cr, x, y, r*2.2, 0, 2*M_PI); cairo_fill(cr);
    cairo_pattern_destroy(g);
  }
  cairo_new_path(cr);
  cairo_pattern_t *g = cairo_pattern_create_radial(x - r*0.32, y - r*0.36, r*0.1, x, y, r);
  if (on) {
    cairo_pattern_add_color_stop_rgb(g, 0.00, 1.00, 0.70, 0.64);
    cairo_pattern_add_color_stop_rgb(g, 0.45, 1.00, 0.14, 0.09);
    cairo_pattern_add_color_stop_rgb(g, 1.00, 0.61, 0.06, 0.02);
  } else {
    cairo_pattern_add_color_stop_rgb(g, 0.00, 0.54, 0.16, 0.13);
    cairo_pattern_add_color_stop_rgb(g, 0.55, 0.39, 0.09, 0.06);
    cairo_pattern_add_color_stop_rgb(g, 1.00, 0.24, 0.05, 0.03);
  }
  cairo_set_source(cr, g);
  cairo_arc(cr, x, y, r, 0, 2*M_PI); cairo_fill(cr);
  cairo_pattern_destroy(g);
}

// ---- boton redondo con dos estados (dos "dibujos": suelto/apretado) ----
// igual que el mockup: suelto = cupula con luz arriba y sombra proyectada;
// apretado = aro oscurecido, copa bajada 3px y luz invertida.
void drawButton(cairo_t *cr, double cx, double cy, double r, bool pressed, bool jack) {
  // aro exterior
  {
    cairo_pattern_t *g = cairo_pattern_create_radial(cx, cy - r*0.25, r*0.2, cx, cy, r);
    double f = pressed ? 0.55 : 1.0;
    cairo_pattern_add_color_stop_rgb(g, 0.0, 0.30*f, 0.31*f, 0.34*f);
    cairo_pattern_add_color_stop_rgb(g, 1.0, 0.15*f, 0.155*f, 0.17*f);
    cairo_set_source(cr, g);
    cairo_arc(cr, cx, cy, r, 0, 2*M_PI); cairo_fill(cr);
    cairo_pattern_destroy(g);
  }
  double r2 = r * (jack ? 0.80 : 0.82);
  double cy2 = cy + (pressed ? r*0.045 : 0);
  cairo_pattern_t *g;
  if (jack) {
    // el IN del aparato es un jack de escucha: hoyo negro con aro metalico
    g = cairo_pattern_create_radial(cx, cy2 - r2*0.15, r2*0.25, cx, cy2, r2);
    if (pressed) {
      cairo_pattern_add_color_stop_rgb(g, 0.00, 0.0, 0.0, 0.0);
      cairo_pattern_add_color_stop_rgb(g, 0.70, 0.06, 0.07, 0.08);
      cairo_pattern_add_color_stop_rgb(g, 1.00, 0.14, 0.15, 0.16);
    } else {
      cairo_pattern_add_color_stop_rgb(g, 0.00, 0.0, 0.0, 0.0);
      cairo_pattern_add_color_stop_rgb(g, 0.62, 0.10, 0.11, 0.125);
      cairo_pattern_add_color_stop_rgb(g, 1.00, 0.24, 0.25, 0.27);
    }
  } else if (pressed) {
    g = cairo_pattern_create_radial(cx, cy2 + r2*0.35, r2*0.15, cx, cy2, r2);
    cairo_pattern_add_color_stop_rgb(g, 0.00, 0.23, 0.24, 0.27);
    cairo_pattern_add_color_stop_rgb(g, 1.00, 0.04, 0.045, 0.05);
  } else {
    g = cairo_pattern_create_radial(cx, cy2 - r2*0.42, r2*0.10, cx, cy2, r2*1.05);
    cairo_pattern_add_color_stop_rgb(g, 0.00, 0.52, 0.53, 0.56);
    cairo_pattern_add_color_stop_rgb(g, 0.45, 0.30, 0.31, 0.34);
    cairo_pattern_add_color_stop_rgb(g, 1.00, 0.11, 0.115, 0.13);
  }
  cairo_set_source(cr, g);
  cairo_arc(cr, cx, cy2, r2, 0, 2*M_PI); cairo_fill(cr);
  cairo_pattern_destroy(g);
  // brillo superior solo en suelto
  if (!pressed && !jack) {
    cairo_new_path(cr);
    cairo_set_line_width(cr, r*0.07);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.16);
    cairo_arc(cr, cx, cy2, r2*0.72, -2.3, -0.85);
    cairo_stroke(cr);
  }
}

// ---- punteros de mando (el cuerpo esta en la placa; aqui solo gira la marca)
void drawPointer(cairo_t *cr, const KnobUI &k, double angleDeg) {
  double a = (angleDeg - 90) * M_PI / 180.0;
  double ux = cos(a), uy = sin(a);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
  if (k.style == 0) {
    // FREQ: marca corta clara en el borde de la copa
    cairo_set_line_width(cr, 8);
    cairo_set_source_rgb(cr, 0.81, 0.815, 0.83);
    cairo_move_to(cr, k.cx + 35*ux, k.cy + 35*uy);
    cairo_line_to(cr, k.cx + 57*ux, k.cy + 57*uy);
    cairo_stroke(cr);
  } else {
    // RANGE: linea blanca casi del centro al borde (como en la foto)
    cairo_set_line_width(cr, 9);
    cairo_set_source_rgb(cr, 0.957, 0.949, 0.918);
    cairo_move_to(cr, k.cx - 11*ux, k.cy - 11*uy);
    cairo_line_to(cr, k.cx + 59*ux, k.cy + 59*uy);
    cairo_stroke(cr);
  }
}

double freqNorm(double hz) {
  return (std::log(hz) - std::log(800.0)) / (std::log(8000.0) - std::log(800.0));
}
double freqFromNorm(double n) {
  if (n < 0) n = 0; if (n > 1) n = 1;
  return std::exp(std::log(800.0) + n * (std::log(8000.0) - std::log(800.0)));
}

} // namespace

// pinta en UNIDADES DE DISENO (400x1400): el llamador aplica el escala
void paint_ui(cairo_t *cr, const double v[P_COUNT], double grDb, bool inPresent) {
  // placa de fondo (o color plano si el PNG no estuviera incrustado)
  cairo_surface_t *plate = plate_surface();
  if (plate) {
    cairo_save(cr);
    cairo_scale(cr, DESIGN_W / cairo_image_surface_get_width(plate),
                    DESIGN_H / cairo_image_surface_get_height(plate));
    cairo_set_source_surface(cr, plate, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);
  } else {
    cairo_set_source_rgb(cr, 0.098, 0.102, 0.117);
    cairo_paint(cr);
  }

  // columna GAIN REDUCTION
  for (int i = 0; i < LED_N; ++i)
    drawLed(cr, LED_CX, LED_CY0 + i * LED_DY, LED_R, v[P_BYPASS] < 0.5 && grDb <= -LED_DB[i]);

  // luces IN y HF ONLY
  drawLed(cr, IN_LED_CX, IN_LED_CY, SML_LED_R, inPresent && v[P_BYPASS] < 0.5);
  drawLed(cr, HF_LED_CX, HF_LED_CY, SML_LED_R, v[P_MODE] > 0.5 && v[P_BYPASS] < 0.5);

  // botones: IN (bypass) y MODE
  drawButton(cr, IN_BTN_CX, IN_BTN_CY, IN_BTN_R, v[P_BYPASS] > 0.5, true);
  drawButton(cr, MODE_CX, MODE_CY, MODE_R, v[P_MODE] > 0.5, false);

  // punteros
  drawPointer(cr, KNOBS[0], knobAngle(freqNorm(v[P_FREQ])));
  drawPointer(cr, KNOBS[1], knobAngle(v[P_RANGE] / 20.0));

  // lecturas de valor
  { char b[24]; double f = v[P_FREQ];
    if (f >= 1000) snprintf(b, sizeof b, "%.2f kHz", f / 1000.0);
    else snprintf(b, sizeof b, "%.0f Hz", f);
    text(cr, b, VAL_X, FVAL_Y, VAL_SIZE, COL_DIM, true); }
  { char b[24]; snprintf(b, sizeof b, "%.1f dB", v[P_RANGE]);
    text(cr, b, VAL_X, RVAL_Y, VAL_SIZE, COL_DIM, true); }
}

// ---------------------------------------------------------------------------
// render PNG standalone (lo usa el mini-host): salida a tamano de diseno
// 400x1400 para poder compararla pixel a pixel con capturas del mockup
// ---------------------------------------------------------------------------
extern "C" EXPORT int dml206xqp_render_png(const char *path, const double *v) {
  double vals[P_COUNT];
  for (int i = 0; i < P_COUNT; ++i) vals[i] = v ? v[i] : PARAM_DEFS[i].def;
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)DESIGN_W, (int)DESIGN_H);
  cairo_t *cr = cairo_create(s);
  paint_ui(cr, vals, v ? -8.0 : 0.0, true);
  cairo_destroy(cr);
  int st = cairo_surface_write_to_png(s, path);
  cairo_surface_destroy(s);
  return st == CAIRO_STATUS_SUCCESS ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Editor X11 (mismo patron que DML 1073)
// ---------------------------------------------------------------------------
struct Editor::Impl {
  UiSink *sink = nullptr;
  bool floating = false;
  Display *dpy = nullptr;
  int scr = 0;
  Window win = 0;
  cairo_surface_t *surf = nullptr;
  cairo_surface_t *buf = nullptr;
  std::atomic<bool> running{false};
  std::thread th;
  Atom atomRedraw = 0, atomDelete = 0;

  int dragKnob = -1;
  double dragStartY = 0, dragStartN = 0;   // normalizado 0..1
  unsigned long lastPressMs = 0;
  int lastPressKnob = -1;
  bool needPaint = false;
  long long lastPaintMs = 0;

  double val(int i) { return sink->value(i); }
  void setVal(int i, double v) {
    const ParamDef &d = PARAM_DEFS[i];
    if (d.stepped) v = v > 0.5 ? d.max : d.min;
    else { if (v < d.min) v = d.min; if (v > d.max) v = d.max; }
    sink->setValueFromGui(i, v);
  }

  double norm(int pid) {
    if (pid == P_FREQ) return freqNorm(val(P_FREQ));
    return (val(pid) - PARAM_DEFS[pid].min) / (PARAM_DEFS[pid].max - PARAM_DEFS[pid].min);
  }
  void setNorm(int pid, double n) {
    if (n < 0) n = 0; if (n > 1) n = 1;
    if (pid == P_FREQ) setVal(P_FREQ, freqFromNorm(n));
    else setVal(pid, PARAM_DEFS[pid].min + n * (PARAM_DEFS[pid].max - PARAM_DEFS[pid].min));
  }

  int hitKnob(double x, double y) {
    for (int i = 0; i < 2; ++i) {
      double dx = x - KNOBS[i].cx, dy = y - KNOBS[i].cy;
      double rr = KNOBS[i].r + 8;
      if (dx * dx + dy * dy <= rr * rr) return i;
    }
    return -1;
  }
  static bool inCircle(double x, double y, double cx, double cy, double r) {
    double dx = x - cx, dy = y - cy; return dx*dx + dy*dy <= r*r;
  }

  unsigned long nowMs() {
    return (unsigned long)(std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count());
  }

  void paint() {
    if (!surf || !buf) return;
    double v[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) v[i] = val(i);
    double gr = sink->meterGr();
    bool in = sink->meterIn();
    XLockDisplay(dpy);
    cairo_t *cb = cairo_create(buf);
    cairo_scale(cb, UI_SCALE, UI_SCALE);
    paint_ui(cb, v, gr, in);
    cairo_destroy(cb);
    cairo_surface_flush(buf);
    cairo_t *cw = cairo_create(surf);
    cairo_set_source_surface(cw, buf, 0, 0);
    cairo_paint(cw);
    cairo_destroy(cw);
    cairo_surface_flush(surf);
    XFlush(dpy);
    XUnlockDisplay(dpy);
    lastPaintMs = (long long)nowMs();
  }

  void onButton(double x, double y, int button, bool press) {
    x /= UI_SCALE; y /= UI_SCALE;
    if (button == 4 || button == 5) {
      if (!press) return;
      int k = hitKnob(x, y);
      if (k < 0) return;
      int pid = KNOBS[k].param;
      double dir = button == 4 ? 1.0 : -1.0;
      setNorm(pid, norm(pid) + dir * 0.02);
      paint();
      return;
    }
    if (button != 1) return;
    if (press) {
      unsigned long t = nowMs();
      int k = hitKnob(x, y);
      if (k >= 0) {
        if (k == lastPressKnob && t - lastPressMs < 350) {
          setVal(KNOBS[k].param, PARAM_DEFS[KNOBS[k].param].def);
          lastPressKnob = -1;
          paint();
          return;
        }
        lastPressKnob = k; lastPressMs = t;
        dragKnob = k;
        dragStartY = y; dragStartN = norm(KNOBS[k].param);
        return;
      }
      if (inCircle(x, y, MODE_CX, MODE_CY, MODE_R + 6)) {
        setVal(P_MODE, val(P_MODE) > 0.5 ? 0 : 1);
        paint(); return;
      }
      if (inCircle(x, y, IN_BTN_CX, IN_BTN_CY, IN_BTN_R + 6)) {   // IN/OUT
        setVal(P_BYPASS, val(P_BYPASS) > 0.5 ? 0 : 1);
        paint(); return;
      }
    } else {
      dragKnob = -1;
    }
  }

  void onMotion(double x, double y) {
    x /= UI_SCALE; y /= UI_SCALE;
    if (dragKnob < 0) return;
    int pid = KNOBS[dragKnob].param;
    double dy = dragStartY - y;
    setNorm(pid, dragStartN + dy / 480.0);   // 480 px de diseno = recorrido
    needPaint = true;
  }

  void loop() {
    pollfd pf; pf.fd = ConnectionNumber(dpy); pf.events = POLLIN;
    while (running.load()) {
      int pr = poll(&pf, 1, 60);
      (void)pr;
      XLockDisplay(dpy);
      while (XPending(dpy)) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        XUnlockDisplay(dpy);
        bool repaint = false;
        switch (ev.type) {
          case Expose:
            if (ev.xexpose.window == win && ev.xexpose.count == 0) repaint = true;
            break;
          case ClientMessage:
            if (ev.xclient.window == win) {
              if ((Atom)ev.xclient.data.l[0] == atomRedraw) repaint = true;
              else if ((Atom)ev.xclient.data.l[0] == atomDelete) running = false;
            }
            break;
          case ButtonPress:
            if (ev.xbutton.window == win) onButton(ev.xbutton.x, ev.xbutton.y, ev.xbutton.button, true);
            break;
          case ButtonRelease:
            if (ev.xbutton.window == win) onButton(ev.xbutton.x, ev.xbutton.y, ev.xbutton.button, false);
            break;
          case MotionNotify:
            if (ev.xmotion.window == win) {
              while (XPending(dpy)) {
                XEvent peek;
                XPeekEvent(dpy, &peek);
                if (peek.type != MotionNotify || peek.xmotion.window != win) break;
                XNextEvent(dpy, &ev);
              }
              onMotion(ev.xmotion.x, ev.xmotion.y);
            }
            break;
          case ConfigureNotify:
            repaint = true;
            break;
          default: break;
        }
        if (repaint) paint();
        XLockDisplay(dpy);
      }
      XUnlockDisplay(dpy);
      if (needPaint) { needPaint = false; paint(); }
      // refresco lento para los LEDs del medidor
      if (nowMs() - lastPaintMs > 33) paint();
    }
  }
};

Editor *Editor::create(UiSink *sink, bool floating) {
  static std::once_flag itOnce;
  std::call_once(itOnce, [] { XInitThreads(); });

  Display *dpy = XOpenDisplay(nullptr);
  if (!dpy) return nullptr;

  Impl *im = new Impl();
  im->sink = sink;
  im->floating = floating;
  im->dpy = dpy;
  im->scr = DefaultScreen(dpy);

  im->atomRedraw = XInternAtom(dpy, "DML_REDRAW", False);
  im->atomDelete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);

  XSetWindowAttributes at = {};
  XColor bgc = {};
  bgc.red = 0x19 * 257; bgc.green = 0x1A * 257; bgc.blue = 0x1E * 257;
  XAllocColor(dpy, DefaultColormap(dpy, im->scr), &bgc);
  at.background_pixel = bgc.pixel;
  at.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask |
                  PointerMotionMask | StructureNotifyMask | FocusChangeMask;
  Window w = XCreateWindow(dpy, RootWindow(dpy, im->scr), 0, 0, WIN_W, WIN_H, 0,
                           DefaultDepth(dpy, im->scr), InputOutput,
                           DefaultVisual(dpy, im->scr),
                           CWBackPixel | CWEventMask, &at);
  im->win = w;

  if (floating) {
    XStoreName(dpy, w, "DML-206xqp");
    XSetWMProtocols(dpy, w, &im->atomDelete, 1);
  } else {
    Atom ei = XInternAtom(dpy, "_XEMBED_INFO", False);
    long info[2] = {0, 0};
    XChangeProperty(dpy, w, ei, ei, 32, PropModeReplace, (unsigned char *)info, 2);
    XSizeHints sh = {};
    sh.flags = PMinSize | PMaxSize;
    sh.min_width = sh.max_width = WIN_W;
    sh.min_height = sh.max_height = WIN_H;
    XSetWMNormalHints(dpy, w, &sh);
  }

  im->surf = cairo_xlib_surface_create(dpy, w, DefaultVisual(dpy, im->scr), WIN_W, WIN_H);
  im->buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, WIN_W, WIN_H);

  im->running = true;
  im->th = std::thread([im] { im->loop(); });

  return new Editor(im);
}

void Editor::destroy() {
  Impl *im = impl;
  if (!im) return;
  im->running = false;
  if (im->th.joinable()) im->th.join();
  if (im->buf) cairo_surface_destroy(im->buf);
  if (im->surf) cairo_surface_destroy(im->surf);
  if (im->win) XDestroyWindow(im->dpy, im->win);
  if (im->dpy) XCloseDisplay(im->dpy);
  delete im;
  delete this;
}

bool Editor::setParent(unsigned long xid) {
  XLockDisplay(impl->dpy);
  XReparentWindow(impl->dpy, impl->win, (Window)xid, 0, 0);
  XFlush(impl->dpy);
  XUnlockDisplay(impl->dpy);
  wake();
  return true;
}

void Editor::setTransient(unsigned long xid) {
  XLockDisplay(impl->dpy);
  Window w = (Window)xid;
  Atom a = XInternAtom(impl->dpy, "WM_TRANSIENT_FOR", False);
  XChangeProperty(impl->dpy, impl->win, a, XA_WINDOW, 32, PropModeReplace,
                  (unsigned char *)&w, 1);
  XUnlockDisplay(impl->dpy);
}

void Editor::show() {
  XLockDisplay(impl->dpy);
  XMapRaised(impl->dpy, impl->win);
  XFlush(impl->dpy);
  XUnlockDisplay(impl->dpy);
  wake();
}

void Editor::hide() {
  XLockDisplay(impl->dpy);
  XUnmapWindow(impl->dpy, impl->win);
  XFlush(impl->dpy);
  XUnlockDisplay(impl->dpy);
}

void Editor::wake() {
  if (!impl || !impl->dpy) return;
  XLockDisplay(impl->dpy);
  XEvent ev = {};
  ev.xclient.type = ClientMessage;
  ev.xclient.window = impl->win;
  ev.xclient.message_type = impl->atomRedraw;
  ev.xclient.format = 32;
  ev.xclient.data.l[0] = (long)impl->atomRedraw;
  XSendEvent(impl->dpy, impl->win, False, 0, &ev);
  XUnlockDisplay(impl->dpy);
}
