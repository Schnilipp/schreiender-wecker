#pragma once
// Kleiner Software-Rasterizer mit Kantenglaettung (Anti-Aliasing).
// Arbeitet nur mit Ganzzahlen pro Pixel (ESP32-C3 hat keine FPU).
// Gezeichnet wird in einen Streifen-Puffer (Canvas), der danach per SPI
// an das Display geht. Alle Koordinaten sind Bildschirm-Koordinaten.
#include <stdint.h>

struct Canvas {
  uint16_t *buf;          // w*h Pixel RGB565
  int16_t x0, y0, w, h;   // Lage des Puffers auf dem Bildschirm
  // Clip-Rechteck (Bildschirm-Koordinaten, x1/y1 exklusiv)
  int16_t cx0, cy0, cx1, cy1;

  void resetClip() { cx0 = x0; cy0 = y0; cx1 = x0 + w; cy1 = y0 + h; }
  // Clip auf Schnittmenge mit Rechteck setzen
  void clipTo(int x0_, int y0_, int x1_, int y1_);
};

uint16_t blend565(uint16_t dst, uint16_t src, uint8_t alpha);

void fillRect(Canvas &c, int x0, int y0, int x1, int y1, uint16_t color);
void fillCircle(Canvas &c, float cx, float cy, float r, uint16_t color);
void fillCapsule(Canvas &c, float ax, float ay, float bx, float by, float r, uint16_t color);
// konvexes Polygon, xy = {x0,y0,x1,y1,...}
void fillConvex(Canvas &c, const float *xy, int n, uint16_t color);

// Kreisring-Bogen der Breite 2*hw um den Radius rMid. Winkel in Radiant im
// Uhrzeigersinn ab 12 Uhr, 0 <= a0 < a1 <= 2*pi (a0 = 0, a1 = 2*pi: ganzer Ring).
void fillRingArc(Canvas &c, float cx, float cy, float rMid, float hw, float a0, float a1, uint16_t color);

// Zahnrad (mit schwarzer Kontur), angle in Radiant
void drawGear(Canvas &c, float cx, float cy, float r, int teeth, float angle,
              uint16_t color, uint16_t outline, uint16_t hole);
