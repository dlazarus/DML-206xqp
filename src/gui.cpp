// ---------------------------------------------------------------------------
// DML-206xqp — GUI (esqueleto vectorial provisional)
//
// Fase mockup: este frontal es funcional pero "feo a proposito". Al congelar
// el mockup HTML entrara la placa exportada (metodo hibrido documentado en
// docs/GUI-METHOD.md) y los widgets se retocaran contra el diseño.
// ---------------------------------------------------------------------------
#include "gui.h"
#include "layout.h"

#include <cairo/cairo.h>
#include <cairo/cairo-xlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>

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

// Paleta provisional (los tokens definitivos vendran del mockup: theme.h)
const double COL_BG[3]     = {0.10, 0.10, 0.11};
const double COL_TEXT[3]   = {0.92, 0.92, 0.92};
const double COL_DIM[3]    = {0.55, 0.55, 0.58};
const double COL_LED_OFF[3]= {0.45, 0.06, 0.06};
const double COL_LED_ON[3] = {1.00, 0.22, 0.15};
const double COL_YEL[3]    = {0.93, 0.83, 0.25};
const double COL_KNOB[3]   = {0.20, 0.20, 0.22};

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

// mando generico: relleno + puntero + ticks
void drawKnob(cairo_t *cr, const KnobUI &k, double angleDeg) {
  // ticks cada 45 dentro del barrido +-135
  setRgb(cr, COL_TEXT);
  for (int t = -135; t <= 135; t += 45) {
    double a = (t - 90) * M_PI / 180.0;
    double r0 = k.r + 5, r1 = k.r + 9;
    cairo_set_line_width(cr, 1.6);
    cairo_move_to(cr, k.cx + r0 * cos(a), k.cy + r0 * sin(a));
    cairo_line_to(cr, k.cx + r1 * cos(a), k.cy + r1 * sin(a));
    cairo_stroke(cr);
  }
  // cuerpo
  cairo_new_path(cr);
  cairo_arc(cr, k.cx, k.cy, k.r, 0, 2 * M_PI);
  if (k.style == 0) setRgb(cr, COL_YEL); else setRgb(cr, COL_KNOB);
  cairo_fill(cr);
  // puntero
  double a = (angleDeg - 90) * M_PI / 180.0;
  cairo_set_line_width(cr, 2.4);
  if (k.style == 0) setRgb(cr, COL_BG); else setRgb(cr, COL_TEXT);
  cairo_move_to(cr, k.cx + 0.15 * k.r * cos(a), k.cy + 0.15 * k.r * sin(a));
  cairo_line_to(cr, k.cx + 0.92 * k.r * cos(a), k.cy + 0.92 * k.r * sin(a));
  cairo_stroke(cr);
}

void drawLed(cairo_t *cr, double x, double y, double r, bool on) {
  cairo_new_path(cr);
  cairo_arc(cr, x, y, r, 0, 2 * M_PI);
  if (on) {
    setRgb(cr, COL_LED_ON);
    cairo_fill(cr);
    cairo_new_path(cr);
    cairo_arc(cr, x - r * 0.3, y - r * 0.35, r * 0.32, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, 1, 0.85, 0.8);
    cairo_fill(cr);
  } else {
    setRgb(cr, COL_LED_OFF);
    cairo_fill(cr);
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

void paint_ui(cairo_t *cr, const double v[P_COUNT], double grDb, bool inPresent) {
  cairo_save(cr);
  cairo_scale(cr, UI_SCALE, UI_SCALE);

  // panel
  setRgb(cr, COL_BG);
  cairo_paint(cr);

  // marca: "dml   206xqp" arriba
  text(cr, "dml", 18, 30, 17, COL_TEXT);
  text(cr, "206xqp", UI_W - 34, 29, 12, COL_TEXT, true);

  // columna GAIN REDUCTION
  for (int i = 0; i < LED_N; ++i) {
    char lab[8];
    snprintf(lab, sizeof lab, "%d", LED_DB[i]);
    text(cr, lab, LED_X - 8, LED_Y0 + i * LED_DY + 3, 8, COL_TEXT, true);
    drawLed(cr, LED_X + 8, LED_Y0 + i * LED_DY, LED_R, grDb <= -LED_DB[i]);
  }
  // "GAIN REDUCTION dB" escrito en vertical (una letra por linea, como en el
  // frontal original), a la derecha de los LEDs
  {
    const char *col = "GAINREDUCTIONdB";
    double y = 58;
    for (const char *s = col; *s; ++s) { char c[2] = { *s, 0 }; text(cr, c, 44, y, 8, COL_TEXT); y += 12.6; }
  }

  // luz IN
  text(cr, "IN", 84, 103, 9, COL_TEXT);
  drawLed(cr, IN_LED_X, IN_LED_Y, 4.5, inPresent);

  // MODE
  text(cr, "MODE", MODE_CX, 148, 10, COL_TEXT, true);
  cairo_new_path(cr);
  cairo_arc(cr, MODE_CX, MODE_CY, MODE_R, 0, 2 * M_PI);
  { const double COL_BTN[3] = {0.05, 0.05, 0.06}; setRgb(cr, COL_BTN); }
  cairo_fill(cr);
  text(cr, "HF", 84, 212, 8, COL_TEXT);
  text(cr, "ONLY", 84, 222, 8, COL_TEXT);
  drawLed(cr, 116, 214, 4.0, v[P_MODE] > 0.5);

  // mando FREQUENCY
  double fn = freqNorm(v[P_FREQ]);
  drawKnob(cr, KNOBS[0], knobAngle(fn));
  text(cr, "2.5K", KNOBS[0].cx, KNOBS[0].cy - 34, 9, COL_TEXT, true);
  text(cr, "800Hz", KNOBS[0].cx - 26, KNOBS[0].cy + 36, 8, COL_TEXT, true);
  text(cr, "8KHz", KNOBS[0].cx + 26, KNOBS[0].cy + 36, 8, COL_TEXT, true);
  text(cr, "FREQUENCY", KNOBS[0].cx, KNOBS[0].cy + 50, 11, COL_TEXT, true);
  { char b[16]; double f = v[P_FREQ];
    if (f >= 1000) snprintf(b, sizeof b, "%.2f kHz", f / 1000.0);
    else snprintf(b, sizeof b, "%.0f Hz", f);
    text(cr, b, KNOBS[0].cx, KNOBS[0].cy + 62, 8, COL_DIM, true); }

  // mando RANGE (arco NORM como en el aparato)
  double rn = rangeDbToNorm(v[P_RANGE]);   // escala por tramos (no lineal)
  // arco blanco NORM del 0 al NORM_MAX (por encima del cuerpo, a la izquierda)
  double a0 = (knobAngle(0) - 90) * M_PI / 180.0;
  double a1 = (knobAngle(rangeDbToNorm(RANGE_NORM_MAX)) - 90) * M_PI / 180.0;
  cairo_set_line_width(cr, 4.5);
  cairo_set_source_rgb(cr, 0.85, 0.85, 0.85);
  cairo_new_path(cr);
  cairo_arc(cr, KNOBS[1].cx, KNOBS[1].cy, KNOBS[1].r + 7, a0, a1);
  cairo_stroke(cr);
  drawKnob(cr, KNOBS[1], knobAngle(rn));
  text(cr, "NORM", KNOBS[1].cx - 28, KNOBS[1].cy - 22, 8, COL_TEXT, true);
  text(cr, "10", KNOBS[1].cx + 26, KNOBS[1].cy - 20, 8, COL_TEXT, true);
  text(cr, "0dB", KNOBS[1].cx - 24, KNOBS[1].cy + 34, 8, COL_TEXT, true);
  text(cr, "20dB", KNOBS[1].cx + 24, KNOBS[1].cy + 34, 8, COL_TEXT, true);
  text(cr, "RANGE", KNOBS[1].cx, KNOBS[1].cy + 48, 11, COL_TEXT, true);
  { char b[16]; snprintf(b, sizeof b, "%.1f dB", v[P_RANGE]);
    text(cr, b, KNOBS[1].cx, KNOBS[1].cy + 60, 8, COL_DIM, true); }

  // pie: bypass (IN/OUT pinchable, como el conmutador del aparato) + rotulo
  text(cr, v[P_BYPASS] > 0.5 ? "OUT" : "IN", 20, UI_H - 16, 9,
       v[P_BYPASS] > 0.5 ? COL_DIM : COL_LED_ON, false);
  text(cr, "DE-ESSER", UI_W / 2.0 + 6, UI_H - 12, 12, COL_TEXT, true);
  text(cr, DML_VERSION, UI_W - 6, UI_H - 26, 7, COL_DIM);

  cairo_restore(cr);
}

// ---------------------------------------------------------------------------
// render PNG standalone (lo usa el mini-host)
// ---------------------------------------------------------------------------
extern "C" EXPORT int dml206xqp_render_png(const char *path, const double *v) {
  double vals[P_COUNT];
  for (int i = 0; i < P_COUNT; ++i) vals[i] = v ? v[i] : PARAM_DEFS[i].def;
  double gr = v && P_COUNT < 4 ? 0 : 0; (void)gr;
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, WIN_W, WIN_H);
  cairo_t *cr = cairo_create(s);
  // para el preview ensenamos algo de reduccion y senal
  paint_ui(cr, vals, v ? -8.0 : 0.0, true);
  cairo_destroy(cr);
  int st = cairo_surface_write_to_png(s, path);
  cairo_surface_destroy(s);
  return st == CAIRO_STATUS_SUCCESS ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Editor X11 ( identico patron que DML 1073: doble buffer, coalescedo de
// motions, reparent para incrustar en REAPER/Bitwig)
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
  double dragStartY = 0, dragStartN = 0;   // en coordenada normalizada 0..1
  unsigned long lastPressMs = 0;
  int lastPressKnob = -1;
  bool needPaint = false;
  // redibujado periodico para los LEDs del medidor (el hilo de audio no despierta la GUI)
  long long lastPaintMs = 0;

  double val(int i) { return sink->value(i); }
  void setVal(int i, double v) {
    const ParamDef &d = PARAM_DEFS[i];
    if (d.stepped) v = v > 0.5 ? d.max : d.min;
    else { if (v < d.min) v = d.min; if (v > d.max) v = d.max; }
    sink->setValueFromGui(i, v);
  }

  // normalizado del param para el arrastre
  double norm(int pid) {
    if (pid == P_FREQ) return freqNorm(val(P_FREQ));
    if (pid == P_RANGE) return rangeDbToNorm(val(P_RANGE));
    return (val(pid) - PARAM_DEFS[pid].min) / (PARAM_DEFS[pid].max - PARAM_DEFS[pid].min);
  }
  void setNorm(int pid, double n) {
    if (n < 0) n = 0; if (n > 1) n = 1;
    if (pid == P_FREQ) setVal(P_FREQ, freqFromNorm(n));
    else if (pid == P_RANGE) setVal(P_RANGE, rangeNormToDb(n));
    else setVal(pid, PARAM_DEFS[pid].min + n * (PARAM_DEFS[pid].max - PARAM_DEFS[pid].min));
  }

  int hitKnob(double x, double y) {
    for (int i = 0; i < 2; ++i) {
      double dx = x - KNOBS[i].cx, dy = y - KNOBS[i].cy;
      double rr = KNOBS[i].r + 6;
      if (dx * dx + dy * dy <= rr * rr) return i;
    }
    return -1;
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
      // boton MODE
      { double dx = x - MODE_CX, dy = y - MODE_CY;
        if (dx * dx + dy * dy <= (MODE_R + 4) * (MODE_R + 4)) {
          setVal(P_MODE, val(P_MODE) > 0.5 ? 0 : 1);
          paint(); return;
        } }
      // bypass: zona del indicador IN/OUT inferior-izquierda
      if (y > UI_H - 30 && x < 60) {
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
    setNorm(pid, dragStartN + dy / 180.0);   // 180 px logicos = recorrido completo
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
      // refresco lento para los LEDs del medidor (30 fps mientras haya actividad)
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
  bgc.red = 0x1A * 257; bgc.green = 0x1A * 257; bgc.blue = 0x1C * 257;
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
