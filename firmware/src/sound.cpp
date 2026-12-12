#include "sound.h"

#include <Arduino.h>
#include <driver/i2s.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>

#include "config.h"

// Optionale Original-Aufnahme des Schreis (tools/make_scream.py). Fehlt die Datei,
// wird automatisch nur der synthetische Schrei einkompiliert.
#if __has_include("scream_sample.h")
#include "scream_sample.h"
#define HAVE_SAMPLE 1
#else
#define HAVE_SAMPLE 0
#endif

static uint8_t mode = 0;
static volatile bool chimeReq = false;  // sanfter Ton angefordert (soundChime)

// Lautstaerke 0..100 -> Verstaerkung 0..1, quadratisch, damit der Regler sich
// nach Gehoer gleichmaessig anfuehlt (50 % ~ -12 dB, 25 % ~ -24 dB).
static float volGain(uint8_t volume) {
  float x = (volume > 100 ? 100 : volume) / 100.f;
  return x * x;
}

// ---------------------------------------------------------------- Piezo (PWM)
// ledcWriteTone() stellt 10 Bit Aufloesung und 50 % Tastverhaeltnis (0x1FF) ein;
// TONE_DUTY setzt danach das Tastverhaeltnis fuer die Lautstaerke.
#if ESP_ARDUINO_VERSION_MAJOR >= 3
#define TONE_ATTACH() ledcAttach(BUZZER_PIN, 2000, 8)
#define TONE_SET(f) ledcWriteTone(BUZZER_PIN, f)
#define TONE_DUTY(d) ledcWrite(BUZZER_PIN, d)
#else
#define TONE_ATTACH() (ledcSetup(1, 2000, 8), ledcAttachPin(BUZZER_PIN, 1))
#define TONE_SET(f) ledcWriteTone(1, f)
#define TONE_DUTY(d) ledcWrite(1, d)
#endif

// Amplitude 0..1 -> Tastverhaeltnis (0..511 von 1024). Die Grundwelle eines Rechtecks
// mit Tastverhaeltnis D hat die Amplitude ~ sin(pi*D); 50 % ist am lautesten.
static uint32_t piezoDuty(float a) {
  if (a <= 0.f) return 0;
  if (a > 1.f) a = 1.f;
  uint32_t d = (uint32_t)(asinf(a) / (float)M_PI * 1024.f + 0.5f);
  return d < 1 ? 1 : (d > 0x1FF ? 0x1FF : d);
}

// sanfter Ton auf dem Piezo: drei kurze, leise Toene aufwaerts (C6 - E6 - G6)
struct PiezoNote { uint16_t f, t0, t1; };
static const PiezoNote PIEZO_CHIME[] = {{1047, 0, 160}, {1319, 220, 380}, {1568, 440, 800}};
static constexpr uint32_t PIEZO_CHIME_MS = 900;

static void piezoUpdate(uint32_t now, bool screaming, uint8_t volume) {
  static uint32_t last = 0, lastFreq = 1, lastDuty = 0, chimeStart = 0;
  static bool chimeOn = false;
  if (chimeReq) {
    chimeReq = false;
    chimeOn = true;
    chimeStart = now;
  }
  uint32_t f = 0, duty = 0;
  if (screaming) {
    chimeOn = false;          // Schrei hat Vorrang
    uint32_t ph = now % 600;  // zwei schrille Piepser, kurze Pause
    if (ph < 120) f = 2600;
    else if (ph < 160) f = 0;
    else if (ph < 280) f = 3100;
    duty = piezoDuty(volGain(volume));
  } else if (chimeOn) {
    uint32_t el = now - chimeStart;
    if (el >= PIEZO_CHIME_MS) chimeOn = false;
    for (const PiezoNote &n : PIEZO_CHIME)
      if (el >= n.t0 && el < n.t1) f = n.f;
    duty = piezoDuty(volGain(volume) * 0.3f);  // deutlich leiser als der Schrei
  }
  if (!duty) f = 0;  // Lautstaerke 0 = stumm
  // neu setzen bei Aenderung (wirkt sofort, auch mitten im Schrei) und sicherheitshalber jede Sekunde
  if (f != lastFreq || duty != lastDuty || now - last > 1000) {
    TONE_SET(f);
    if (f) TONE_DUTY(duty);
    lastFreq = f;
    lastDuty = duty;
    last = now;
  }
}

// ---------------------------------------------------------------- I2S + MAX98357A
static constexpr int RATE = 22050;  // = SCREAM_RATE der Aufnahme
#if HAVE_SAMPLE
static_assert(SCREAM_RATE == RATE, "scream_sample.h mit 22050 Hz erzeugen");
#endif
static constexpr int CHUNK = 128;  // Samples pro Block
// DMA-Puffer: 8 x 256 Frames = ~93 ms. Gefuellt wird er von einem eigenen Audio-Task
// mit hoeherer Prioritaet als die Animation (loop). Frueher wurde nur einmal pro Bild
// nachgefuellt (alle >= 33 ms) bei nur 35 ms Puffer: dauerte ein Bild laenger, gab es
// hoerbare Aussetzer.
static constexpr int DMA_BUFS = 8, DMA_LEN = 256;
static const i2s_port_t PORT = I2S_NUM_0;
static int16_t buf[CHUNK];         // mono, von den Klangerzeugern gefuellt
// Ausgegeben wird Stereo mit demselben Signal links und rechts: Der MAX98357A braucht
// mindestens 32 Bit-Takte pro Frame und spielt je nach Beschaltung von SD den linken,
// den rechten oder beide Kanaele. Mono ("nur links") kann auf dem ESP32-C3 mit seinem
// TDM-faehigen I2S je nach Treiber nur einen 16-Bit-Kanal oder den falschen Kanal senden
// und bleibt dann stumm.
static int16_t frame[CHUNK * 2];
static float phase = 0, phase2 = 0;
static uint32_t t = 0;  // Sample-Zaehler
static float env = 0;   // Huellkurve
static float gain = 0;  // aktuelle Verstaerkung, gleitet zur eingestellten Lautstaerke
static float gainTarget = 0;
static bool i2sOk = false;

// Zustand vom Hauptprogramm (loop) fuer den Audio-Task
static volatile bool aScreaming = false;
static volatile uint8_t aVolume = 75, aVoice = 1;

// pro Sample aufrufen: Lautstaerke-Aenderungen in ~20 ms einblenden statt springen
static inline float gainStep() {
  gain += (gainTarget - gain) * 0.0023f;
  return gain;
}

static void chimeInit();

static void i2sInit() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;  // Stereo, siehe frame[]
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.dma_buf_count = DMA_BUFS;
  cfg.dma_buf_len = DMA_LEN;
  cfg.tx_desc_auto_clear = true;
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = I2S_BCLK;
  pins.ws_io_num = I2S_LRC;
  pins.data_out_num = I2S_DOUT;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  i2sOk = i2s_driver_install(PORT, &cfg, 0, nullptr) == ESP_OK && i2s_set_pin(PORT, &pins) == ESP_OK;
  if (!i2sOk) Serial.println("I2S-Init fehlgeschlagen - Ton aus");
  else i2s_zero_dma_buffer(PORT);
  chimeInit();
}

static void audioTask(void *);

// Ein "Schrei": schnarrende Saegezahn-Stimme, die auf und ab heult,
// mit zweiter, leicht verstimmter Stimme und etwas Rauschen.
static void synth(bool screaming) {
  // alle Perioden unten (0,625 s, 1/23 s, 0,9 s) gehen genau in 45 s auf: t dort zuruecksetzen,
  // damit t / RATE als float auch nach langem Schreien genau bleibt
  static constexpr uint32_t LOOP = 45 * RATE;
  for (int i = 0; i < CHUNK; i++, t = (t + 1) % LOOP) {
    float target = screaming ? 1.f : 0.f;
    env += (target - env) * (target > env ? 0.0029f : 0.0011f);
    float s = 0;
    if (env > 0.001f) {
      float sec = t / (float)RATE;
      // Grundfrequenz heult zwischen ~550 und ~1400 Hz, schnelles Vibrato
      float f = 950.f + 420.f * sinf(sec * 2.f * (float)M_PI * 1.6f) + 60.f * sinf(sec * 2.f * (float)M_PI * 23.f);
      phase += f / RATE;
      phase -= floorf(phase);
      phase2 += f * 1.013f / RATE;
      phase2 -= floorf(phase2);
      float saw = 2.f * phase - 1.f;
      float sq = phase2 < 0.5f ? 0.6f : -0.6f;
      float noise = ((int32_t)(esp_random() & 0xFFFF) - 32768) / 32768.f;
      float breath = fmodf(sec, 0.9f) < 0.78f ? 1.f : 0.15f;  // Luftholen
      s = (0.55f * saw + 0.3f * sq + 0.15f * noise) * env * breath;
    }
    buf[i] = (int16_t)(s * gainStep() * 26000.f);
  }
}

// Original-Aufnahme: beim Start des Schreis von vorn (mit Aufbau), danach der
// kreischende Teil [SCREAM_LOOP_START, SCREAM_LEN) in Schleife (nahtlos vorbereitet).
// Endet der Schrei, wird in ~120 ms ausgeblendet.
#if HAVE_SAMPLE
static uint32_t samplePos = 0;
static float sampleEnv = 0;
static bool lastScreaming = false;

static void samplePlay(bool screaming) {
  if (screaming && !lastScreaming) {  // neuer Schrei -> von vorn
    samplePos = 0;
    sampleEnv = 1.f;
  }
  lastScreaming = screaming;
  const float fade = 1.f / (0.12f * RATE);
  for (int i = 0; i < CHUNK; i++) {
    if (!screaming) sampleEnv = sampleEnv > fade ? sampleEnv - fade : 0.f;
    int32_t v = 0;
    if (sampleEnv > 0.f) {
      v = SCREAM_MULAW_TAB[SCREAM_DATA[samplePos]];
      if (++samplePos >= SCREAM_LEN) samplePos = SCREAM_LOOP_START;
    }
    buf[i] = (int16_t)(v * gainStep() * sampleEnv);
  }
}
#endif

// Sanfter Ton: drei weiche Glockentoene C5 - E5 - G5 im Abstand von 0,28 s, jeder mit
// kurzem Anschlag, Grundton plus leiser Oktave, langes Ausklingen. Nur Ganzzahl-
// Rechnung pro Sample (Sinus-Tabelle, Huellkurve in Q30), der C3 hat keine FPU.
static constexpr int CHIME_NOTES = 3;
static const float CHIME_FREQ[CHIME_NOTES] = {523.25f, 659.26f, 783.99f};
static constexpr uint32_t CHIME_STEP = RATE * 28 / 100;                  // 0,28 s
static constexpr uint32_t CHIME_LEN = CHIME_STEP * 2 + RATE * 22 / 10;   // ~2,8 s
static constexpr uint32_t CHIME_ATT = RATE / 200;                        // 5 ms Anschlag
struct ChimeVoice {
  uint32_t ph1, inc1, ph2, inc2;  // Phasen (32 Bit = eine Periode)
  int32_t e1, e2;                 // Huellkurven in Q30
};
static ChimeVoice cv[CHIME_NOTES];
static int16_t sinTab[257];
static int32_t decay1 = 0, decay2 = 0;  // Abklingfaktor pro Sample (Q30)
static uint32_t chimePos = 0;
static bool chimeActive = false;

static void chimeInit() {
  for (int i = 0; i <= 256; i++) sinTab[i] = (int16_t)lroundf(32767.f * sinf(2.f * (float)M_PI * i / 256.f));
  decay1 = (int32_t)(expf(-1.f / (0.45f * RATE)) * 1073741824.f);  // Grundton: tau 0,45 s
  decay2 = (int32_t)(expf(-1.f / (0.16f * RATE)) * 1073741824.f);  // Oktave klingt schneller ab
  for (int n = 0; n < CHIME_NOTES; n++) {
    cv[n].inc1 = (uint32_t)(CHIME_FREQ[n] / RATE * 4294967296.f);
    cv[n].inc2 = cv[n].inc1 * 2;
  }
}

static inline int32_t sinLookup(uint32_t ph) {  // linear interpoliert, +-32767
  uint32_t i = ph >> 24, fr = (ph >> 8) & 0xFFFF;
  int32_t a = sinTab[i], b = sinTab[i + 1];
  return a + (((b - a) * (int32_t)fr) >> 16);
}

static void chimeBegin() {
  chimePos = 0;
  chimeActive = true;
  for (ChimeVoice &v : cv) v.ph1 = v.ph2 = 0, v.e1 = v.e2 = 0;
}

static void chimePlay() {
  static const int32_t E1 = (int32_t)(0.34f * 1073741824.f), E2 = (int32_t)(0.10f * 1073741824.f);
  for (int i = 0; i < CHUNK; i++) {
    int32_t mix = 0;
    if (chimeActive) {
      for (int n = 0; n < CHIME_NOTES; n++) {
        const uint32_t st = n * CHIME_STEP;
        if (chimePos < st) break;
        ChimeVoice &v = cv[n];
        const uint32_t k = chimePos - st;
        if (k == 0) v.e1 = E1, v.e2 = E2;
        int32_t s = (int32_t)(((int64_t)sinLookup(v.ph1) * v.e1 + (int64_t)sinLookup(v.ph2) * v.e2) >> 30);
        if (k < CHIME_ATT) s = s * (int32_t)k / (int32_t)CHIME_ATT;
        mix += s;
        v.ph1 += v.inc1;
        v.ph2 += v.inc2;
        v.e1 = (int32_t)(((int64_t)v.e1 * decay1) >> 30);
        v.e2 = (int32_t)(((int64_t)v.e2 * decay2) >> 30);
      }
      if (++chimePos >= CHIME_LEN) chimeActive = false;
    }
    int32_t out = (int32_t)(mix * gainStep());
    buf[i] = (int16_t)(out > 32767 ? 32767 : (out < -32768 ? -32768 : out));
  }
}

static bool useSample = false;

// Audio-Task: erzeugt Block fuer Block und schreibt blockierend in den DMA-Puffer.
// Er wartet also immer genau so lange, bis wieder Platz ist, und laeuft unabhaengig
// davon, wie lange die Animation fuer ein Bild braucht. In der Ruhe gehen Nullen raus.
static void audioTask(void *) {
  for (;;) {
    const bool screaming = aScreaming;
    if (!screaming) useSample = HAVE_SAMPLE && aVoice == 1;  // Klang nur zwischen zwei Schreien wechseln
    if (chimeReq) {
      chimeReq = false;
      chimeBegin();
    }
    if (screaming) chimeActive = false;  // Schrei hat Vorrang
#if HAVE_SAMPLE
    const bool screamBusy = useSample ? (screaming || sampleEnv > 0.f) : (screaming || env >= 0.001f);
#else
    const bool screamBusy = screaming || env >= 0.001f;
#endif
    gainTarget = volGain(aVolume);
    if (!screamBusy && !chimeActive) {
      gain = gainTarget;  // in der Ruhe direkt uebernehmen: naechster Schrei startet richtig laut
      memset(buf, 0, sizeof(buf));
    } else if (!screamBusy) {
      chimePlay();  // sanfter Ton (startet erst, wenn ein Schrei ausgeklungen ist)
#if HAVE_SAMPLE
    } else if (useSample) {
      samplePlay(screaming);
#endif
    } else {
      synth(screaming);
    }
    for (int i = 0; i < CHUNK; i++) frame[2 * i] = frame[2 * i + 1] = buf[i];
    size_t written = 0;
    i2s_write(PORT, frame, sizeof(frame), &written, portMAX_DELAY);
  }
}

// ---------------------------------------------------------------- Schnittstelle
void soundInit(uint8_t m) {
  mode = m;
  if (mode == 1) {
    TONE_ATTACH();
    TONE_SET(0);
  } else if (mode == 2) {
    i2sInit();
    // Prioritaet 5: vor der Animation (loop, 1), hinter dem WLAN-Stack
    if (i2sOk && xTaskCreate(audioTask, "audio", 4096, nullptr, 5, nullptr) != pdPASS) {
      i2sOk = false;
      Serial.println("Audio-Task konnte nicht starten - Ton aus");
    }
  }
}

void soundUpdate(uint32_t now, bool screaming, uint8_t volume, uint8_t voice) {
  if (mode == 1) {
    piezoUpdate(now, screaming, volume);
  } else if (mode == 2) {
    // nur weitergeben, den Ton erzeugt der Audio-Task
    aVolume = volume;
    aVoice = voice;
    aScreaming = screaming;
  }
}

void soundChime() {
  if (mode != 0) chimeReq = true;
}

bool soundHasSample() { return HAVE_SAMPLE; }

uint8_t soundActiveMode() { return mode; }

bool soundOk() { return mode != 2 || i2sOk; }
