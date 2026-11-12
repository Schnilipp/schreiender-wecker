#!/usr/bin/env python3
"""
Dreht die aus Fusion exportierten STL-Dateien in Druckorientierung (ohne Stuetzen druckbar)
und legt sie auf das Druckbett (z = 0).

Aufruf: python stl_druckausrichtung.py <ordner_mit_fusion_stl> [zielordner]
Benoetigt: pip install trimesh numpy
"""
import math
import os
import sys

import trimesh

ROT = {
    # Frontring: Front nach unten (180 Grad um X)
    "Frontring": [("x", 180)],
    # Gehaeuse: Rueckwand liegt schon unten
    "Gehaeuse": [],
    # Stecker-Attrappe: Zapfen nach unten, Stifte nach oben
    "Stecker-Attrappe": [("y", -90)],
    # Weckerknopf: sitzt bei 140 Grad -> erst auf +X drehen, dann aufrichten
    "Weckerknopf": [("z", -140), ("y", -90)],
}
NAMES = {"Frontring": "1_frontring", "Gehaeuse": "2_gehaeuse_mit_sockel",
         "Stecker-Attrappe": "3_stecker_attrappe", "Weckerknopf": "4_weckerknopf"}
AXES = {"x": [1, 0, 0], "y": [0, 1, 0], "z": [0, 0, 1]}


def main():
    src = sys.argv[1]
    dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "stl")
    os.makedirs(dst, exist_ok=True)
    for name, rots in ROT.items():
        m = trimesh.load(os.path.join(src, name + ".stl"))
        for ax, deg in rots:
            m.apply_transform(trimesh.transformations.rotation_matrix(math.radians(deg), AXES[ax]))
        b = m.bounds
        m.apply_translation([-(b[0][0] + b[1][0]) / 2, -(b[0][1] + b[1][1]) / 2, -b[0][2]])
        out = os.path.join(dst, NAMES[name] + ".stl")
        m.export(out)
        e = m.extents
        print(f"{NAMES[name]:24s} {e[0]:6.1f} x {e[1]:6.1f} x {e[2]:6.1f} mm  wasserdicht={m.is_watertight}")


if __name__ == "__main__":
    main()
