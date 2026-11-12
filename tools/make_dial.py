#!/usr/bin/env python3
"""
Erzeugt das statische Zifferblatt (Hintergrund) fuer den "seltsamen Wecker".

Ausgabe:
  firmware/include/dial_bg.h      360x360 RGB565-Bild als const-Array (liegt im Flash)
  firmware/include/dial_layout.h  Koordinaten der animierten Teile (Augen, Mund, Zahnraeder)
  docs/dial_preview.png           Vorschau inkl. Zeiger/Augen/Mund (so sieht es auf dem Display aus)

Alles ist prozedural gezeichnet (eigene Nachempfindung, keine Kopie des Cover-Artworks).
Benoetigt: pip install pillow
"""
import math
import os
import random
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = 360            # Display-Aufloesung
SS = 4             # Supersampling fuer Kantenglaettung
CX = CY = W / 2

# ---------------------------------------------------------------- Farben
BLACK = (14, 14, 16)
OUTLINE = (12, 12, 12)
WHITE = (240, 240, 232)
RED = (205, 28, 34)
RED_DARK = (150, 18, 24)
SLATE = (50, 56, 66)
SLATE_DARK = (36, 40, 48)
GRAY_L = (158, 163, 170)
GRAY_M = (112, 118, 127)
GRAY_D = (78, 83, 92)
GREEN = (66, 138, 74)
GREEN_D = (38, 92, 48)
EYE_PLATE = (40, 40, 44)

# ---------------------------------------------------------------- Layout (360er-Koordinaten)
# Augen: Innenflaeche (weiss), wird von der Firmware animiert
EYE_W, EYE_H = 34, 20
EYE_L = (130, 104)          # linke obere Ecke linkes Auge
EYE_R = (196, 104)          # linke obere Ecke rechtes Auge
# Mund: Rahmen aussen; Unterkante wandert zwischen CLOSED und OPEN
MOUTH_X0, MOUTH_X1 = 163, 197
MOUTH_TOP = 192
MOUTH_BOTTOM_CLOSED = 234
MOUTH_BOTTOM_OPEN = 276
MOUTH_REGION = (156, 186, 204, 284)   # x0,y0,x1,y1 inkl. Wackel-Reserve
# animierte Zahnraeder: (cx, cy, r_aussen, zaehne, farbe, drehrichtung)
# Paare greifen ineinander (gegenlaeufig, gleiche Umfangsgeschwindigkeit)
GEARS = [
    (262, 238, 30, 10, GRAY_L, 1),
    (289, 204, 17, 7, GRAY_M, -1),
    (112, 262, 23, 8, GRAY_M, -1),
    (139, 286, 14, 6, GRAY_L, 1),
]


def S(v):
    return v * SS


def P(pts):
    return [(S(x), S(y)) for x, y in pts]


def polar(r, minute):
    a = math.radians(minute * 6.0)
    return CX + r * math.sin(a), CY - r * math.cos(a)


def rect(d, x0, y0, x1, y1, fill, outline=None, w=2):
    d.rectangle([S(x0), S(y0), S(x1), S(y1)], fill=fill,
                outline=outline, width=max(1, round(S(w))) if outline else 0)


def circle(d, cx, cy, r, fill, outline=None, w=2):
    d.ellipse([S(cx - r), S(cy - r), S(cx + r), S(cy + r)], fill=fill,
              outline=outline, width=max(1, round(S(w))) if outline else 0)


def poly(d, pts, fill, outline=None, w=2):
    d.polygon(P(pts), fill=fill)
    if outline:
        pp = P(pts)
        d.line(pp + [pp[0]], fill=outline, width=max(1, round(S(w))), joint="curve")


def thick_line(d, a, b, width, fill, outline=None, ow=2):
    """Stab mit runden Enden (optional mit Kontur)."""
    if outline:
        d.line(P([a, b]), fill=outline, width=round(S(width + 2 * ow)))
        circle(d, a[0], a[1], width / 2 + ow, outline)
        circle(d, b[0], b[1], width / 2 + ow, outline)
    d.line(P([a, b]), fill=fill, width=round(S(width)))
    circle(d, a[0], a[1], width / 2, fill)
    circle(d, b[0], b[1], width / 2, fill)


def gear(d, cx, cy, r, teeth, color, angle=0.0, hole=True):
    """Zahnrad mit Kontur. r = Aussenradius (Zahnspitze)."""
    body = r * 0.78
    tw = 2 * math.pi * body / teeth * 0.5
    for k in range(teeth):
        a = angle + 2 * math.pi * k / teeth
        ca, sa = math.cos(a), math.sin(a)
        # Trapez: unten breiter
        pts = []
        for rr, hw in ((body - 2, tw * 0.62), (r, tw * 0.38)):
            pts.append((rr, -hw))
            pts.append((rr, hw))
        pts = [pts[0], pts[2], pts[3], pts[1]]
        world = [(cx + p[0] * ca - p[1] * sa, cy + p[0] * sa + p[1] * ca) for p in pts]
        poly(d, world, color, OUTLINE, 1.5)
    circle(d, cx, cy, body, color, OUTLINE, 1.5)
    circle(d, cx, cy, body * 0.62, tuple(int(c * 0.82) for c in color), OUTLINE, 1)
    if hole:
        circle(d, cx, cy, body * 0.22, SLATE_DARK, OUTLINE, 1)


def wrench(d, a, b, width, color):
    thick_line(d, a, b, width, color, OUTLINE, 2)
    # Maulschluessel-Kopf am Ende b
    hx, hy = b
    circle(d, hx, hy, width * 1.25, color, OUTLINE, 2)
    ang = math.atan2(b[1] - a[1], b[0] - a[0])
    ca, sa = math.cos(ang), math.sin(ang)
    notch = [(0, -width * 0.45), (width * 1.6, -width * 0.6), (width * 1.6, width * 0.6), (0, width * 0.45)]
    world = [(hx + p[0] * ca - p[1] * sa, hy + p[0] * sa + p[1] * ca) for p in notch]
    poly(d, world, SLATE)


def font(size):
    for name in ("arialbd.ttf", "Arial Bold.ttf", "DejaVuSans-Bold.ttf"):
        for base in ("", "C:/Windows/Fonts/", "/usr/share/fonts/truetype/dejavu/", "/Library/Fonts/"):
            try:
                return ImageFont.truetype(base + name, size)
            except OSError:
                pass
    return ImageFont.load_default(size=size)


# ---------------------------------------------------------------- Zeichnen
def shade(c, f):
    """Farbe aufhellen (f>1) oder abdunkeln (f<1)."""
    return tuple(max(0, min(255, int(v * f))) for v in c)


def bevel_rect(d, x0, y0, x1, y1, fill, w=2, edge=1.6):
    """Blech mit Lichtkante oben/links und Schattenkante unten/rechts."""
    rect(d, x0, y0, x1, y1, OUTLINE)
    rect(d, x0 + w / 2, y0 + w / 2, x1 - w / 2, y1 - w / 2, shade(fill, 0.72))
    rect(d, x0 + w / 2, y0 + w / 2, x1 - w / 2 - edge, y1 - w / 2 - edge, shade(fill, 1.25))
    rect(d, x0 + w / 2 + edge, y0 + w / 2 + edge, x1 - w / 2 - edge, y1 - w / 2 - edge, fill)


def screw(d, x, y, r=2.6, ang=0.6):
    """Schlitzschraube."""
    circle(d, x, y, r + 0.7, OUTLINE)
    circle(d, x, y, r, GRAY_L)
    circle(d, x - r * 0.25, y - r * 0.25, r * 0.55, shade(GRAY_L, 1.2))
    ca, sa = math.cos(ang), math.sin(ang)
    d.line(P([(x - ca * r, y - sa * r), (x + ca * r, y + sa * r)]), fill=OUTLINE, width=round(S(0.9)))


def spiral(d, cx, cy, r0, r1, turns, color, w=1.6):
    """Spiralfeder (Unruh)."""
    pts = []
    n = int(turns * 60)
    for i in range(n + 1):
        t = i / n
        a = t * turns * 2 * math.pi
        r = r0 + (r1 - r0) * t
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    d.line(P(pts), fill=OUTLINE, width=round(S(w + 1.4)), joint="curve")
    d.line(P(pts), fill=color, width=round(S(w)), joint="curve")


def rack(d, x0, y0, x1, y1, n=8, color=GRAY_M):
    """Zahnstange."""
    h = y1 - y0
    bevel_rect(d, x0, y0 + h * 0.45, x1, y1, color, 1.5, 1.0)
    tw = (x1 - x0) / n
    for k in range(n):
        tx = x0 + k * tw
        poly(d, [(tx + tw * 0.15, y0 + h * 0.47), (tx + tw * 0.3, y0), (tx + tw * 0.7, y0), (tx + tw * 0.85, y0 + h * 0.47)],
             color, OUTLINE, 1.2)


def pcb(d, pts, seed):
    """Gruene Platine mit Leiterbahnen, Loetaugen und kleinem Chip."""
    rnd = random.Random(seed)
    poly(d, pts, GREEN, OUTLINE, 2)
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    x0, x1, y0, y1 = min(xs) + 8, max(xs) - 8, min(ys) + 8, max(ys) - 8
    for _ in range(6):
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        path = [(x, y)]
        for _ in range(3):
            if rnd.random() < 0.5:
                x = min(x1, max(x0, x + rnd.choice((-1, 1)) * rnd.uniform(5, 12)))
            else:
                y = min(y1, max(y0, y + rnd.choice((-1, 1)) * rnd.uniform(5, 12)))
            path.append((x, y))
        d.line(P(path), fill=GREEN_D, width=round(S(1.4)), joint="curve")
        for px, py in (path[0], path[-1]):
            circle(d, px, py, 1.5, (200, 190, 120), OUTLINE, 0.6)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    rect(d, cx - 6, cy - 4, cx + 6, cy + 4, (30, 30, 34), OUTLINE, 1)
    for k in range(4):
        rect(d, cx - 5 + k * 3, cy - 5.5, cx - 4 + k * 3, cy - 4, GRAY_L)
        rect(d, cx - 5 + k * 3, cy + 4, cx - 4 + k * 3, cy + 5.5, GRAY_L)


def pipe(d, pts, width, color):
    """Rohr mit Glanzlicht und Flanschen an den Knicken."""
    d.line(P(pts), fill=OUTLINE, width=round(S(width + 2.6)), joint="curve")
    d.line(P(pts), fill=color, width=round(S(width)), joint="curve")
    d.line(P([(x - width * 0.18, y - width * 0.18) for x, y in pts]), fill=shade(color, 1.3),
           width=round(S(width * 0.25)), joint="curve")
    for x, y in pts:
        circle(d, x, y, width * 0.85, shade(color, 0.85), OUTLINE, 1.2)


def draw_inner(d):
    """Mechanisches Innenleben mit Roboter-Gesicht (r < 145)."""
    rnd = random.Random(12)
    circle(d, CX, CY, 145, SLATE)

    # dunkle, gestaffelte Bleche im Hintergrund
    for _ in range(16):
        x, y = rnd.uniform(45, 300), rnd.uniform(45, 300)
        w, h = rnd.uniform(25, 60), rnd.uniform(15, 45)
        bevel_rect(d, x, y, x + w, y + h, SLATE_DARK, 1.2, 1.0)

    # Platinen mit Leiterbahnen
    pcb(d, [(78, 168), (150, 160), (156, 226), (100, 240), (66, 214)], 1)
    pcb(d, [(214, 186), (276, 172), (286, 214), (222, 228)], 2)
    pcb(d, [(203, 262), (242, 286), (222, 320), (184, 302)], 3)
    pcb(d, [(104, 86), (135, 66), (130, 100), (96, 120)], 4)

    # Rohre und Stangen
    pipe(d, [(48, 236), (78, 196), (110, 152)], 8, GRAY_M)
    pipe(d, [(64, 300), (110, 304), (122, 312)], 6, GRAY_D)
    pipe(d, [(226, 324), (262, 300), (302, 282)], 7, GRAY_D)
    pipe(d, [(280, 104), (300, 132), (320, 172)], 6, GRAY_M)
    wrench(d, (80, 290), (106, 206), 9, GRAY_L)
    wrench(d, (312, 248), (300, 296), 6, GRAY_M)

    # Zahnstangen
    rack(d, 212, 156, 266, 168, n=8, color=GRAY_M)
    rack(d, 66, 246, 104, 258, n=6, color=GRAY_D)

    # Spiralfedern
    spiral(d, 86, 140, 2, 15, 3.3, (196, 160, 70))
    spiral(d, 238, 112, 1.5, 9, 2.4, (196, 160, 70))

    # statische Zahnraeder (Hintergrund)
    gear(d, 262, 84, 12, 7, GRAY_M, 0.3)
    gear(d, 160, 322, 11, 6, GRAY_M, 0.0)
    gear(d, 68, 180, 11, 7, GRAY_D, 0.1)

    # Achsen der animierten Zahnraeder
    for g in GEARS:
        circle(d, g[0], g[1], g[2] * 0.3, SLATE_DARK, OUTLINE, 1)

    # Schrauben
    for _ in range(22):
        x, y = rnd.uniform(60, 300), rnd.uniform(60, 300)
        if math.hypot(x - CX, y - CY) < 136:
            screw(d, x, y, 2.3, rnd.uniform(0, 3.1))

    # ---------------- Roboter-Kopf
    # Kopfaufsatz (schwarz, gestuft) mit "Antennen"-Bloecken
    rect(d, 132, 60, 228, 84, BLACK)
    rect(d, 160, 44, 200, 60, BLACK)
    rect(d, 150, 34, 162, 50, BLACK)
    rect(d, 198, 34, 210, 50, BLACK)
    rect(d, 112, 66, 132, 78, BLACK)
    rect(d, 228, 66, 248, 78, BLACK)
    rect(d, 104, 70, 112, 76, BLACK)
    rect(d, 248, 70, 256, 76, BLACK)
    for x in (140, 156, 172, 188, 204, 218):  # Lichtkanten
        rect(d, x, 62, x + 10, 64, (52, 52, 58))
    rect(d, 166, 47, 194, 49, (52, 52, 58))
    circle(d, 156, 38, 2.2, RED, OUTLINE, 0.8)  # Signallampen
    circle(d, 204, 38, 2.2, RED, OUTLINE, 0.8)
    # Stirnplatte mit Lueftungsschlitzen
    bevel_rect(d, 118, 84, 242, 100, GRAY_M)
    for x in range(136, 226, 8):
        if not 166 <= x <= 190:
            rect(d, x, 89, x + 4, 95, OUTLINE)
    screw(d, 126, 92, 2.4, 0.3)
    screw(d, 234, 92, 2.4, 1.2)
    # Augenplatten, Augenflaechen werden von der Firmware gefuellt
    for ex, ey in (EYE_L, EYE_R):
        bevel_rect(d, ex - 8, ey - 4, ex + EYE_W + 8, ey + EYE_H + 6, EYE_PLATE)
        rect(d, ex - 2, ey - 2, ex + EYE_W + 1, ey + EYE_H + 1, OUTLINE)
        rect(d, ex, ey, ex + EYE_W - 1, ey + EYE_H - 1, WHITE)
        for sx in (ex - 5, ex + EYE_W + 4):
            circle(d, sx, ey + EYE_H + 2, 1.3, GRAY_L, OUTLINE, 0.5)
    # Nase / Mittelsaeule mit Leiter
    bevel_rect(d, 171, 100, 189, 176, GRAY_L)
    for y in range(108, 172, 9):
        rect(d, 174, y, 186, y + 3, OUTLINE)
    # Wangen mit Gittern
    for x0 in (124, 192):
        bevel_rect(d, x0, 134, x0 + 44, 166, GRAY_M)
        for k in range(4):
            rect(d, x0 + 9, 140 + k * 6, x0 + 35, 142.5 + k * 6, OUTLINE)
        for sx, sy in ((x0 + 4.5, 138.5), (x0 + 39.5, 138.5), (x0 + 4.5, 161.5), (x0 + 39.5, 161.5)):
            screw(d, sx, sy, 1.8, 0.8)
    # Kinn-Gestaenge hinter dem Mund
    bevel_rect(d, 170, 230, 190, 302, GRAY_D)
    for y in range(240, 296, 10):
        rect(d, 173, y, 187, y + 3, OUTLINE)
    pipe(d, [(146, 252), (214, 252)], 4, GRAY_D)

    # leichte Vignette zum Rand hin (Tiefe)
    for k in range(10):
        rr = 145 - k * 1.2
        d.ellipse([S(CX - rr), S(CY - rr), S(CX + rr), S(CY + rr)], outline=(0, 0, 0), width=round(S(0.6)))


def draw_track(d):
    """Aeusserer Minutenring mit rotem Segment, Ticks, Ziffern."""
    circle(d, CX, CY, 182, BLACK)
    # rotes Segment von 45 bis ~59 Minuten
    r_in, r_out = 150, 180
    pts = []
    m0, m1 = 45.6, 59.2
    steps = 80
    for i in range(steps + 1):
        pts.append(polar(r_out, m0 + (m1 - m0) * i / steps))
    for i in range(steps, -1, -1):
        pts.append(polar(r_in, m0 + (m1 - m0) * i / steps))
    poly(d, pts, RED)

    # Ticks
    for m in range(60):
        if m in (0, 15, 30, 45):
            continue
        major = m % 5 == 0
        r0, r1 = (152, 177) if major else (161, 176)
        hw = 3.4 if major else 1.7
        a = math.radians(m * 6)
        ca, sa = math.cos(a), math.sin(a)
        local = [(-hw, r0), (hw, r0), (hw, r1), (-hw, r1)]
        world = [(CX + px * ca + py * sa, CY + px * sa - py * ca) for px, py in local]
        poly(d, world, WHITE)

    # Dreieck bei 9 Uhr (zeigt nach innen)
    a = polar(154, 45)
    b = polar(177, 45 - 1.3)
    c = polar(177, 45 + 1.3)
    poly(d, [a, b, c], WHITE)

    # Ziffern
    f = font(S(31))
    for txt, m in (("12", 0), ("3", 15), ("6", 30)):
        x, y = polar(160, m)
        d.text((S(x), S(y)), txt, font=f, fill=WHITE, anchor="mm")

    # weisse Trennlinie + schwarzer Spalt zum Innenleben
    circle(d, CX, CY, 149.5, WHITE)
    circle(d, CX, CY, 146.5, BLACK)


def render_background():
    img = Image.new("RGB", (W * SS, W * SS), BLACK)
    d = ImageDraw.Draw(img)
    draw_track(d)
    draw_inner(d)
    return img.resize((W, W), Image.LANCZOS)


# ---------------------------------------------------------------- Vorschau der animierten Teile
def draw_animated_preview(img, hh=10, mm=8, look=0.4, mouth_open=0.7):
    big = img.resize((W * SS, W * SS), Image.NEAREST)
    d = ImageDraw.Draw(big)
    for gx, gy, gr, gt, gc, gdir in GEARS:
        gear(d, gx, gy, gr, gt, gc, 0.3 * gdir * 30 / gr)
    # Mund
    bot = MOUTH_BOTTOM_CLOSED + (MOUTH_BOTTOM_OPEN - MOUTH_BOTTOM_CLOSED) * mouth_open
    rect(d, MOUTH_X0, MOUTH_TOP, MOUTH_X1, bot, RED)
    rect(d, MOUTH_X0 + 5, MOUTH_TOP + 5, MOUTH_X1 - 5, bot - 5, (0, 0, 0))
    ix0, ix1, iy0, iy1 = MOUTH_X0 + 5, MOUTH_X1 - 5, MOUTH_TOP + 5, bot - 5
    mid = (ix0 + ix1) / 2
    poly(d, [(ix0, iy0), (mid - 1, iy0), (ix0 + 3, iy0 + 14)], WHITE)
    poly(d, [(mid + 1, iy0), (ix1, iy0), (ix1 - 3, iy0 + 14)], WHITE)
    tw = (ix1 - ix0) / 3
    for k in range(3):
        x0 = ix0 + k * tw
        poly(d, [(x0, iy1), (x0 + tw, iy1), (x0 + tw / 2, iy1 - 10)], WHITE)
    # Augen
    for ex, ey in (EYE_L, EYE_R):
        cx = ex + EYE_W / 2 + look * 8
        cy = ey + EYE_H / 2
        circle(d, cx, cy, 8, RED)
        circle(d, cx, cy, 3.5, (0, 0, 0))
    # Zeiger
    def hand(angle_deg, length, width, color):
        a = math.radians(angle_deg)
        tip = (CX + length * math.sin(a), CY - length * math.cos(a))
        tail = (CX - 14 * math.sin(a), CY + 14 * math.cos(a))
        thick_line(d, tail, tip, width, color, OUTLINE, 2)
    hand((hh % 12 + mm / 60) * 30, 88, 12, WHITE)
    hand(mm * 6, 128, 9, WHITE)
    circle(d, CX, CY, 10, OUTLINE)
    circle(d, CX, CY, 5, WHITE)
    out = big.resize((W, W), Image.LANCZOS)
    # runde Maske wie das echte Display
    mask = Image.new("L", (W * SS, W * SS), 0)
    ImageDraw.Draw(mask).ellipse([0, 0, W * SS - 1, W * SS - 1], fill=255)
    mask = mask.resize((W, W), Image.LANCZOS)
    bg = Image.new("RGB", (W, W), (255, 255, 255))
    bg.paste(out, (0, 0), mask)
    return bg


# ---------------------------------------------------------------- Export
def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def write_bg_header(img, path):
    px = img.load()
    vals = [rgb565(*px[x, y]) for y in range(W) for x in range(W)]
    with open(path, "w", newline="\n") as f:
        f.write("// AUTO-GENERIERT von tools/make_dial.py - nicht von Hand aendern\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write(f"#define DIAL_W {W}\n#define DIAL_H {W}\n\n")
        f.write(f"static const uint16_t dial_bg[{W * W}] = {{\n")
        for i in range(0, len(vals), 18):
            f.write("  " + ",".join(f"0x{v:04X}" for v in vals[i:i + 18]) + ",\n")
        f.write("};\n")


def c565(c):
    return f"0x{rgb565(*c):04X}"


def write_layout_header(path):
    lines = [
        "// AUTO-GENERIERT von tools/make_dial.py - nicht von Hand aendern",
        "#pragma once",
        "",
        f"#define DIAL_CX {int(CX)}",
        f"#define DIAL_CY {int(CY)}",
        "",
        f"#define EYE_W {EYE_W}",
        f"#define EYE_H {EYE_H}",
        f"#define EYE_L_X {EYE_L[0]}",
        f"#define EYE_L_Y {EYE_L[1]}",
        f"#define EYE_R_X {EYE_R[0]}",
        f"#define EYE_R_Y {EYE_R[1]}",
        "",
        f"#define MOUTH_X0 {MOUTH_X0}",
        f"#define MOUTH_X1 {MOUTH_X1}",
        f"#define MOUTH_TOP {MOUTH_TOP}",
        f"#define MOUTH_BOTTOM_CLOSED {MOUTH_BOTTOM_CLOSED}",
        f"#define MOUTH_BOTTOM_OPEN {MOUTH_BOTTOM_OPEN}",
        f"#define MOUTH_REG_X0 {MOUTH_REGION[0]}",
        f"#define MOUTH_REG_Y0 {MOUTH_REGION[1]}",
        f"#define MOUTH_REG_X1 {MOUTH_REGION[2]}",
        f"#define MOUTH_REG_Y1 {MOUTH_REGION[3]}",
        "",
        f"#define COL_WHITE {c565(WHITE)}",
        f"#define COL_RED {c565(RED)}",
        f"#define COL_OUTLINE {c565(OUTLINE)}",
        f"#define COL_LID {c565(GRAY_M)}",
        f"#define COL_SLATE_DARK {c565(SLATE_DARK)}",
        "",
        "struct GearDef { int16_t cx, cy, r; uint8_t teeth; uint16_t color; int8_t dir; };",
        f"#define GEAR_COUNT {len(GEARS)}",
        "static const GearDef GEAR_DEFS[GEAR_COUNT] = {",
    ]
    for gx, gy, gr, gt, gc, gd in GEARS:
        lines.append(f"  {{{gx}, {gy}, {gr}, {gt}, {c565(gc)}, {gd}}},")
    lines.append("};")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def embed_in_simulator(png_path, html_path):
    """Hintergrund als data-URI in docs/simulator.html einsetzen (Seite funktioniert dann ohne Nebendateien)."""
    import base64
    import re
    if not os.path.exists(html_path):
        return
    with open(png_path, "rb") as f:
        uri = "data:image/png;base64," + base64.b64encode(f.read()).decode("ascii")
    with open(html_path, encoding="utf-8") as f:
        html = f.read()
    html = re.sub(r"bg\.src = '[^']*';", lambda m: f"bg.src = '{uri}';", html, count=1)
    with open(html_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(html)


def main():
    inc = os.path.join(ROOT, "firmware", "include")
    docs = os.path.join(ROOT, "docs")
    os.makedirs(inc, exist_ok=True)
    os.makedirs(docs, exist_ok=True)
    bg = render_background()
    write_bg_header(bg, os.path.join(inc, "dial_bg.h"))
    write_layout_header(os.path.join(inc, "dial_layout.h"))
    bg.save(os.path.join(docs, "dial_background.png"))
    draw_animated_preview(bg).save(os.path.join(docs, "dial_preview.png"))
    embed_in_simulator(os.path.join(docs, "dial_background.png"), os.path.join(docs, "simulator.html"))
    print("ok:", inc, docs)


if __name__ == "__main__":
    sys.exit(main())
