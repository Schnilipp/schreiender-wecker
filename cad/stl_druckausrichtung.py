#!/usr/bin/env python3
"""
Erzeugt die Druckteile in cad/druckteile/: pro Gehaeuseteil eine STL und eine 3MF in
Druckorientierung (ohne Stuetzen druckbar, auf dem Bett bei z = 0) plus ein Vorschaubild.

Aufrufe:
  python cad/stl_druckausrichtung.py <ordner_mit_fusion_stl>
      Fusion-Export (Modellkoordinaten) drehen, aufs Bett legen, STL + 3MF + PNG schreiben.
  python cad/stl_druckausrichtung.py --nur-extras
      Aus den vorhandenen STLs in cad/druckteile/ nur 3MF und Vorschaubilder neu erzeugen.

Benoetigt: pip install trimesh numpy pillow networkx lxml
"""
import math
import os
import sys

import numpy as np
import trimesh
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
DST = os.path.join(HERE, "druckteile")

# Fusion-Komponente -> (Dateiname, Drehungen in Druckorientierung)
PARTS = {
    "Frontring": ("1_frontring", [("x", 180)]),               # Front nach unten
    "Gehaeuse": ("2_gehaeuse_mit_sockel", []),                # Rueckwand liegt schon unten
    "Stecker-Attrappe": ("3_stecker_attrappe", [("y", -90)]),  # Zapfen nach unten
    "Weckerknopf": ("4_weckerknopf", [("z", -140), ("y", -90)]),  # sitzt bei 140 Grad, aufrichten
}
AXES = {"x": [1, 0, 0], "y": [0, 1, 0], "z": [0, 0, 1]}


def orient(src_dir):
    os.makedirs(DST, exist_ok=True)
    for comp, (name, rots) in PARTS.items():
        m = trimesh.load(os.path.join(src_dir, comp + ".stl"))
        for ax, deg in rots:
            m.apply_transform(trimesh.transformations.rotation_matrix(math.radians(deg), AXES[ax]))
        b = m.bounds
        m.apply_translation([-(b[0][0] + b[1][0]) / 2, -(b[0][1] + b[1][1]) / 2, -b[0][2]])
        m.export(os.path.join(DST, name + ".stl"))


def render(mesh, size=520):
    """Kleiner Z-Buffer-Renderer: Teil schraeg von oben auf einer Druckplatte."""
    ext = float(max(mesh.extents[:2].max(), mesh.extents[2]))
    a, e = math.radians(-35), math.radians(-58)
    rz = np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]])
    rx = np.array([[1, 0, 0], [0, math.cos(e), -math.sin(e)], [0, math.sin(e), math.cos(e)]])
    R = rx @ rz
    c = mesh.bounds.mean(axis=0)
    scale = size * 0.55 / ext
    img = np.full((size, size, 3), 246.0)
    zbuf = np.full((size, size), -1e9)

    def draw(v, f, col, flat_light=None):
        v = (v - c) @ R.T
        P = np.c_[v[:, 0] * scale + size / 2, -v[:, 1] * scale + size / 2, v[:, 2]]
        tri, tv = P[f], v[f]
        n = np.cross(tv[:, 1] - tv[:, 0], tv[:, 2] - tv[:, 0])
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        light = np.array([0.35, 0.55, 0.8]); light /= np.linalg.norm(light)
        shade = 0.32 + 0.68 * np.clip(n @ light, 0, 1) if flat_light is None else np.full(len(f), flat_light)
        for t, s, nz in zip(tri, shade, n[:, 2]):
            if nz <= 0:
                continue
            x0, x1 = int(max(0, t[:, 0].min())), int(min(size - 1, t[:, 0].max()) + 1)
            y0, y1 = int(max(0, t[:, 1].min())), int(min(size - 1, t[:, 1].max()) + 1)
            if x0 >= x1 or y0 >= y1:
                continue
            xs, ys = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
            (ax_, ay, az), (bx, by, bz), (cx, cy, cz) = t
            d = (by - cy) * (ax_ - cx) + (cx - bx) * (ay - cy)
            if abs(d) < 1e-9:
                continue
            w0 = ((by - cy) * (xs - cx) + (cx - bx) * (ys - cy)) / d
            w1 = ((cy - ay) * (xs - cx) + (ax_ - cx) * (ys - cy)) / d
            w2 = 1 - w0 - w1
            inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
            z = w0 * az + w1 * bz + w2 * cz
            zb = zbuf[y0:y1, x0:x1]
            upd = inside & (z > zb)
            zb[upd] = z[upd]
            img[y0:y1, x0:x1][upd] = np.array(col, float) * s

    # Druckplatte
    pw = ext * 0.8
    plate = trimesh.creation.box(extents=[2 * pw, 2 * pw, 0.4])
    plate.apply_translation([c[0], c[1], -0.25])
    draw(np.asarray(plate.vertices), np.asarray(plate.faces), (205, 210, 218))
    draw(np.asarray(mesh.vertices), np.asarray(mesh.faces), (70, 72, 80))
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


def extras():
    for _, (name, _) in PARTS.items():
        stl = os.path.join(DST, name + ".stl")
        m = trimesh.load(stl)
        scene = trimesh.Scene()
        scene.add_geometry(m, node_name=name, geom_name=name)
        scene.export(os.path.join(DST, name + ".3mf"))
        im = render(m)
        e = m.extents
        ImageDraw.Draw(im).text((12, 10), f"{name}   {e[0]:.1f} x {e[1]:.1f} x {e[2]:.1f} mm", fill=(30, 30, 34))
        im.save(os.path.join(DST, name + ".png"))
        print(f"{name:24s} {e[0]:6.1f} x {e[1]:6.1f} x {e[2]:6.1f} mm  "
              f"{m.volume / 1000:5.1f} cm3  einzelner Koerper={len(m.split(only_watertight=False)) == 1}  "
              f"wasserdicht={m.is_watertight}")


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    if sys.argv[1] != "--nur-extras":
        orient(sys.argv[1])
    extras()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
