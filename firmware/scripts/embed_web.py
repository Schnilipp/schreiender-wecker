# PlatformIO-Pre-Script: packt web/index.html gzip-komprimiert in include/webpage.h.
# Laeuft automatisch vor jedem Build (platformio.ini: extra_scripts = pre:scripts/embed_web.py).
# Kann auch direkt aufgerufen werden: python scripts/embed_web.py
import gzip
import os

try:
    Import("env")  # noqa: F821  (von PlatformIO bereitgestellt)
    ROOT = env["PROJECT_DIR"]  # noqa: F821
except NameError:
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SRC = os.path.join(ROOT, "web", "index.html")
DST = os.path.join(ROOT, "include", "webpage.h")


def main():
    with open(SRC, "rb") as f:
        raw = f.read()
    data = gzip.compress(raw, compresslevel=9, mtime=0)  # mtime=0 -> reproduzierbar
    lines = [
        "// AUTO-GENERIERT von scripts/embed_web.py aus web/index.html - nicht von Hand aendern",
        "#pragma once",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "",
        f"static const size_t INDEX_HTML_GZ_LEN = {len(data)};  // unkomprimiert {len(raw)} Bytes",
        "static const uint8_t INDEX_HTML_GZ[] = {",
    ]
    for i in range(0, len(data), 24):
        lines.append("  " + ",".join(str(b) for b in data[i:i + 24]) + ",")
    lines.append("};")
    text = "\n".join(lines) + "\n"
    old = open(DST, encoding="utf-8").read() if os.path.exists(DST) else ""
    if old != text:  # nur schreiben, wenn sich etwas geaendert hat (kein unnoetiger Rebuild)
        with open(DST, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"webpage.h: {len(raw)} -> {len(data)} Bytes (gzip)")


main()
