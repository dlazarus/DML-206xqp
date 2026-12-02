#pragma once
#include <cairo/cairo.h>
#include "params.h"

// Interfaz minima que el editor usa para leer/escribir parametros y los
// medidores que produce el DSP.
struct UiSink {
  virtual double value(int id) = 0;
  virtual void setValueFromGui(int id, double v) = 0;
  virtual double meterGr() = 0;      // reduccion de ganancia (dB, negativo)
  virtual bool meterIn() = 0;        // hay senal a la entrada
};

// Pinta la interfaz completa sobre cualquier cairo_t.
void paint_ui(cairo_t *cr, const double v[P_COUNT], double grDb, bool inPresent);

// Editor X11 (ventana propia, incrustada por reparent como hacen
// Bitwig/REAPER con CLAP_WINDOW_API_X11).
class Editor {
public:
  static Editor *create(UiSink *sink, bool floating);
  void destroy();
  bool setParent(unsigned long xid);
  void setTransient(unsigned long xid);
  void show();
  void hide();
  void wake(); // pide un repintado desde cualquier hilo

private:
  struct Impl;
  Impl *impl;
  Editor(Impl *i) : impl(i) {}
};
