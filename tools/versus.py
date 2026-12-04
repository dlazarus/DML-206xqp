#!/usr/bin/env python3
"""tools/versus.py — compara la salida de varios de-essers contra la toma SECA.

    ./tools/versus.py seca.wav mojado1.wav [mojado2.wav ...] [opciones]

No hace falta saber nada por dentro de los plugins: la reduccion se MIDE como
diferencia de envolventes entre la toma seca y la procesada, en tres bandas:

    cuerpo   150 Hz .. 3 kHz     (la voz)
    eses     5 kHz   .. 10 kHz   (donde vive la ese)
    brillo   10 kHz  .. 20 kHz

Modos:
  --mode stats   (por defecto)  cuanto actua: % del tiempo reduciendo, GR media,
                                p95 y maximo, por banda.
  --mode steps    curva delta->GR: con una senal escalonada (ratio-sweep.wav)
                  imprime por escalon el delta de entrada (eses - cuerpo, medido
                  EN LA SECA) y la GR que saco cada bicho. Ahi se ven su UMBRAL y
                  su PENDIENTE. --step <seg> (por defecto 0.6).
  --mode timing   ataque/liberacion con bordes bruscos (hf-step.wav):
                  --onset <t> y --offset <t>. Da 10->90 % de subida, tiempo al
                  maximo, y bajada al 50 % y al 10 % de la GR.
Opciones extra:
  --tc <seg>    constante de la envolvente (0.010 = la del detector del 902;
                usa 0.001 para mirar transitorios finos)
  --skip <ms>   en stats, ignorar los primeros ms (el arranque del plugin da
                picos falsos en la resta de envolventes; por defecto 100)
  --ms <milis>  busqueda de retardo (por defecto 80 ms: muchos plugins de
                emulacion meten latencia y hay que alinear antes de comparar)
  --csv f.csv   vuelca la GR(t) de la banda de eses (1 muestra/ms) para graficar

Los WAV se leen con ffmpeg (vale 16/24 bit o float). Todo en mono (el 902 tiene
UN solo VCA: detector en suma mono), y el filtrado de bandas es en fase cero,
asi que no introduce retardo y la alineacion no se contamina.
"""
import subprocess, sys, math, argparse
import numpy as np

SR = 48000
BANDS = [("cuerpo", 150.0, 3000.0), ("eses", 5000.0, 10000.0), ("brillo", 10000.0, 20000.0)]


# ---------------------------------------------------------------- lectura WAV
def load_mono(path):
    """WAV (cualquier profundidad) -> mono float64, via ffmpeg."""
    p = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le",
                        "-ac", "2", "-ar", str(SR), "-"],
                       stdout=subprocess.PIPE, check=True)
    a = np.frombuffer(p.stdout, dtype="<f4").astype(np.float64)
    if a.size % 2:
        a = a[:-1]
    return 0.5 * (a[0::2] + a[1::2])


# ------------------------------------------------------- bandas (fase cero)
def band(x, lo, hi):
    """Banda-pasa Butterworth de 2º por banda en fase cero (FFT).

    Multiplicar por la respuesta de modulo deja la envolvente intacta de
    desfases: vale para medir niveles de banda y no mueve el retardo.
    """
    n = len(x)
    nfft = 1 << (2 * n - 1).bit_length()
    X = np.fft.rfft(x, n=nfft)
    f = np.fft.rfftfreq(nfft, 1.0 / SR)
    with np.errstate(divide="ignore", invalid="ignore"):
        lp = 1.0 / np.sqrt(1.0 + (f / hi) ** 4) if hi else np.ones_like(f)
        hp = 1.0 / np.sqrt(1.0 + (lo / np.maximum(f, 1e-6)) ** 4) if lo else np.ones_like(f)
    h = np.nan_to_num(lp * hp)
    return np.fft.irfft(X * h, n=nfft)[:n]


def env_db(x, tc=0.010):
    """Envolvente RMS suavizada (media de la energia, como el detector), en dB."""
    k = 1.0 - math.exp(-1.0 / (tc * SR))
    e = 1e-12
    out = np.empty(len(x))
    acc = 1e-12
    for i, v in enumerate(x):                      # EMA: bucle simple, senales cortas
        acc += k * (v * v - acc)
        out[i] = acc
    return 10.0 * np.log10(np.maximum(out, 1e-12))


def env_db_fast(x, tc=0.010):
    """Version vectorizada (media movil de la energia) para correlacion/plot."""
    w = max(2, int(tc * SR))
    e = np.convolve(x * x, np.ones(w) / w, mode="same")
    return 10.0 * np.log10(np.maximum(e, 1e-12))


# ------------------------------------------------------------------ alineacion
def align(dry, wet, max_ms=80):
    """Desplazamiento (muestras) que alinea mojado con seco, por correlacion de
    envolventes rapidas decimadas. Positivo = el mojado va retrasado."""
    dec = SR // 1000                                  # 1 kHz
    d = env_db_fast(dry, 0.002)[::dec]
    w = env_db_fast(wet, 0.002)[::dec]
    d -= d.mean(); w -= w.mean()
    lo = 0
    hi = max(1, max_ms)
    best, lag = -1e30, 0
    for s in range(-lo, hi + 1):
        if s >= 0:
            c = float(np.dot(d[s:len(w)], w[:len(w) - s] if s else w))
        else:
            c = float(np.dot(d[:len(d) + s], w[-s:]))
        if c > best:
            best, lag = c, s
    return lag * dec                                  # en muestras


def shift(x, lag):
    if lag == 0:
        return x
    if lag > 0:
        return np.concatenate([np.zeros(lag), x[:-lag]]) if lag < len(x) else np.zeros_like(x)
    a = -lag
    return x[a:] if a < len(x) else np.zeros_like(x)


def step_deltas(path, step_s, tc=0.010):
    """Delta (eses - cuerpo) mediano por escalon de una senal escalonada."""
    x = load_mono(path)
    de, dc = env_db(band(x, *BANDS[1][1:]), tc), env_db(band(x, *BANDS[0][1:]), tc)
    per = int(step_s * SR)
    return [float(np.median((de - dc)[i * per:(i + 1) * per]))
            for i in range(int(len(x) // per))]


# ---------------------------------------------------------------------- stats
def print_stats(names, res):
    for band_name in ("cuerpo", "eses", "brillo"):
        print(f"\n  banda {band_name}")
        print(f"    {'bicho':<18}{'% tiempo':>10}{'GR media':>10}{'p95':>8}{'max':>8}")
        for nm in names:
            s = res[nm][band_name]
            print(f"    {nm:<18}{s['pct']:>9.1f}%{s['mean']:>10.2f}{s['p95']:>8.2f}{s['max']:>8.2f}")


# ---------------------------------------------------------------------- steps
def steps(dry, wets, names, step_s, tc):
    n = min([len(dry)] + [len(w) for w in wets.values()])
    d = dry[:n]
    de = env_db(band(d, *BANDS[1][1:]), tc)      # envolvente de eses de la SECA
    dc = env_db(band(d, *BANDS[0][1:]), tc)      # envolvente de cuerpo de la SECA
    delta = de - dc
    # envolventes de cada mojado, calculadas UNA vez (no por escalon)
    ge, gc = {}, {}
    for nm in names:
        w = wets[nm][:n]
        ge[nm] = de - env_db(band(w, *BANDS[1][1:]), tc)     # GR en eses
        gc[nm] = dc - env_db(band(w, *BANDS[0][1:]), tc)     # GR en cuerpo
    per = int(step_s * SR)
    k = int(n // per)
    print(f"\n  curva delta->GR (paso {step_s*1000:.0f} ms; delta medido en la SECA)")
    hdr = f"    {'#':>2} {'delta entrada':>14}"
    for nm in names:
        hdr += f"{('GR eses/cuerpo ' + nm[:10]):>20}"
    print(hdr)
    for i in range(k):
        a, b = i * per, (i + 1) * per
        row = f"    {i+1:>2} {np.median(delta[a:b]):>14.2f}"
        for nm in names:
            row += f"{np.mean(ge[nm][a:b]):>12.2f} {np.mean(gc[nm][a:b]):>7.2f}"
        print(row)
    print("\n    (GR positiva = atenuando. La segunda cifra de cada par es lo que")
    print("     pasa en el CUERPO: si sube, el bicho esta bajando la voz entera)")


# --------------------------------------------------------------------- timing
def timing(dry, wet, onset, offset, tc_fast=0.001):
    """Ataque/liberacion a partir de una rafaga con bordes bruscos.

    OJO lo que se mide aqui es el CONJUNTO detector+VCA: el detector del 902
    promedia la energia con una constante de ~10 ms, y eso (no el VCA) es lo que
    manda en la subida. La BAJADA si que es caracteristica del VCA: se mide como
    pendiente en dB/s, que es como la da el manual del aparato (~925 dB/s).
    """
    bn, lo, hi = BANDS[1]
    d = env_db(band(dry, lo, hi), tc_fast)
    w = env_db(band(wet, lo, hi), tc_fast)
    gr = d - w
    a, b = int(onset * SR), int(offset * SR)
    if b >= len(gr):
        print("  onset/offset fuera de la senal"); return
    dentro = gr[a + int(0.10 * SR): b - int(0.05 * SR)]
    pk = float(np.median(dentro)) if dentro.size else float(np.max(gr[a:b]))
    t0 = float(np.median(gr[max(0, a - int(0.20 * SR)):a]))
    lvl = 0.1 * pk + 0.9 * t0

    def rise_t():
        for i in range(a, min(a + SR, b)):
            if gr[i] >= t0 + 0.9 * (pk - t0):
                return 1000.0 * (i - a) / SR
        return None

    def fall_t(target):
        for i in range(b, min(b + SR, len(gr))):
            if gr[i] <= target:
                return 1000.0 * (i - b) / SR
        return None

    r = rise_t()
    f50 = fall_t(0.5 * pk + 0.5 * t0)     # cuanto AGUANTA la GR tras acabar la rafaga
    f1 = fall_t(1.0)
    rate = (pk - 1.0) * 1000.0 / f1 if f1 else float("nan")   # f1 va en ms
    print(f"\n  transitorios en la banda de eses (envolvente de 1 ms)")
    print(f"    GR antes de la rafaga       {t0:6.2f} dB")
    print(f"    GR durante la rafaga        {pk:6.2f} dB")
    print(f"    subida al 90 %              {(r if r is not None else -1):6.1f} ms tras el borde")
    print(f"    aguanta al 50 %             {(f50 if f50 is not None else -1):6.1f} ms tras el fin de la rafaga")
    print(f"    baja a 1 dB                 {(f1 if f1 is not None else -1):6.1f} ms tras el fin")
    print(f"    tasa media de liberacion    {rate:6.0f} dB/s")
    print("    (la SUBIDA la domina la media de ~10 ms del detector, no el VCA; el")
    print("     `aguanta` es el detector descargando. El aparato da ~925 dB/s de")
    print("     liberacion de VCA: si el otro bicho aguanta mucho mas, su detector")
    print("     promedia mas tiempo o su release es proporcional, no de velocidad)")


# ------------------------------------------------------------------------ main
def main():
    ap = argparse.ArgumentParser(add_help=True, description=__doc__.split("\n")[0])
    ap.add_argument("dry")
    ap.add_argument("wets", nargs="+")
    ap.add_argument("--mode", default="stats", choices=["stats", "steps", "timing"])
    ap.add_argument("--step", type=float, default=0.6)
    ap.add_argument("--onset", type=float, default=1.0)
    ap.add_argument("--offset", type=float, default=2.0)
    ap.add_argument("--tc", type=float, default=0.010)
    ap.add_argument("--ms", type=int, default=80)
    ap.add_argument("--names", default="")
    ap.add_argument("--skip", type=int, default=100,
                    help="ms iniciales que se ignoran en stats (arranque del plugin)")
    ap.add_argument("--csv", default="")
    a = ap.parse_args()

    dry = load_mono(a.dry)
    names = [s for s in a.names.split(",") if s] or \
            [__import__("os").path.basename(w)[:18] for w in a.wets]
    if len(names) != len(a.wets):
        names = [f"w{i+1}" for i in range(len(a.wets))]

    wets, lags = {}, {}
    for nm, p in zip(names, a.wets):
        w = load_mono(p)
        lag = align(dry, w, a.ms)
        lags[nm] = lag
        wets[nm] = shift(w, lag)

    print(f"\nseca: {a.dry}")
    for nm, p, lg in zip(names, a.wets, lags.values()):
        print(f"  {nm:<18} <- {p}   retardo detectado {lg/SR*1000:+.1f} ms")

    if a.mode == "stats":
        res = {}
        for nm in names:
            n = min(len(dry), len(wets[nm]))
            res[nm] = {}
            for bn, lo, hi in BANDS:
                res[nm][bn] = stats_band(band(dry[:n], lo, hi), band(wets[nm][:n], lo, hi), a.tc, a.skip)
        print_stats(names, res)
        if a.csv:
            n = min([len(dry)] + [len(wets[nm]) for nm in names])
            bn, lo, hi = BANDS[1]
            de = env_db_fast(band(dry[:n], lo, hi), a.tc)
            gr = {nm: de - env_db_fast(band(wets[nm][:n], lo, hi), a.tc) for nm in names}
            step = SR // 1000
            rows = ["t_ms," + ",".join("GR_eses_dB_" + nm.replace(" ", "_") for nm in names)]
            for i in range(0, n - step, step):
                rows.append(f"{1000.0*i/SR:.0f}," + ",".join(f"{gr[nm][i]:.3f}" for nm in names))
            open(a.csv, "w").write("\n".join(rows))
            print(f"\n  volcado GR(t) de la banda de eses (1 muestra/ms) en {a.csv}")
    elif a.mode == "steps":
        steps(dry, wets, names, a.step, a.tc)
    else:
        for nm in names:
            print(f"\n  --- {nm}")
            n = min(len(dry), len(wets[nm]))
            # para transitorios se usa envolvente RAPIDA (1 ms); --tc manda sobre
            # el detector en stats/steps, pero aqui no debe ensuciar el borde
            timing(dry[:n], wets[nm][:n], a.onset, a.offset, min(a.tc, 0.001))


def stats_band(dry_b, wet_b, tc, skip_ms=100):
    # se descartan los primeros 100 ms: al arrancar las dos envolventes suben
    # desde el suelo y la resta da picos falsos (efecto del arranque del plugin)
    dry_b, wet_b = dry_b[skip_ms * SR // 1000:], wet_b[skip_ms * SR // 1000:]
    ed, ew = env_db(dry_b, tc), env_db(wet_b, tc)
    gr = ed - ew
    red = gr > 0.3
    return dict(pct=100.0 * float(np.mean(red)),
                mean=float(np.mean(gr[red])) if red.any() else 0.0,
                p95=float(np.percentile(gr, 95)), max=float(np.max(gr)))


if __name__ == "__main__":
    main()
