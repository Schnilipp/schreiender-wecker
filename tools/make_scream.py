#!/usr/bin/env python3
"""
Macht aus einer Audiodatei mit dem Weckerschrei die Firmware-Datei
firmware/include/scream_sample.h.

Ablauf:
  1. ersten lauten Abschnitt nehmen (die Vorlage enthaelt den Schrei zweimal)
  2. Musik am Anfang entfernen: Hochpass 250 Hz + gezielte Spektral-Subtraktion
     der stillstehenden Akkord-Toene (die gleitenden Toene des Schreis bleiben)
  3. ab Einsatz des Schreis schneiden, einblenden
  4. Schleife fuer den kreischenden Teil bauen (Ueberblendung, kein Knacken)
  5. 22050 Hz mono, mu-Law (8 Bit) -> C-Header

Aufruf:
  python tools/make_scream.py "<Schrei.mp3>"            -> Header + Vorschau-WAVs
  python tools/make_scream.py "<Schrei.mp3>" --kein-filter

Wichtig: Nur eine eigene Kopie verwenden und das Ergebnis nur privat nutzen.
Benoetigt: pip install soundfile numpy scipy
"""
import argparse
import os

import numpy as np
import soundfile as sf
from scipy import signal
from scipy.ndimage import median_filter, uniform_filter1d

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_RATE = 22050


# ---------------------------------------------------------------- 1) erster Durchgang
def first_pass(x, sr):
    w = int(0.02 * sr)
    rms = np.sqrt(np.convolve(x ** 2, np.ones(w) / w, "same"))
    rdb = 20 * np.log10(rms / (rms.max() + 1e-12) + 1e-9)
    loud = rdb > -40
    start = int(np.argmax(loud))
    # Ende: erste Stille von mind. 1 s nach dem Start
    quiet = np.flatnonzero(~loud[start:])
    end = len(x)
    if len(quiet):
        runs = np.split(quiet, np.flatnonzero(np.diff(quiet) > 1) + 1)
        for r in runs:
            if len(r) > sr:
                end = start + r[0]
                break
    return x[: min(len(x), end + int(0.05 * sr))]


# ---------------------------------------------------------------- 2) Musik entfernen
def remove_drone(x, sr):
    xh = signal.sosfiltfilt(signal.butter(8, 250, btype="highpass", fs=sr, output="sos"), x)
    n, hop = 8192, 512
    f, t, Z = signal.stft(xh, sr, nperseg=n, noverlap=n - hop)
    M = np.abs(Z)

    # Zeitraum, in dem der Akkord klingt: Energie im reinen Bassband (Original, 30-200 Hz)
    _, _, Zo = signal.stft(x, sr, nperseg=n, noverlap=n - hop)
    lo = (f >= 30) & (f <= 200)
    bass = 20 * np.log10(np.sqrt((np.abs(Zo[lo]) ** 2).sum(0)) + 1e-12)
    active = bass > bass.max() - 30
    if not active.any():
        return xh, []
    t_end = t[np.flatnonzero(active)[-1]]
    drone = (t > 0.1) & (t < t_end - 0.05)

    # stillstehende Linien finden (leiser Anfang separat)
    lines = set()
    for a, b in ((0.1, min(1.6, t_end)), (0.1, t_end)):
        sel = (t > a) & (t < b)
        if sel.sum() < 10:
            continue
        med = np.median(M[:, sel], axis=1)
        nb = median_filter(med, size=31)
        cand = signal.find_peaks(20 * np.log10(med + 1e-12), prominence=3)[0]
        lines |= {int(k) for k in cand if 180 <= f[k] <= 6000 and med[k] > 1.4 * nb[k]}
    lines = sorted(lines)
    mask = np.zeros_like(f, dtype=bool)
    for k in lines:
        mask[max(0, k - 2): k + 3] = True

    win = int(1.2 / (hop / sr)) | 1
    D = median_filter(M, size=(1, win), mode="nearest")
    D *= np.clip((t_end + 0.2 - t) / 0.4, 0, 1)[None, :]
    D[:, ~drone & (t < 0.1)] *= 1.0
    gain = np.ones_like(M)
    gm = np.sqrt(np.clip(1 - 2.5 * D[mask] ** 2 / (M[mask] ** 2 + 1e-12), 0.02 ** 2, 1))
    gain[mask] = uniform_filter1d(gm, 7, axis=1)
    _, y = signal.istft(Z * gain, sr, nperseg=n, noverlap=n - hop)
    return y[: len(x)], [round(float(f[k]), 1) for k in lines]


# ---------------------------------------------------------------- 3)+4) Schnitt und Schleife
def cut_and_loop(y, sr, loop_len_s=3.5, xfade_s=0.15):
    w = int(0.02 * sr)
    rms = np.sqrt(np.convolve(y ** 2, np.ones(w) / w, "same"))
    rdb = 20 * np.log10(rms / rms.max() + 1e-9)
    onset = int(np.argmax(rdb > -45))
    start = max(0, onset - int(0.05 * sr))
    end = int(np.flatnonzero(rdb > -30)[-1]) - int(0.1 * sr)  # vor dem harten Schnitt der Vorlage
    y = y[start:end].copy()
    fi = int(0.06 * sr)
    y[:fi] *= np.linspace(0, 1, fi) ** 2

    # Schleife [ls, le): Ende = Clip-Ende, Start ~loop_len_s davor; Start so verschieben,
    # dass die Ueberblend-Fenster moeglichst aehnlich sind (Kreuzkorrelation)
    X = int(xfade_s * sr)
    le = len(y)
    ref = y[le - X: le]
    best, best_c = None, -2.0
    nominal = le - int(loop_len_s * sr)
    for ls in range(nominal - int(0.05 * sr), nominal + int(0.05 * sr)):
        cand = y[ls - X: ls]
        c = np.dot(ref, cand) / (np.linalg.norm(ref) * np.linalg.norm(cand) + 1e-12)
        if c > best_c:
            best, best_c = ls, c
    ls = best
    # Ende des Clips in den Bereich vor dem Schleifenstart ueberblenden -> Sprung le->ls ist stetig
    a = np.linspace(0, 1, X)
    y[le - X: le] = np.sqrt(1 - a) * y[le - X: le] + np.sqrt(a) * y[ls - X: ls]
    return y, ls, le, onset / sr, best_c


# ---------------------------------------------------------------- 5) mu-Law + Header
BIAS, CLIP = 0x84, 32635


def mulaw_encode(s16):
    s = s16.astype(np.int32)
    sign = (s < 0)
    m = np.minimum(np.abs(s), CLIP) + BIAS
    exp = np.floor(np.log2(m)).astype(np.int32) - 7
    exp = np.clip(exp, 0, 7)
    mant = (m >> (exp + 3)) & 0x0F
    return (~((sign.astype(np.int32) << 7) | (exp << 4) | mant)) & 0xFF


def mulaw_table():
    tab = []
    for u in range(256):
        v = ~u & 0xFF
        sign, exp, mant = v & 0x80, (v >> 4) & 0x07, v & 0x0F
        mag = ((mant << 3) + BIAS) << exp
        mag -= BIAS
        tab.append(-mag if sign else mag)
    return np.array(tab, dtype=np.int32)


def write_header(path, codes, loop_start, loop_end, rate):
    tab = mulaw_table()
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("// AUTO-GENERIERT von tools/make_scream.py - nicht von Hand aendern\n")
        f.write("// Weckerschrei als mu-Law (8 Bit). Nur privat verwenden, nicht veroeffentlichen:\n")
        f.write("// Die Aufnahme stammt aus dem Hoerspiel und ist urheberrechtlich geschuetzt.\n")
        f.write("// Fehlt diese Datei, nutzt die Firmware automatisch den synthetischen Schrei.\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write(f"#define SCREAM_RATE {rate}\n")
        f.write(f"#define SCREAM_LEN {len(codes)}u\n")
        f.write(f"#define SCREAM_LOOP_START {loop_start}u  // danach Schleife bis SCREAM_LEN\n\n")
        f.write("static const int16_t SCREAM_MULAW_TAB[256] = {\n")
        for i in range(0, 256, 16):
            f.write("  " + ",".join(str(int(v)) for v in tab[i:i + 16]) + ",\n")
        f.write("};\n\n")
        f.write(f"static const uint8_t SCREAM_DATA[{len(codes)}] = {{\n")
        for i in range(0, len(codes), 40):
            f.write("  " + ",".join(str(int(v)) for v in codes[i:i + 40]) + ",\n")
        f.write("};\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("eingabe", help="Audiodatei (MP3, WAV, FLAC, ...)")
    ap.add_argument("--kein-filter", action="store_true", help="Musik nicht herausfiltern")
    ap.add_argument("--schleife", type=float, default=3.5, help="Laenge der Schleife in Sekunden (Standard 3.5)")
    ap.add_argument("--vorschau", default=None, help="Ordner fuer Vorschau-WAVs (Standard: neben der Eingabe)")
    args = ap.parse_args()

    d, sr = sf.read(args.eingabe, always_2d=True)
    x = first_pass(d.mean(axis=1), sr)
    if args.kein_filter:
        y = x
        print("Musikfilter: aus")
    else:
        y, lines = remove_drone(x, sr)
        print(f"Musik entfernt: {len(lines)} stillstehende Toene ({lines[:8]}{' ...' if len(lines) > 8 else ''})")
    y, ls, le, onset, corr = cut_and_loop(y, sr, args.schleife)
    print(f"Einsatz des Schreis bei {onset:.2f} s, Laenge {le / sr:.2f} s, "
          f"Schleife {ls / sr:.2f}-{le / sr:.2f} s (Aehnlichkeit Ueberblendung {corr:.2f})")

    # auf 22050 Hz, normalisieren auf -1 dBFS
    g = np.gcd(OUT_RATE, sr)
    z = signal.resample_poly(y, OUT_RATE // g, sr // g)
    z = z / np.abs(z).max() * 10 ** (-1 / 20)
    ls2, le2 = int(round(ls * OUT_RATE / sr)), len(z)
    codes = mulaw_encode(np.round(z * 32767).astype(np.int16))

    hdr = os.path.join(ROOT, "firmware", "include", "scream_sample.h")
    write_header(hdr, codes, ls2, le2, OUT_RATE)
    print(f"geschrieben: {hdr}  ({len(codes) / 1024:.0f} KB, {OUT_RATE} Hz mu-Law)")

    # Vorschau: so klingt es auf dem Wecker (Aufbau + 3 Schleifen), aus den mu-Law-Daten dekodiert
    tab = mulaw_table()
    dec = tab[codes].astype(np.float32) / 32768
    seq = np.concatenate([dec] + [dec[ls2:le2]] * 3)
    vdir = args.vorschau or os.path.dirname(os.path.abspath(args.eingabe))
    out = os.path.join(vdir, "weckerschrei_wecker_vorschau.wav")
    sf.write(out, seq, OUT_RATE, subtype="PCM_16")
    print(f"Vorschau (wie auf dem Wecker, mit Schleife): {out}")


if __name__ == "__main__":
    main()
