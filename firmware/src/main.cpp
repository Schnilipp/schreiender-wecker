// ============================================================================
//  Der seltsame Wecker
//  ESP32-C3 SuperMini + 2,1" Rund-Display GC9B72 (360x360, SPI)
//
//  - Uhrzeit per WLAN/NTP (WLAN-Einrichtung ueber Hotspot, WiFiManager)
//  - Webinterface unter http://seltsamer-wecker.local: Einstellungen,
//    Weckzeiten, Schlafenszeit, Test-Schrei, Firmware-Update, Anleitung
//  - Animiertes Zifferblatt: Augen schauen umher und blinzeln,
//    Mund geht auf und zu, Zahnraeder drehen sich
//  - Weckzeit / volle Stunde: der Wecker "schreit" (Mund weit auf, Wackeln,
//    optional mit Ton)
//  - Timer und Pomodoro: farbiger Fortschrittsring, am Ende Schrei, sanfter
//    Ton oder still
//
//  Rendering: Das statische Zifferblatt liegt als Bild im Flash (dial_bg.h).
//  Pro Frame werden nur die Bereiche neu berechnet, die sich bewegen
//  (Augen, Mund, Zahnraeder, Zeiger) - streifenweise in einen kleinen Puffer.
// ============================================================================
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Arduino_GC9B72.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <esp_random.h>
#include <sys/time.h>
#include <time.h>

#include "app.h"
#include "config.h"
#include "dial_bg.h"
#include "dial_layout.h"
#include "render.h"
#include "settings.h"
#include "sound.h"
#include "timer.h"
#include "web.h"

// ---------------------------------------------------------------- LEDC (PWM) - Core 2.x und 3.x
#if ESP_ARDUINO_VERSION_MAJOR >= 3
#define PWM_ATTACH(pin, ch, freq, bits) ledcAttach(pin, freq, bits)
#define PWM_WRITE(pin, ch, v) ledcWrite(pin, v)
#else
#define PWM_ATTACH(pin, ch, freq, bits) (ledcSetup(ch, freq, bits), ledcAttachPin(pin, ch))
#define PWM_WRITE(pin, ch, v) ledcWrite(ch, v)
#endif
#define PWM_CH_BL 0

// ---------------------------------------------------------------- Display
static Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCLK, TFT_MOSI, GFX_NOT_DEFINED);
static Arduino_GFX *gfx = nullptr;  // wird in setup() mit der gespeicherten Drehung angelegt

static constexpr int BAND = 24;          // Zeilen pro Streifen
static uint16_t bandBuf[DIAL_W * BAND];  // ~17 KB

static WiFiManager wm;

// ---------------------------------------------------------------- Zustand
struct Rect {
  int16_t x0, y0, x1, y1;  // x1/y1 exklusiv
  bool empty() const { return x0 >= x1 || y0 >= y1; }
};

static Rect unite(const Rect &a, const Rect &b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  return {(int16_t)min(a.x0, b.x0), (int16_t)min(a.y0, b.y0), (int16_t)max(a.x1, b.x1), (int16_t)max(a.y1, b.y1)};
}

struct HandState {
  float hourDeg, minDeg, secDeg;
  bool operator!=(const HandState &o) const {
    return hourDeg != o.hourDeg || minDeg != o.minDeg || secDeg != o.secDeg;
  }
};

struct Anim {
  // Augen
  float lookX = 0, lookY = 0;    // aktuell (-1..1)
  float lookTX = 0, lookTY = 0;  // Ziel
  uint32_t nextLook = 0;
  uint32_t blinkStart = 0, nextBlink = 2000;
  float blink = 0;  // 0 = offen, 1 = zu
  // Mund
  float mouth = 0.3f;  // 0..1
  // Schrei
  bool screaming = false;
  uint32_t screamUntil = 0;
  float shakeX = 0, shakeY = 0;
  // Zahnraeder
  float gearAngle = 0;
  // Schlafenszeit
  bool night = false;
  // sanfter Ton: der Wecker schaut her und macht "Oh"
  bool chiming = false;
  uint32_t chimeUntil = 0;
} anim;

// Fortschrittsring fuer Timer/Pomodoro, innen am Minutenkranz (Zeiger reichen bis r=138)
static constexpr float RING_R = 143.f, RING_HW = 2.6f;
static constexpr int RING_STEPS = 900;  // ~1 Pixel Umfang pro Schritt
static constexpr uint16_t COL_RING_TRACK = 0x2986;  // dunkelgrau
static constexpr uint16_t COL_RING_BREAK = 0x3E4B;  // gruen
static constexpr uint16_t COL_RING_TIMER = 0xF543;  // bernstein
struct RingState {
  uint16_t color = 0;  // 0 = kein Ring
  uint16_t step = 0;   // abgelaufener Anteil in RING_STEPS
  bool operator!=(const RingState &o) const { return color != o.color || step != o.step; }
};
static RingState ringNow, ringDrawn;

static HandState handsNow{0, 0, 0}, handsDrawn{-1, -1, -1};
static bool timeValid = false;       // einmal gueltig -> bleibt gueltig (RTC laeuft weiter)
static bool fullRedraw = true;       // naechster Frame zeichnet alles neu
static bool updating = false;        // Firmware-Update laeuft: Animation pausiert
static uint32_t restartAt = 0;       // geplanter Neustart (millis), 0 = keiner
static uint8_t appliedRotation = 0;
static uint8_t appliedSecondHand = 0;

static inline float frand(float a, float b) { return a + (b - a) * (esp_random() / 4294967295.0f); }

// Uhrzeit lesen. Bewusst NICHT getLocalTime(&t, 0): Diese Arduino-Funktion gibt
// false zurueck, ohne die Uhr zu lesen, wenn millis() zwischen ihrem Start und der
// Schleifenpruefung weiterzaehlt. Das liess die Zeiger sporadisch auf 12 springen.
static bool readLocalTime(struct tm &t) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;  // vor Nov. 2023 = noch nicht synchronisiert
  localtime_r(&now, &t);
  return true;
}

// ---------------------------------------------------------------- Szene
static const float HOUR_LEN = 88, MIN_LEN = 128, SEC_LEN = 136, TAIL = 14;
static const float HOUR_R = 6, MIN_R = 4.5f, OUTL = 2;

static void handTip(float deg, float len, float &x, float &y) {
  float a = deg * (float)DEG_TO_RAD;
  x = DIAL_CX + len * sinf(a);
  y = DIAL_CY - len * cosf(a);
}


static void drawHand(Canvas &c, float deg, float len, float r, uint16_t col) {
  float tx, ty, bx, by;
  handTip(deg, len, tx, ty);
  handTip(deg + 180, TAIL, bx, by);
  fillCapsule(c, bx, by, tx, ty, r + OUTL, COL_OUTLINE);
  fillCapsule(c, bx, by, tx, ty, r, col);
}

static void drawEye(Canvas &c, int ex, int ey) {
  c.resetClip();
  c.clipTo(ex, ey, ex + EYE_W, ey + EYE_H);
  fillRect(c, ex, ey, ex + EYE_W, ey + EYE_H, COL_WHITE);

  float irisR = anim.screaming ? 9.0f : 8.0f;
  float pupilR = anim.screaming ? 2.0f : 3.6f;
  float cx = ex + EYE_W * 0.5f + anim.lookX * 7.5f + anim.shakeX * 0.6f;
  float cy = ey + EYE_H * 0.5f + anim.lookY * 3.0f + anim.shakeY * 0.6f;
  fillCircle(c, cx, cy, irisR, COL_RED);
  fillCircle(c, cx, cy, pupilR, COL_OUTLINE);
  fillCircle(c, cx - 2.5f, cy - 2.5f, 1.4f, COL_WHITE);  // Glanzpunkt

  if (anim.blink > 0.01f) {
    int lidY = ey + (int)(anim.blink * (EYE_H + 1));
    fillRect(c, ex, ey, ex + EYE_W, lidY, COL_LID);
    fillRect(c, ex, lidY - 2, ex + EYE_W, lidY, COL_OUTLINE);
  }
  c.resetClip();
}

static void drawMouth(Canvas &c) {
  int dx = (int)lroundf(anim.shakeX), dy = (int)lroundf(anim.shakeY);
  int x0 = MOUTH_X0 + dx, x1 = MOUTH_X1 + dx;
  int top = MOUTH_TOP + dy;
  int bot = MOUTH_BOTTOM_CLOSED + (int)lroundf((MOUTH_BOTTOM_OPEN - MOUTH_BOTTOM_CLOSED) * anim.mouth) + dy;
  const int fr = 5;  // Rahmenbreite

  fillRect(c, x0 - 1, top - 1, x1 + 2, bot + 2, COL_OUTLINE);
  fillRect(c, x0, top, x1 + 1, bot + 1, COL_RED);
  int ix0 = x0 + fr, ix1 = x1 - fr + 1, iy0 = top + fr, iy1 = bot - fr + 1;
  fillRect(c, ix0 - 1, iy0 - 1, ix1 + 1, iy1 + 1, COL_OUTLINE);
  fillRect(c, ix0, iy0, ix1, iy1, 0x0000);

  // Zaehne - Laenge passt sich der Mundoeffnung an
  int innerH = iy1 - iy0;
  float topLen = fminf(15.f, innerH * 0.45f);
  float botLen = fminf(10.f, innerH * 0.32f);
  float mid = (ix0 + ix1) * 0.5f;
  c.resetClip();
  c.clipTo(ix0, iy0, ix1, iy1);
  float t1[6] = {(float)ix0, (float)iy0, mid - 1.f, (float)iy0, ix0 + 3.f, iy0 + topLen};
  float t2[6] = {mid + 1.f, (float)iy0, (float)ix1, (float)iy0, ix1 - 3.f, iy0 + topLen};
  fillConvex(c, t1, 3, COL_WHITE);
  fillConvex(c, t2, 3, COL_WHITE);
  float tw = (ix1 - ix0) / 3.f;
  for (int k = 0; k < 3; k++) {
    float bx = ix0 + k * tw;
    float t[6] = {bx + 0.5f, (float)iy1, bx + tw - 0.5f, (float)iy1, bx + tw * 0.5f, iy1 - botLen};
    fillConvex(c, t, 3, COL_WHITE);
  }
  c.resetClip();
}

// Ring: dunkle Spur, darauf der Rest der Phase als farbiger Bogen. Der Bogen
// beginnt bei der abgelaufenen Zeit und endet bei 12 Uhr, er wird also im
// Uhrzeigersinn "aufgefressen".
static void drawRing(Canvas &c) {
  if (!ringNow.color) return;
  const float TWO_PI_F = 2.f * (float)M_PI;
  fillRingArc(c, DIAL_CX, DIAL_CY, RING_R, RING_HW + 1.2f, 0.f, TWO_PI_F, COL_OUTLINE);
  fillRingArc(c, DIAL_CX, DIAL_CY, RING_R, RING_HW, 0.f, TWO_PI_F, COL_RING_TRACK);
  if (ringNow.step < RING_STEPS)
    fillRingArc(c, DIAL_CX, DIAL_CY, RING_R, RING_HW, TWO_PI_F * ringNow.step / RING_STEPS, TWO_PI_F, ringNow.color);
}

static void updateRing() {
  TimerInfo ti = timerInfo();
  if (ti.mode == TimerMode::Off || ti.totalMs == 0) {
    ringNow = RingState();
    return;
  }
  uint16_t col = ti.mode == TimerMode::Timer ? COL_RING_TIMER : (ti.phase == TimerPhase::Break ? COL_RING_BREAK : COL_RED);
  if (ti.paused) col = blend565(COL_RING_TRACK, col, 110);  // pausiert: gedaempft
  ringNow.color = col;
  ringNow.step = (uint16_t)((uint64_t)(ti.totalMs - ti.remainingMs) * RING_STEPS / ti.totalMs);
}

// Bildbereich, der sich zwischen zwei Ringstaenden aendert (nur kleine Schritte)
static Rect ringStepRect(uint16_t s0, uint16_t s1) {
  const float m = RING_HW + 4.f;
  Rect r{};
  for (uint16_t s : {s0, s1}) {
    float a = 2.f * (float)M_PI * s / RING_STEPS;
    float x = DIAL_CX + RING_R * sinf(a), y = DIAL_CY - RING_R * cosf(a);
    r = unite(r, Rect{(int16_t)floorf(x - m), (int16_t)floorf(y - m), (int16_t)ceilf(x + m), (int16_t)ceilf(y + m)});
  }
  return r;
}

static void drawScene(Canvas &c) {
  drawRing(c);
  for (int i = 0; i < GEAR_COUNT; i++) {
    const GearDef &g = GEAR_DEFS[i];
    float a = anim.gearAngle * g.dir * (30.f / g.r);  // kleinere Raeder drehen schneller
    drawGear(c, g.cx, g.cy, g.r, g.teeth, a, g.color, COL_OUTLINE, COL_SLATE_DARK);
  }
  drawMouth(c);
  drawEye(c, EYE_L_X, EYE_L_Y);
  drawEye(c, EYE_R_X, EYE_R_Y);

  drawHand(c, handsNow.hourDeg, HOUR_LEN, HOUR_R, COL_WHITE);
  drawHand(c, handsNow.minDeg, MIN_LEN, MIN_R, COL_WHITE);
  if (settings.showSecondHand) {
    float tx, ty, bx, by;
    handTip(handsNow.secDeg, SEC_LEN, tx, ty);
    handTip(handsNow.secDeg + 180, 26, bx, by);
    fillCapsule(c, bx, by, tx, ty, 1.4f, COL_RED);
    fillCircle(c, bx, by, 4, COL_RED);
  }
  fillCircle(c, DIAL_CX, DIAL_CY, 10, COL_OUTLINE);
  fillCircle(c, DIAL_CX, DIAL_CY, 5, COL_WHITE);
  fillCircle(c, DIAL_CX, DIAL_CY, 2, COL_OUTLINE);
}

// Bereich neu zeichnen und an das Display schicken
static void renderRegion(Rect r) {
  r.x0 = max<int16_t>(r.x0, 0);
  r.y0 = max<int16_t>(r.y0, 0);
  r.x1 = min<int16_t>(r.x1, DIAL_W);
  r.y1 = min<int16_t>(r.y1, DIAL_H);
  if (r.empty()) return;
  const int w = r.x1 - r.x0;
  for (int y = r.y0; y < r.y1; y += BAND) {
    const int h = min(BAND, r.y1 - y);
    for (int row = 0; row < h; row++) {
      memcpy(&bandBuf[row * w], &dial_bg[(y + row) * DIAL_W + r.x0], w * sizeof(uint16_t));
    }
    Canvas c{bandBuf, (int16_t)r.x0, (int16_t)y, (int16_t)w, (int16_t)h, 0, 0, 0, 0};
    c.resetClip();
    drawScene(c);
    gfx->draw16bitRGBBitmap(r.x0, y, bandBuf, w, h);
  }
}

// ---------------------------------------------------------------- Zeiger nachzeichnen
// Ein Zeiger ist eine "Kapsel": Linie von (x0,y0) nach (x1,y1) plus alles im Abstand m
// (Umriss, Kantenglaettung und Gegengewicht passen hinein).
struct Capsule {
  float x0, y0, x1, y1, m;
};

static Capsule handCapsule(float deg, float len, float tail, float m) {
  Capsule k;
  handTip(deg, len, k.x1, k.y1);
  handTip(deg + 180, tail, k.x0, k.y0);
  k.m = m;
  return k;
}

// x-Spanne, die eine Kapsel in den Zeilen [ya, yb) bedecken kann: Jeder ihrer Punkte liegt
// hoechstens m neben einem Linienpunkt, und dessen y liegt dann in [ya - m, yb + m].
static bool capsuleSpan(const Capsule &k, int ya, int yb, float &xl, float &xr) {
  float x0 = k.x0, y0 = k.y0, x1 = k.x1, y1 = k.y1;
  if (y0 > y1) {
    std::swap(x0, x1);
    std::swap(y0, y1);
  }
  const float lo = ya - k.m, hi = yb + k.m;
  if (y1 < lo || y0 > hi) return false;
  float ax = x0, bx = x1;
  if (y1 - y0 > 1e-3f) {
    if (y0 < lo) ax = x0 + (x1 - x0) * (lo - y0) / (y1 - y0);
    if (y1 > hi) bx = x0 + (x1 - x0) * (hi - y0) / (y1 - y0);
  }
  xl = fminf(ax, bx) - k.m;
  xr = fmaxf(ax, bx) + k.m;
  return true;
}

// Nur die Streifen entlang der Kapseln neu zeichnen statt ihres umschliessenden Rechtecks:
// Ein schraeger Zeiger braucht so pro Streifen nur ein schmales Stueck.
static void renderCapsules(const Capsule *ks, int n) {
  float ymin = 1e9f, ymax = -1e9f;
  for (int i = 0; i < n; i++) {
    ymin = fminf(ymin, fminf(ks[i].y0, ks[i].y1) - ks[i].m);
    ymax = fmaxf(ymax, fmaxf(ks[i].y0, ks[i].y1) + ks[i].m);
  }
  const int yEnd = min<int>(DIAL_H, (int)ceilf(ymax) + 1);
  for (int y = max<int>(0, (int)floorf(ymin)); y < yEnd; y += BAND) {
    const int yb = min(y + BAND, yEnd);
    float xl = 1e9f, xr = -1e9f, l, r;
    for (int i = 0; i < n; i++) {
      if (capsuleSpan(ks[i], y, yb, l, r)) {
        xl = fminf(xl, l);
        xr = fmaxf(xr, r);
      }
    }
    if (xl <= xr) renderRegion({(int16_t)floorf(xl), (int16_t)y, (int16_t)(ceilf(xr) + 1), (int16_t)yb});
  }
}

// Jeden bewegten Zeiger einzeln nachzeichnen (alte und neue Lage). Frueher war es ein Rechteck
// um alle drei Zeiger: je nach Uhrzeit (z. B. 9:15) fast das halbe Zifferblatt, jede Sekunde.
static void renderHands(const HandState &a, const HandState &b) {
  const float mh = HOUR_R + OUTL + 2, mm = MIN_R + OUTL + 2;
  if (a.hourDeg != b.hourDeg) {
    const Capsule k[2] = {handCapsule(a.hourDeg, HOUR_LEN, TAIL, mh), handCapsule(b.hourDeg, HOUR_LEN, TAIL, mh)};
    renderCapsules(k, 2);
  }
  if (a.minDeg != b.minDeg) {
    const Capsule k[2] = {handCapsule(a.minDeg, MIN_LEN, TAIL, mm), handCapsule(b.minDeg, MIN_LEN, TAIL, mm)};
    renderCapsules(k, 2);
  }
  if (a.secDeg != b.secDeg) {  // Schwanz 26 px mit Gegengewicht (Radius 4)
    const Capsule k[2] = {handCapsule(a.secDeg, SEC_LEN, 26, 6), handCapsule(b.secDeg, SEC_LEN, 26, 6)};
    renderCapsules(k, 2);
  }
}

static void setBrightness(uint8_t v) {
#if TFT_BL >= 0
  PWM_WRITE(TFT_BL, PWM_CH_BL, v);
#else
  (void)v;
#endif
}

// ---------------------------------------------------------------- Zeitlogik
static void startScream(uint32_t now, uint32_t seconds) {
  anim.screaming = true;
  anim.screamUntil = now + seconds * 1000UL;
  Serial.printf("AAAAHHH! (%lus)\n", (unsigned long)seconds);
}

static bool inNight(const struct tm &t) {
  if (!settings.nightEnabled) return false;
  int now = t.tm_hour * 60 + t.tm_min;
  int from = settings.nightFromH * 60 + settings.nightFromM;
  int to = settings.nightToH * 60 + settings.nightToM;
  if (from == to) return false;
  return from < to ? (now >= from && now < to) : (now >= from || now < to);  // ueber Mitternacht
}

static inline uint8_t dayBit(int tmWday) { return 1u << ((tmWday + 6) % 7); }  // Mo = Bit 0

static void checkAlarms(const struct tm &t, uint32_t now) {
  static int lastMinuteKey = -1;
  int key = (t.tm_yday * 24 + t.tm_hour) * 60 + t.tm_min;
  if (key == lastMinuteKey) return;
  bool first = lastMinuteKey < 0;  // direkt nach dem Start nicht nachtraeglich ausloesen
  lastMinuteKey = key;
  if (first) return;

  for (int i = 0; i < settings.alarmCount; i++) {
    const AlarmEntry &a = settings.alarms[i];
    if (a.enabled && a.hour == t.tm_hour && a.minute == t.tm_min && (a.days & dayBit(t.tm_wday))) {
      startScream(now, a.duration);
      return;
    }
  }
  if (settings.hourlyEnabled && t.tm_min == 0 && !inNight(t)) startScream(now, settings.hourlyDuration);
}

// Bildrate fuer /api/status: Bilder pro Sekunde und laengster Abstand zweier Bilder (je 5 s)
static struct {
  uint32_t winStart = 0, frames = 0, maxGap = 0;
  float fps = 0;
  uint16_t maxMs = 0;
} perf;

static void perfFrame(uint32_t now, uint32_t gap) {
  perf.frames++;
  if (gap > perf.maxGap) perf.maxGap = gap;
  if (now - perf.winStart >= 5000) {
    perf.fps = perf.frames * 1000.f / (now - perf.winStart);
    perf.maxMs = (uint16_t)min<uint32_t>(perf.maxGap, 65535);
    perf.frames = perf.maxGap = 0;
    perf.winStart = now;
  }
}

void appFrameStats(float &fps, uint16_t &maxMs) {
  fps = perf.fps;
  maxMs = perf.maxMs;
}

static void updateTime(uint32_t now) {
  struct tm t;
  if (!readLocalTime(t)) {
    if (!timeValid) {
      // Noch nie eine Uhrzeit gehabt: Zeiger auf 12, Augen suchen
      handsNow = {0, 0, settings.showSecondHand ? (float)((now / 1000) % 60) * 6.f : 0.f};
    }
    return;  // sonst letzte Zeigerstellung behalten (kein Zurueckspringen)
  }
  timeValid = true;
  HandState h;
  h.minDeg = t.tm_min * 6.f;
  h.hourDeg = (t.tm_hour % 12) * 30.f + t.tm_min * 0.5f;
  h.secDeg = settings.showSecondHand ? t.tm_sec * 6.f : 0.f;
  handsNow = h;
  anim.night = inNight(t);
  checkAlarms(t, now);
}

// Sinus mit Periode periodMs aus der Laufzeit. Rechnet mit now % periodMs: float hat nur 24 Bit,
// ein Sinus direkt aus now wird nach einigen Tagen Laufzeit grob und die Bewegung stufig.
static inline float osc(uint32_t now, uint32_t periodMs, float phase = 0.f) {
  return sinf(2.f * (float)M_PI * (float)(now % periodMs) / (float)periodMs + phase);
}

static void updateAnim(uint32_t now, float dt) {
  if (anim.screaming && (int32_t)(now - anim.screamUntil) >= 0) anim.screaming = false;

  // ---- Augen
  if ((int32_t)(now - anim.nextLook) >= 0) {
    if (!timeValid && !anim.screaming) {
      anim.lookTX = anim.lookTX > 0 ? -1.f : 1.f;  // "sucht" WLAN
      anim.lookTY = 0;
      anim.nextLook = now + 700;
    } else {
      anim.lookTX = frand(-1.f, 1.f);
      anim.lookTY = frand(-0.8f, 0.8f);
      if (esp_random() % 3 == 0) anim.lookTX = anim.lookTY = 0;  // geradeaus
      anim.nextLook = now + (uint32_t)frand(900, 3800);
    }
  }
  if (anim.chiming && (int32_t)(now - anim.chimeUntil) >= 0) anim.chiming = false;
  if (anim.chiming && !anim.screaming) anim.lookTX = anim.lookTY = 0;  // schaut her
  float k = 1.f - expf(-dt * 9.f);  // weiches Nachziehen
  anim.lookX += (anim.lookTX - anim.lookX) * k;
  anim.lookY += (anim.lookTY - anim.lookY) * k;

  // Blinzeln
  if (anim.blinkStart == 0 && (int32_t)(now - anim.nextBlink) >= 0) anim.blinkStart = now;
  if (anim.blinkStart) {
    const float dur = 220.f;
    float p = (now - anim.blinkStart) / dur;
    if (p >= 1.f) {
      anim.blinkStart = 0;
      anim.blink = 0;
      anim.nextBlink = now + (uint32_t)frand(2500, 7000);
      if (esp_random() % 6 == 0) anim.nextBlink = now + 260;  // Doppelblinzeln
    } else {
      anim.blink = p < 0.5f ? p * 2.f : (1.f - p) * 2.f;
    }
  }
  if (anim.night && !anim.screaming && !anim.chiming) {
    // nachts schlaeft er: Augen fast zu, ab und zu ein Blinzeln
    anim.blink = fmaxf(anim.blink, 0.82f + 0.06f * osc(now, 5655));
  }

  // ---- Mund
  float target;
  if (anim.screaming) {
    target = 0.9f + 0.1f * osc(now, 283);
    anim.shakeX = frand(-2.f, 2.f);
    anim.shakeY = frand(-1.5f, 1.5f);
  } else if (anim.chiming) {
    target = 0.55f + 0.05f * osc(now, 1634);  // staunendes "Oh"
    anim.shakeX = anim.shakeY = 0;
  } else {
    // ruhiges "Brabbeln": Mischung zweier Sinus-Wellen
    float s = 0.5f + 0.5f * osc(now, 3267) * osc(now, 10870, 1.f);
    target = anim.night ? 0.05f + 0.06f * (0.5f + 0.5f * osc(now, 9425)) : 0.1f + 0.45f * s;
    anim.shakeX = anim.shakeY = 0;
  }
  anim.mouth += (target - anim.mouth) * (anim.screaming ? 1.f : k);

  // ---- Zahnraeder
  anim.gearAngle += dt * (anim.screaming ? 4.f : (anim.chiming ? 1.5f : (anim.night ? 0.15f : 0.6f)));
  if (anim.gearAngle > 2000.f * (float)M_PI) anim.gearAngle = 0;  // Genauigkeit erhalten
}

// ---------------------------------------------------------------- Schnittstelle fuer das Webinterface
void appScream(uint16_t seconds) { startScream(millis(), seconds); }
void appStopScream() { anim.screaming = false; }

void appSignal(uint8_t kind) {
  uint32_t now = millis();
  if (kind >= 2) {
    startScream(now, settings.signalScreamSecs);
  } else if (kind == 1) {
    anim.chiming = true;
    anim.chimeUntil = now + 2800;  // so lang wie der Gong
    soundChime();
  } else if (anim.blinkStart == 0) {
    anim.blinkStart = now;  // still: nur ein Blinzeln
  }
}
bool appIsScreaming() { return anim.screaming; }
bool appIsNight() { return anim.night; }
bool appTimeValid() { return timeValid; }
bool appLocalTime(struct tm &out) { return readLocalTime(out); }

void appSetTime(time_t epoch) {
  struct timeval tv = {epoch, 0};
  settimeofday(&tv, nullptr);
  Serial.printf("Uhrzeit manuell gesetzt: %ld\n", (long)epoch);
}

void appApplySettings(bool timeChanged) {
  if (timeChanged) configTzTime(settings.timezone, settings.ntp1, settings.ntp2);
  if (settings.rotation != appliedRotation) {
    gfx->setRotation(settings.rotation);
    appliedRotation = settings.rotation;
    fullRedraw = true;
  }
  if (settings.showSecondHand != appliedSecondHand) {
    appliedSecondHand = settings.showSecondHand;
    fullRedraw = true;
  }
  if (updating) {  // abgebrochenes Update: Zifferblatt wiederherstellen
    updating = false;
    fullRedraw = true;
  }
}

bool appNextAlarm(char *buf, size_t len) {
  struct tm t;
  if (!readLocalTime(t)) return false;
  static const char *DN[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
  int nowMin = t.tm_hour * 60 + t.tm_min;
  int today = (t.tm_wday + 6) % 7;  // Mo = 0
  int best = -1, bestDay = 0, bestIdx = -1;
  for (int i = 0; i < settings.alarmCount; i++) {
    const AlarmEntry &a = settings.alarms[i];
    if (!a.enabled || !a.days) continue;
    for (int d = 0; d <= 7; d++) {
      int day = (today + d) % 7;
      if (!(a.days & (1 << day))) continue;
      int diff = d * 1440 + a.hour * 60 + a.minute - nowMin;
      if (diff <= 0) continue;
      if (best < 0 || diff < best) {
        best = diff;
        bestDay = day;
        bestIdx = i;
      }
      break;
    }
  }
  if (bestIdx < 0) return false;
  const AlarmEntry &a = settings.alarms[bestIdx];
  snprintf(buf, len, "%s %02u:%02u (in %d h %d min)", DN[bestDay], a.hour, a.minute, best / 60, best % 60);
  return true;
}

void appWifiReset() {
  wm.resetSettings();
  appRequestRestart(300);
}

void appRequestRestart(uint32_t delayMs) { restartAt = millis() + delayMs + 1; }

void appUpdateProgress(int percent) {
  if (!updating) {
    updating = true;
    anim.screaming = false;
    gfx->fillScreen(0x0000);
    setBrightness(settings.brightnessDay);
  }
  static int lastShown = -2;
  if (percent == lastShown) return;
  lastShown = percent;
  const int cx = DIAL_W / 2, cy = DIAL_H / 2, bw = 220, bh = 18;
  gfx->setTextColor(COL_WHITE, 0x0000);
  gfx->setTextSize(3);
  gfx->setCursor(cx - 9 * 6 * 3 / 2, cy - 60);
  gfx->print(percent < 0 ? " FEHLER! " : (percent >= 100 ? "  FERTIG " : " UPDATE  "));
  gfx->drawRect(cx - bw / 2 - 2, cy - bh / 2 - 2, bw + 4, bh + 4, COL_WHITE);
  int fill = percent < 0 ? 0 : bw * min(percent, 100) / 100;
  gfx->fillRect(cx - bw / 2, cy - bh / 2, fill, bh, COL_RED);
  gfx->fillRect(cx - bw / 2 + fill, cy - bh / 2, bw - fill, bh, 0x0000);
  char p[8];
  snprintf(p, sizeof(p), "%3d %%", max(percent, 0));
  gfx->setTextSize(2);
  gfx->setCursor(cx - 5 * 6, cy + 30);
  gfx->print(p);
}

// ---------------------------------------------------------------- Setup / Loop
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\nDer seltsame Wecker %s startet ...\n", FW_VERSION);

  settingsLoad();
  setenv("TZ", settings.timezone, 1);
  tzset();

#if TFT_BL >= 0
  PWM_ATTACH(TFT_BL, PWM_CH_BL, 5000, 8);
  setBrightness(0);
#endif
  soundInit(settings.soundMode);

  gfx = new Arduino_GC9B72(bus, TFT_RST, settings.rotation, false, DIAL_W, DIAL_H);
  appliedRotation = settings.rotation;
  appliedSecondHand = settings.showSecondHand;
  if (!gfx->begin(settings.spiHz)) Serial.println("Display-Init fehlgeschlagen!");
  gfx->fillScreen(0x0000);

  // Erstes Vollbild, dann Licht an
  updateAnim(millis(), 0.f);
  updateTime(millis());
  renderRegion({0, 0, DIAL_W, DIAL_H});
  handsDrawn = handsNow;
  fullRedraw = false;
  setBrightness(settings.brightnessDay);

  // WLAN (nicht-blockierend: Animation laeuft weiter, waehrend das Portal offen ist)
  WiFi.setHostname(settings.hostname);
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // SuperMini-Antenne mag keine volle Leistung
  wm.setHostname(settings.hostname);
  wm.setConfigPortalBlocking(false);
  wm.setConfigPortalTimeout(0);
  wm.setTitle("Der seltsame Wecker");
  if (wm.autoConnect(WIFI_AP_NAME)) {
    Serial.println("WLAN verbunden.");
  } else {
    Serial.printf("WLAN-Einrichtung: mit Hotspot '%s' verbinden, 192.168.4.1 oeffnen.\n", WIFI_AP_NAME);
  }
  configTzTime(settings.timezone, settings.ntp1, settings.ntp2);
}

void loop() {
  static uint32_t lastFrame = millis();
  static uint8_t brightness = 255;

  wm.process();
  // Webinterface starten, sobald das WLAN steht und das Einrichtungsportal zu ist
  if (!webStarted() && WiFi.status() == WL_CONNECTED && !wm.getConfigPortalActive()) webBegin();
  webLoop();

  if (restartAt && (int32_t)(millis() - restartAt) >= 0) {
    setBrightness(0);
    ESP.restart();
  }
  if (updating) {  // waehrend des Updates keine Animation
    delay(2);
    return;
  }

  uint32_t now = millis();
  const uint32_t frameMs = 1000 / settings.maxFps;
  if (now - lastFrame < frameMs) {
    delay(1);
    return;
  }
  float dt = (now - lastFrame) / 1000.f;
  perfFrame(now, now - lastFrame);
  lastFrame = now;

  updateTime(now);
  timerUpdate(now);
  updateAnim(now, dt);
  updateRing();
  soundUpdate(now, anim.screaming, settings.volume, settings.screamVoice);

  uint8_t wantBright = (anim.night && !anim.screaming && !anim.chiming) ? settings.brightnessNight : settings.brightnessDay;
  if (wantBright != brightness) {
    brightness = wantBright;
    setBrightness(brightness);
  }

  if (fullRedraw) {
    renderRegion({0, 0, DIAL_W, DIAL_H});
    handsDrawn = handsNow;
    ringDrawn = ringNow;
    fullRedraw = false;
    return;
  }

  // ---- Fortschrittsring: kleiner Schritt -> nur das Stueck, sonst den ganzen Ring
  if (ringNow != ringDrawn) {
    if (ringNow.color == ringDrawn.color && abs((int)ringNow.step - (int)ringDrawn.step) <= 20) {
      renderRegion(ringStepRect(ringDrawn.step, ringNow.step));
    } else {
      const int16_t m = (int16_t)(RING_R + RING_HW + 4);
      renderRegion({(int16_t)(DIAL_CX - m), (int16_t)(DIAL_CY - m), (int16_t)(DIAL_CX + m), (int16_t)(DIAL_CY + m)});
    }
    ringDrawn = ringNow;
  }

  // ---- Nur bewegte Bereiche neu zeichnen
  renderRegion({EYE_L_X, EYE_L_Y, EYE_L_X + EYE_W, EYE_L_Y + EYE_H});
  renderRegion({EYE_R_X, EYE_R_Y, EYE_R_X + EYE_W, EYE_R_Y + EYE_H});
  renderRegion({MOUTH_REG_X0, MOUTH_REG_Y0, MOUTH_REG_X1, MOUTH_REG_Y1});
  for (int i = 0; i < GEAR_COUNT; i++) {
    const GearDef &g = GEAR_DEFS[i];
    renderRegion({(int16_t)(g.cx - g.r - 3), (int16_t)(g.cy - g.r - 3), (int16_t)(g.cx + g.r + 3),
                  (int16_t)(g.cy + g.r + 3)});
  }
  if (handsNow != handsDrawn) {
    renderHands(handsDrawn, handsNow);
    handsDrawn = handsNow;
  }
}
