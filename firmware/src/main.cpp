// ============================================================================
//  Der seltsame Wecker
//  ESP32-C3 SuperMini + 2,1" Rund-Display GC9B72 (360x360, SPI)
//
//  - Uhrzeit per WLAN/NTP (WLAN-Einrichtung ueber Hotspot, WiFiManager)
//  - Animiertes Zifferblatt: Augen schauen umher und blinzeln,
//    Mund geht auf und zu, Zahnraeder drehen sich
//  - Weckzeit / volle Stunde: der Wecker "schreit" (Mund weit auf, Wackeln,
//    optional Piezo-Summer)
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
#include <time.h>

#include "config.h"
#include "dial_bg.h"
#include "dial_layout.h"
#include "render.h"
#include "sound.h"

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
static Arduino_GFX *gfx = new Arduino_GC9B72(bus, TFT_RST, TFT_ROTATION, false, DIAL_W, DIAL_H);

static constexpr int BAND = 24;                    // Zeilen pro Streifen
static uint16_t bandBuf[DIAL_W * BAND];            // ~17 KB

static WiFiManager wm;

// ---------------------------------------------------------------- Animationszustand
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
  float lookX = 0, lookY = 0;        // aktuell (-1..1)
  float lookTX = 0, lookTY = 0;      // Ziel
  uint32_t nextLook = 0;
  uint32_t blinkStart = 0, nextBlink = 2000;
  float blink = 0;                   // 0 = offen, 1 = zu
  // Mund
  float mouth = 0.3f;                // 0..1
  // Schrei
  bool screaming = false;
  uint32_t screamUntil = 0;
  float shakeX = 0, shakeY = 0;
  // Zahnraeder
  float gearAngle = 0;
  // Nacht
  bool night = false;
} anim;

static HandState handsNow{0, 0, 0}, handsDrawn{-1, -1, -1};
static bool timeValid = false;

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

static Rect handRect(float deg, float len, float r) {
  float tx, ty, bx, by;
  handTip(deg, len, tx, ty);
  handTip(deg + 180, TAIL, bx, by);
  float m = r + OUTL + 2;
  return {(int16_t)floorf(fminf(tx, bx) - m), (int16_t)floorf(fminf(ty, by) - m),
          (int16_t)ceilf(fmaxf(tx, bx) + m), (int16_t)ceilf(fmaxf(ty, by) + m)};
}

static Rect handsRect(const HandState &h) {
  Rect r = unite(handRect(h.hourDeg, HOUR_LEN, HOUR_R), handRect(h.minDeg, MIN_LEN, MIN_R));
  if (SHOW_SECOND_HAND) {
    // Sekundenzeiger hat einen laengeren Schwanz (26 px) mit Gegengewicht
    float tx, ty, bx, by;
    handTip(h.secDeg, SEC_LEN, tx, ty);
    handTip(h.secDeg + 180, 26, bx, by);
    Rect s{(int16_t)floorf(fminf(tx, bx) - 6), (int16_t)floorf(fminf(ty, by) - 6),
           (int16_t)ceilf(fmaxf(tx, bx) + 6), (int16_t)ceilf(fmaxf(ty, by) + 6)};
    r = unite(r, s);
  }
  Rect hub{DIAL_CX - 12, DIAL_CY - 12, DIAL_CX + 12, DIAL_CY + 12};
  return unite(r, hub);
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

static void drawScene(Canvas &c) {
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
  if (SHOW_SECOND_HAND) {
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

static void setBrightness(uint8_t v) {
#if TFT_BL >= 0
  PWM_WRITE(TFT_BL, PWM_CH_BL, v);
#else
  (void)v;
#endif
}

// ---------------------------------------------------------------- Logik
static void startScream(uint32_t now, uint32_t seconds) {
  anim.screaming = true;
  anim.screamUntil = now + seconds * 1000UL;
  Serial.printf("AAAAHHH! (%lus)\n", (unsigned long)seconds);
}

static void updateTime(uint32_t now) {
  struct tm t;
  if (!readLocalTime(t)) {
    if (!timeValid) {
      // Noch nie eine Uhrzeit gehabt: Zeiger auf 12, Augen suchen
      handsNow = {0, 0, SHOW_SECOND_HAND ? (float)((now / 1000) % 60) * 6.f : 0.f};
    }
    return;  // sonst letzte Zeigerstellung behalten (kein Zurueckspringen)
  }
  timeValid = true;
  HandState h;
  h.minDeg = t.tm_min * 6.f;
  h.hourDeg = (t.tm_hour % 12) * 30.f + t.tm_min * 0.5f;
  h.secDeg = SHOW_SECOND_HAND ? t.tm_sec * 6.f : 0.f;
  handsNow = h;

  anim.night = (NIGHT_FROM_HOUR > NIGHT_TO_HOUR)
                   ? (t.tm_hour >= NIGHT_FROM_HOUR || t.tm_hour < NIGHT_TO_HOUR)
                   : (t.tm_hour >= NIGHT_FROM_HOUR && t.tm_hour < NIGHT_TO_HOUR);

  // Wecker / Stundenschrei, einmal pro Minute pruefen
  static int lastMinuteChecked = -1;
  int minuteKey = t.tm_hour * 60 + t.tm_min;
  if (t.tm_sec < 2 && minuteKey != lastMinuteChecked) {
    lastMinuteChecked = minuteKey;
    if (ALARM_ENABLED && t.tm_hour == ALARM_HOUR && t.tm_min == ALARM_MINUTE) {
      startScream(now, ALARM_DURATION_S);
    } else if (HOURLY_SCREAM && t.tm_min == 0 && !anim.night) {
      startScream(now, HOURLY_SCREAM_S);
    }
  }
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
  float k = 1.f - expf(-dt * 9.f);  // weiches Nachziehen
  anim.lookX += (anim.lookTX - anim.lookX) * k;
  anim.lookY += (anim.lookTY - anim.lookY) * k;

  // Blinzeln
  if (anim.blinkStart == 0 && (int32_t)(now - anim.nextBlink) >= 0) {
    anim.blinkStart = now;
  }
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
  if (anim.night && !anim.screaming) {
    // nachts schlaeft er: Augen fast zu, ab und zu ein Blinzeln
    anim.blink = fmaxf(anim.blink, 0.82f + 0.06f * sinf(now / 900.f));
  }

  // ---- Mund
  float target;
  if (anim.screaming) {
    target = 0.9f + 0.1f * sinf(now / 45.f);
    anim.shakeX = frand(-2.f, 2.f);
    anim.shakeY = frand(-1.5f, 1.5f);
  } else {
    // ruhiges "Brabbeln": Mischung zweier Sinus-Wellen
    float s = 0.5f + 0.5f * sinf(now / 520.f) * sinf(now / 1730.f + 1.f);
    target = anim.night ? 0.05f + 0.06f * (0.5f + 0.5f * sinf(now / 1500.f)) : 0.1f + 0.45f * s;
    anim.shakeX = anim.shakeY = 0;
  }
  anim.mouth += (target - anim.mouth) * (anim.screaming ? 1.f : k);

  // ---- Zahnraeder
  anim.gearAngle += dt * (anim.screaming ? 4.f : (anim.night ? 0.15f : 0.6f));
  if (anim.gearAngle > 2000.f * (float)M_PI) anim.gearAngle = 0;  // Genauigkeit erhalten
}

// ---------------------------------------------------------------- Setup / Loop
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nDer seltsame Wecker startet ...");

#if TFT_BL >= 0
  PWM_ATTACH(TFT_BL, PWM_CH_BL, 5000, 8);
  setBrightness(0);
#endif
  soundInit();

  if (!gfx->begin(TFT_SPI_HZ)) Serial.println("Display-Init fehlgeschlagen!");
  gfx->fillScreen(0x0000);

  // Erstes Vollbild, dann Licht an
  updateAnim(millis(), 0.f);
  updateTime(millis());
  renderRegion({0, 0, DIAL_W, DIAL_H});
  handsDrawn = handsNow;
  setBrightness(BRIGHTNESS_DAY);

  // WLAN (nicht-blockierend: Animation laeuft weiter, waehrend das Portal offen ist)
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // SuperMini-Antenne mag keine volle Leistung
  wm.setConfigPortalBlocking(false);
  wm.setConfigPortalTimeout(0);
  wm.setTitle("Der seltsame Wecker");
  if (wm.autoConnect(WIFI_AP_NAME)) {
    Serial.println("WLAN verbunden.");
  } else {
    Serial.printf("WLAN-Einrichtung: mit Hotspot '%s' verbinden, 192.168.4.1 oeffnen.\n", WIFI_AP_NAME);
  }
  configTzTime(TIMEZONE, NTP_SERVER1, NTP_SERVER2);
}

void loop() {
  static uint32_t lastFrame = millis();
  static uint8_t brightness = BRIGHTNESS_DAY;
  const uint32_t frameMs = 1000 / MAX_FPS;

  wm.process();

  uint32_t now = millis();
  if (now - lastFrame < frameMs) {
    delay(1);
    return;
  }
  float dt = (now - lastFrame) / 1000.f;
  lastFrame = now;

  updateTime(now);
  updateAnim(now, dt);
  soundUpdate(now, anim.screaming);

  uint8_t wantBright = (anim.night && !anim.screaming) ? BRIGHTNESS_NIGHT : BRIGHTNESS_DAY;
  if (wantBright != brightness) {
    brightness = wantBright;
    setBrightness(brightness);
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
    renderRegion(unite(handsRect(handsDrawn), handsRect(handsNow)));
    handsDrawn = handsNow;
  }
}
