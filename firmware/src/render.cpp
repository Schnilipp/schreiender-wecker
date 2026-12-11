#include "render.h"

#include <math.h>

// Fixpunkt: Q4 = 1/16 Pixel
static constexpr int Q = 16;
static constexpr int HALF = 8;

static inline int toQ(float v) { return (int)lroundf(v * Q); }
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

void Canvas::clipTo(int x0_, int y0_, int x1_, int y1_) {
  cx0 = imax(cx0, x0_);
  cy0 = imax(cy0, y0_);
  cx1 = imin(cx1, x1_);
  cy1 = imin(cy1, y1_);
}

uint16_t blend565(uint16_t d, uint16_t s, uint8_t a) {
  if (a == 255) return s;
  if (a == 0) return d;
  uint32_t ia = 255 - a;
  uint32_t r = (((s >> 11) & 0x1F) * a + ((d >> 11) & 0x1F) * ia) / 255;
  uint32_t g = (((s >> 5) & 0x3F) * a + ((d >> 5) & 0x3F) * ia) / 255;
  uint32_t b = ((s & 0x1F) * a + (d & 0x1F) * ia) / 255;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// Pixel-Bounding-Box auf Clip begrenzen. false = nichts zu tun
static bool clipBox(const Canvas &c, int &x0, int &y0, int &x1, int &y1) {
  x0 = imax(x0, c.cx0);
  y0 = imax(y0, c.cy0);
  x1 = imin(x1, c.cx1);
  y1 = imin(y1, c.cy1);
  return x0 < x1 && y0 < y1;
}

static inline void plot(Canvas &c, int x, int y, uint16_t col, int cov16) {
  // cov16: Abdeckung 0..16
  if (cov16 <= 0) return;
  uint16_t &p = c.buf[(y - c.y0) * c.w + (x - c.x0)];
  p = cov16 >= 16 ? col : blend565(p, col, (uint8_t)(cov16 * 16 - 1));
}

void fillRect(Canvas &c, int x0, int y0, int x1, int y1, uint16_t color) {
  if (!clipBox(c, x0, y0, x1, y1)) return;
  for (int y = y0; y < y1; y++) {
    uint16_t *row = &c.buf[(y - c.y0) * c.w - c.x0];
    for (int x = x0; x < x1; x++) row[x] = color;
  }
}

// Abdeckung aus quadratischem Abstand zu einem Kreis (Radius rq in Q4)
static inline int circleCov(int32_t d2, int32_t rq, int32_t in2, int32_t out2) {
  if (d2 <= in2) return 16;
  if (d2 >= out2) return 0;
  // d - r  ~=  (d^2 - r^2) / (2r)
  int32_t dr = (d2 - rq * rq) / (2 * rq);
  return HALF - dr;
}

void fillCircle(Canvas &c, float fcx, float fcy, float r, uint16_t color) {
  int x0 = (int)floorf(fcx - r - 1), x1 = (int)ceilf(fcx + r + 1);
  int y0 = (int)floorf(fcy - r - 1), y1 = (int)ceilf(fcy + r + 1);
  if (!clipBox(c, x0, y0, x1, y1)) return;
  int32_t cx = toQ(fcx), cy = toQ(fcy), rq = imax(toQ(r), 1);
  int32_t in2 = (rq - HALF) > 0 ? (rq - HALF) * (rq - HALF) : 0;
  int32_t out2 = (rq + HALF) * (rq + HALF);
  for (int y = y0; y < y1; y++) {
    int32_t dy = y * Q + HALF - cy;
    for (int x = x0; x < x1; x++) {
      int32_t dx = x * Q + HALF - cx;
      plot(c, x, y, color, circleCov(dx * dx + dy * dy, rq, in2, out2));
    }
  }
}

void fillCapsule(Canvas &c, float fax, float fay, float fbx, float fby, float r, uint16_t color) {
  int x0 = (int)floorf(fminf(fax, fbx) - r - 1), x1 = (int)ceilf(fmaxf(fax, fbx) + r + 1);
  int y0 = (int)floorf(fminf(fay, fby) - r - 1), y1 = (int)ceilf(fmaxf(fay, fby) + r + 1);
  if (!clipBox(c, x0, y0, x1, y1)) return;
  int32_t ax = toQ(fax), ay = toQ(fay), bx = toQ(fbx), by = toQ(fby);
  int32_t rq = imax(toQ(r), 1);
  int32_t abx = bx - ax, aby = by - ay;
  int32_t len2 = abx * abx + aby * aby;  // Q8
  float flen = sqrtf((float)len2);
  // 1/len in Q20, damit Abstand = |kreuz| * invLen >> 20  (in Q4)
  int64_t invLen = flen > 0.5f ? (int64_t)((float)(1 << 20) / flen) : 0;
  int32_t in2 = (rq - HALF) > 0 ? (rq - HALF) * (rq - HALF) : 0;
  int32_t out2 = (rq + HALF) * (rq + HALF);

  for (int y = y0; y < y1; y++) {
    int32_t py = y * Q + HALF;
    for (int x = x0; x < x1; x++) {
      int32_t px = x * Q + HALF;
      int32_t apx = px - ax, apy = py - ay;
      int32_t t = apx * abx + apy * aby;
      int cov;
      if (t <= 0 || len2 == 0) {
        cov = circleCov(apx * apx + apy * apy, rq, in2, out2);
      } else if (t >= len2) {
        int32_t bpx = px - bx, bpy = py - by;
        cov = circleCov(bpx * bpx + bpy * bpy, rq, in2, out2);
      } else {
        int32_t cross = apx * aby - apy * abx;
        if (cross < 0) cross = -cross;
        int32_t d = (int32_t)(((int64_t)cross * invLen) >> 20);
        cov = rq + HALF - d;
        if (cov > 16) cov = 16;
      }
      plot(c, x, y, color, cov);
    }
  }
}

void fillConvex(Canvas &c, const float *xy, int n, uint16_t color) {
  if (n < 3 || n > 8) return;
  float minx = xy[0], maxx = xy[0], miny = xy[1], maxy = xy[1];
  float area = 0;
  for (int i = 0; i < n; i++) {
    float x = xy[2 * i], y = xy[2 * i + 1];
    float nx = xy[2 * ((i + 1) % n)], ny = xy[2 * ((i + 1) % n) + 1];
    area += x * ny - nx * y;
    minx = fminf(minx, x); maxx = fmaxf(maxx, x);
    miny = fminf(miny, y); maxy = fmaxf(maxy, y);
  }
  int x0 = (int)floorf(minx) - 1, x1 = (int)ceilf(maxx) + 1;
  int y0 = (int)floorf(miny) - 1, y1 = (int)ceilf(maxy) + 1;
  if (!clipBox(c, x0, y0, x1, y1)) return;

  // Kanten: Innen-Normale in Q12, Abstand in Q4
  int32_t vx[8], vy[8], nxq[8], nyq[8];
  float sgn = area > 0 ? 1.f : -1.f;
  for (int i = 0; i < n; i++) {
    float ax = xy[2 * i], ay = xy[2 * i + 1];
    float bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1];
    float ex = bx - ax, ey = by - ay;
    float l = sqrtf(ex * ex + ey * ey);
    if (l < 1e-4f) l = 1e-4f;
    // Bildschirm: y nach unten. Fuer area>0 liegt das Innere links: n = (-ey, ex)
    nxq[i] = (int32_t)lroundf(-ey / l * 4096.f * sgn);
    nyq[i] = (int32_t)lroundf(ex / l * 4096.f * sgn);
    vx[i] = toQ(ax);
    vy[i] = toQ(ay);
  }
  for (int y = y0; y < y1; y++) {
    int32_t py = y * Q + HALF;
    for (int x = x0; x < x1; x++) {
      int32_t px = x * Q + HALF;
      int32_t dmin = 1 << 20;
      for (int i = 0; i < n; i++) {
        int32_t d = ((px - vx[i]) * nxq[i] + (py - vy[i]) * nyq[i]) >> 12;
        if (d < dmin) dmin = d;
        if (dmin <= -HALF) break;
      }
      plot(c, x, y, color, dmin + HALF);
    }
  }
}

// Liegt P (relativ zum Mittelpunkt, Q4) im Uhrzeigersinn hoechstens beim Winkel des
// Einheitsvektors D (Q12)? big = Winkel > pi. Bildschirm-y zeigt nach unten.
static inline bool upToAngle(int32_t dx, int32_t dy, int32_t Dx, int32_t Dy, bool big) {
  int32_t cpd = dx * Dy - dy * Dx;  // > 0: D liegt im Uhrzeigersinn hinter P
  return big ? !(cpd < 0 && dx < 0) : (dx >= 0 && cpd >= 0);
}

// Abdeckung 0..16 an einer radialen Bogenkante (Winkel mit Einheitsvektor D).
// startEdge: der Bogen liegt im Uhrzeigersinn hinter der Kante, sonst davor.
static inline int edgeCov(int32_t dx, int32_t dy, int32_t Dx, int32_t Dy, bool big, bool startEdge) {
  int32_t dot = dx * Dx + dy * Dy;
  int32_t s = (Dx * dy - Dy * dx) >> 12;  // Abstand zur Kante in Q4, > 0 = im Uhrzeigersinn dahinter
  if (dot > 0 && s > -HALF && s < HALF) return startEdge ? HALF + s : HALF - s;  // geglaettet
  bool before = upToAngle(dx, dy, Dx, Dy, big);
  return (startEdge ? !before : before) ? 16 : 0;
}

void fillRingArc(Canvas &c, float fcx, float fcy, float rMid, float hw, float a0, float a1, uint16_t color) {
  const float TWO_PI_F = 2.f * (float)M_PI;
  if (a1 <= a0 || hw <= 0.f) return;
  const float ro = rMid + hw, ri = rMid - hw;
  int x0 = (int)floorf(fcx - ro - 1), x1 = (int)ceilf(fcx + ro + 1);
  int y0 = (int)floorf(fcy - ro - 1), y1 = (int)ceilf(fcy + ro + 1);
  if (!clipBox(c, x0, y0, x1, y1)) return;
  {
    // Bereich liegt ganz im Innenloch (Augen, Mund, Zahnraeder)? -> sofort fertig
    const float fx = fmaxf(fabsf(x0 - fcx), fabsf(x1 - fcx)), fy = fmaxf(fabsf(y0 - fcy), fabsf(y1 - fcy));
    if (ri > 1.f && fx * fx + fy * fy < (ri - 1.f) * (ri - 1.f)) return;
  }
  const bool test0 = a0 > 0.f, test1 = a1 < TWO_PI_F;
  const int32_t d0x = (int32_t)lroundf(sinf(a0) * 4096.f), d0y = (int32_t)lroundf(-cosf(a0) * 4096.f);
  const int32_t d1x = (int32_t)lroundf(sinf(a1) * 4096.f), d1y = (int32_t)lroundf(-cosf(a1) * 4096.f);
  const bool big0 = a0 > (float)M_PI, big1 = a1 > (float)M_PI;
  const int32_t cx = toQ(fcx), cy = toQ(fcy);
  const int32_t rqo = toQ(ro), rqi = imax(toQ(ri), 1);
  const int32_t in2o = (rqo - HALF) * (rqo - HALF), out2o = (rqo + HALF) * (rqo + HALF);
  const int32_t in2i = (rqi - HALF) > 0 ? (rqi - HALF) * (rqi - HALF) : 0, out2i = (rqi + HALF) * (rqi + HALF);
  const float rOut = ro + 1.f, rIn = ri - 1.f;

  for (int y = y0; y < y1; y++) {
    // pro Zeile nur die beiden Spannen, die den Ring schneiden (Innenloch ueberspringen)
    const float fy = y + 0.5f - fcy;
    if (fabsf(fy) >= rOut) continue;
    const float xo = sqrtf(rOut * rOut - fy * fy);
    const float xi = (rIn > 0.f && fabsf(fy) < rIn) ? sqrtf(rIn * rIn - fy * fy) : 0.f;
    const int32_t dy = y * Q + HALF - cy;
    for (int side = 0; side < (xi > 0.f ? 2 : 1); side++) {
      int sx0, sx1;
      if (xi <= 0.f) sx0 = (int)floorf(fcx - xo), sx1 = (int)ceilf(fcx + xo);
      else if (side == 0) sx0 = (int)floorf(fcx - xo), sx1 = (int)ceilf(fcx - xi);
      else sx0 = (int)floorf(fcx + xi), sx1 = (int)ceilf(fcx + xo);
      sx0 = imax(sx0, x0);
      sx1 = imin(sx1, x1);
      for (int x = sx0; x < sx1; x++) {
        const int32_t dx = x * Q + HALF - cx;
        const int32_t d2 = dx * dx + dy * dy;
        int cov = circleCov(d2, rqo, in2o, out2o) - circleCov(d2, rqi, in2i, out2i);
        if (cov <= 0) continue;
        if (test0) cov = imin(cov, edgeCov(dx, dy, d0x, d0y, big0, true));
        if (test1 && cov > 0) cov = imin(cov, edgeCov(dx, dy, d1x, d1y, big1, false));
        plot(c, x, y, color, cov);
      }
    }
  }
}

static void gearTooth(Canvas &c, float cx, float cy, float ca, float sa, float r0, float r1,
                      float hw0, float hw1, float grow, uint16_t color) {
  float local[8] = {r0, -hw0 - grow, r1 + grow, -hw1 - grow, r1 + grow, hw1 + grow, r0, hw0 + grow};
  float w[8];
  for (int i = 0; i < 4; i++) {
    float lx = local[2 * i], ly = local[2 * i + 1];
    w[2 * i] = cx + lx * ca - ly * sa;
    w[2 * i + 1] = cy + lx * sa + ly * ca;
  }
  fillConvex(c, w, 4, color);
}

void drawGear(Canvas &c, float cx, float cy, float r, int teeth, float angle,
              uint16_t color, uint16_t outline, uint16_t hole) {
  // Bounding-Box-Test vorab (spart die Zahn-Schleife)
  if (cx + r + 2 < c.cx0 || cx - r - 2 > c.cx1 || cy + r + 2 < c.cy0 || cy - r - 2 > c.cy1) return;
  const float body = r * 0.78f;
  const float tw = 2.f * (float)M_PI * body / teeth * 0.5f;
  const float hw0 = tw * 0.62f, hw1 = tw * 0.38f;
  const float ow = 1.4f;  // Konturbreite
  float ca[16], sa[16];
  if (teeth > 16) teeth = 16;
  for (int k = 0; k < teeth; k++) {
    float a = angle + 2.f * (float)M_PI * k / teeth;
    ca[k] = cosf(a);
    sa[k] = sinf(a);
  }
  for (int k = 0; k < teeth; k++) gearTooth(c, cx, cy, ca[k], sa[k], body - 2, r, hw0, hw1, ow, outline);
  fillCircle(c, cx, cy, body + ow, outline);
  for (int k = 0; k < teeth; k++) gearTooth(c, cx, cy, ca[k], sa[k], body - 2, r, hw0, hw1, 0, color);
  fillCircle(c, cx, cy, body, color);
  // innerer Ring etwas dunkler
  uint16_t darker = blend565(color, 0x0000, 46);
  fillCircle(c, cx, cy, body * 0.62f + 1.f, outline);
  fillCircle(c, cx, cy, body * 0.62f, darker);
  // Speichen-Andeutung (3 Loecher)
  for (int k = 0; k < 3; k++) {
    float a = angle + 2.f * (float)M_PI * k / 3.f + 0.5f;
    fillCircle(c, cx + cosf(a) * body * 0.42f, cy + sinf(a) * body * 0.42f, body * 0.12f, hole);
  }
  fillCircle(c, cx, cy, body * 0.22f + 1.f, outline);
  fillCircle(c, cx, cy, body * 0.22f, hole);
}
