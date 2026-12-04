#!/usr/bin/env python3
"""tools/sig902.py — senales de prueba DETERMINISTAS para comparar de-essers.

    ./tools/sig902.py <outdir>

Mismo fichero, misma tasa, mismo nivel para TODOS los plugins que se compares
(el nuestro, el Lindell 902, el que sea). Sin aleatoriedad sin semilla fija:
reproducibles. Se escriben como WAV PCM 24 bits (lo que entiende cualquier DAW).

Que prueba cada senal:
  lf-tone.wav      cuerpo puro sin agudo: transparencia (no debe actuar NADA)
                   y coloracion/fase/latencia interna del bicho.
  hf-step.wav      cuerpo constante + ráfaga de "ese" (ruido HF) con bordes
                   BRUSCOS: ataque y liberacion en ms, y la GR a tope.
  ratio-sweep.wav  cuerpo constante y el nivel de la "ese" escalonando de -12 a
                   +1.8 dB sobre el cuerpo: es la CURVA DELTA->GR, o sea donde
                   esta su umbral y cual es su pendiente.
  ese-musical.wav  la senal "musical": cuerpo con formantes + eses de duracion
                   y nivel variables (como una frase cantada), para ver el
                   comportamiento global (% del tiempo actuando, bombeo).

Todo en mono (el detector del 902 es mono: un solo VCA). Estereo duplicado.
"""
import subprocess, sys, os

SR = 48000
SEED = 20251205


def rng():
    import numpy as np
    return np.random.default_rng(SEED)


def body(n, f0=180.0):
    """Cuerpo de voz: pila armonica con caida 1/f + silabeo ~3 Hz + vibrato."""
    import numpy as np
    t = np.arange(n) / SR
    x = np.zeros(n)
    for k in range(1, 26):                       # armonicos hasta ~4.7 kHz
        f = f0 * k
        if f > 7000:
            break
        amp = 1.0 / (k ** 1.1)
        vib = 1.0 + 0.004 * np.sin(2 * np.pi * 5.5 * t)   # vibrato 5.5 Hz
        x += amp * np.sin(2 * np.pi * f * vib * t)
    syl = 0.75 + 0.25 * np.sin(2 * np.pi * 3.0 * t)       # silabeo 3 Hz
    x *= syl
    return x


def scale_db(x, target_dbfs_rms):
    import numpy as np
    cur = 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-12)
    return x * 10 ** ((target_dbfs_rms - cur) / 20.0)


def hf_noise(n, lo=5000.0, hi=11000.0):
    """Ruido de banda 5-11 kHz (la "ese"), en mono."""
    import numpy as np
    r = rng()
    x = r.standard_normal(n)
    # banda-pasando simple: media movil (corte ~SR/len) + resta de grave
    win = int(SR / (2 * hi)) or 1
    k = np.ones(win) / win
    y = np.convolve(x, k, mode="same")
    # pasa-altos: restar media movil ancha (corte ~lo)
    win2 = int(SR / (2 * lo)) or 1
    k2 = np.ones(win2) / win2
    y = y - np.convolve(y, k2, mode="same")
    return y


def gate(n, edges):
    """Envoltiva 0/1 con bordes bruscos a partir de tramos (t_on, t_off)."""
    import numpy as np
    g = np.zeros(n)
    for (a, b) in edges:
        g[int(a * SR):int(b * SR)] = 1.0
    return g


def smooth(g, ms=3.0):
    """Rampa cortisima para no meter un clic EN LA SENAL de entrada (el
    transitorio que queremos medir lo pone el de-esser, no el altavoz)."""
    import numpy as np
    w = max(2, int(1e-3 * ms * SR))
    k = np.hanning(w)
    k /= k.sum()
    return np.convolve(g, k, mode="same")


def peak_norm(x, dbfs=-8.0):
    """Baja el conjunto para que ningun pico pase de dbfs (las RATIOS no cambian,
    que es lo que mide el detector; y evita recortar al escribir 24 bits)."""
    import numpy as np
    pk = float(np.max(np.abs(x))) + 1e-12
    return x * min(1.0, 10 ** ((dbfs - 20 * np.log10(pk)) / 20.0))


def write_wav(path, x, bits=24):
    """Escribe WAV PCM (24 bits) mono duplicado a estereo via ffmpeg."""
    import numpy as np
    st = np.stack([x, x], axis=1)                  # (n, 2)
    p = subprocess.run(
        ["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(SR), "-ac", "2",
         "-i", "-", "-c:a", f"pcm_s{bits}le", path],
        input=st.astype("<f4").tobytes())
    if p.returncode != 0:
        raise SystemExit("ffmpeg fallo al escribir " + path)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        raise SystemExit(2)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    import numpy as np

    # ---- 1) cuerpo puro sin agudo --------------------------------------
    n = int(6 * SR)
    b = scale_db(body(n), -20.0)
    # sin nada de agudo: solo el armonico fundamental y pares bajos
    write_wav(f"{out}/lf-tone.wav", peak_norm(b))

    # ---- 2) rafagas de ese con bordes bruscos (ataque/liberacion) ------
    n = int(6 * SR)
    b = scale_db(body(n), -20.0)
    hf = scale_db(hf_noise(n), 0.0)                # nivel de referencia
    g = smooth(gate(n, [(1.0, 2.0), (3.0, 3.25), (4.5, 5.5)]))
    # delta ~ 0 dB: la ese entra con la misma energia que el cuerpo -> GR a tope
    x = b + 1.0 * hf * g
    write_wav(f"{out}/hf-step.wav", peak_norm(x))

    # ---- 3) barrido de la relacion cuerpo/ese (curva delta->GR) --------
    # El nivel que hay que ponerle a la ese para que el DELTA externo (banda de
    # eses - banda de cuerpo) valga X no es X: se AUTOCALIBRA, generando, midiendo
    # con las mismas bandas que usa tools/versus.py y ajustando el nivel.
    import sys as _sys
    _sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import versus as V
    step = 0.6
    targets = [-12, -10.5, -9, -7.5, -6, -4.5, -3, -1.5, 0.0, 1.5]
    lev = list(targets)                       # arranque: primera estimacion
    n = int(len(targets) * step * SR)
    b = scale_db(body(n), -20.0)
    hf = scale_db(hf_noise(n), 0.0)

    def build(levels):
        x = b.copy()
        for i, l in enumerate(levels):
            a, e = int(i * step * SR), int((i + 1) * step * SR)
            x[a:e] += hf[a:e] * 10 ** (l / 20.0)
        return peak_norm(x, -8.0)

    tmp = f"{out}/.calib.wav"
    for it in range(4):
        write_wav(tmp, build(lev))
        meas = V.step_deltas(tmp, step)
        if len(meas) != len(targets):
            break
        err = [t - m for t, m in zip(targets, meas)]
        if max(abs(e) for e in err) < 0.25:
            break
        lev = [l + e for l, e in zip(lev, err)]
    write_wav(f"{out}/ratio-sweep.wav", build(lev))
    meas = V.step_deltas(f"{out}/ratio-sweep.wav", step)
    print("  escalones (delta medido eses-cuerpo):",
          " ".join(f"{m:+.1f}" for m in meas), f"  paso {step*1000:.0f} ms")
    os.remove(tmp)

    # ---- 4) "musical": eses de duracion y nivel variables --------------
    n = int(8 * SR)
    b = scale_db(body(n), -20.0)
    hf = scale_db(hf_noise(n), 0.0)
    r = rng()
    g = np.zeros(n)
    t = 0.25
    while t < 7.4:
        d = float(r.uniform(0.08, 0.40))           # duracion de la ese
        lvl = float(r.uniform(-9.0, 1.0))          # nivel de la ese
        a, e = int(t * SR), int((t + d) * SR)
        g[a:e] = 10 ** (lvl / 20.0)
        t += d + float(r.uniform(0.15, 0.75))
    x = b + hf * smooth(g, 6.0)
    write_wav(f"{out}/ese-musical.wav", peak_norm(x))

    print(f"senales en {out}/ (semilla {SEED}, {SR} Hz, 24 bits, estereo)")


if __name__ == "__main__":
    main()
