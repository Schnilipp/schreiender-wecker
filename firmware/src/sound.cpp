#include "sound.h"

#include <Arduino.h>
#include <driver/i2s.h>
#include <esp_random.h>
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

// Lautstaerke -> Tastverhaeltnis (0..511 von 1024). Die Grundwelle eines Rechtecks
// mit Tastverhaeltnis D hat die Amplitude ~ sin(pi*D); 50 % ist am lautesten.
static uint32_t piezoDuty(uint8_t volume) {
  float a = volGain(volume);
  if (a <= 0.f) return 0;
  uint32_t d = (uint32_t)(asinf(a) / (float)M_PI * 1024.f + 0.5f);
  return d < 1 ? 1 : (d > 0x1FF ? 0x1FF : d);
}

static void piezoUpdate(uint32_t now, bool screaming, uint8_t volume) {
  static uint32_t last = 0, lastFreq = 1, lastDuty = 0;
  static uint8_t lastVol = 255;
  if (volume != lastVol) {
    lastDuty = piezoDuty(volume);
    lastVol = volume;
    last = now - 1001;  // sofort neu setzen (wirkt auch waehrend des Schreis)
  }
  uint32_t f = 0;
  if (screaming && lastDuty) {
    uint32_t ph = now % 600;  // zwei schrille Piepser, kurze Pause
    if (ph < 120) f = 2600;
    else if (ph < 160) f = 0;
    else if (ph < 280) f = 3100;
  }
  if (f != lastFreq || now - last > 1000) {
    TONE_SET(f);
    if (f) TONE_DUTY(lastDuty);
    lastFreq = f;
    last = now;
  }
}

// ---------------------------------------------------------------- I2S + MAX98357A
static constexpr int RATE = 22050;  // = SCREAM_RATE der Aufnahme
#if HAVE_SAMPLE
static_assert(SCREAM_RATE == RATE, "scream_sample.h mit 22050 Hz erzeugen");
#endif
static constexpr int CHUNK = 128;  // Samples pro Schreibvorgang
static const i2s_port_t PORT = I2S_NUM_0;
static int16_t buf[CHUNK];
static float phase = 0, phase2 = 0;
static uint32_t t = 0;  // Sample-Zaehler
static float env = 0;   // Huellkurve
static float gain = 0;  // aktuelle Verstaerkung, gleitet zur eingestellten Lautstaerke
static float gainTarget = 0;
static bool i2sOk = false;

// pro Sample aufrufen: Lautstaerke-Aenderungen in ~20 ms einblenden statt springen
static inline float gainStep() {
  gain += (gainTarget - gain) * 0.0023f;
  return gain;
}

static void i2sInit() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.dma_buf_count = 6;
  cfg.dma_buf_len = CHUNK;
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
}

// Ein "Schrei": schnarrende Saegezahn-Stimme, die auf und ab heult,
// mit zweiter, leicht verstimmter Stimme und etwas Rauschen.
static void synth(bool screaming) {
  for (int i = 0; i < CHUNK; i++, t++) {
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

static bool useSample = false;

static void i2sUpdate(bool screaming, uint8_t volume) {
  static bool silentSent = false;
  static size_t pending = 0;  // noch offene Bytes von buf
  if (!i2sOk) return;
#if HAVE_SAMPLE
  const bool busy = useSample ? (screaming || sampleEnv > 0.f) : (screaming || env >= 0.001f);
#else
  const bool busy = screaming || env >= 0.001f;
#endif
  gainTarget = volGain(volume);
  if (!busy && pending == 0) {
    gain = gainTarget;  // in der Ruhe direkt uebernehmen: naechster Schrei startet richtig laut
    if (!silentSent) {
      i2s_zero_dma_buffer(PORT);
      silentSent = true;
    }
    return;
  }
  silentSent = false;
  // so viel nachfuellen, wie ohne Warten in den DMA-Puffer passt;
  // ein angefangener Block wird in der naechsten Runde fertig geschrieben
  for (int k = 0; k < 6; k++) {
    if (pending == 0) {
#if HAVE_SAMPLE
      if (useSample) samplePlay(screaming);
      else synth(screaming);
#else
      synth(screaming);
#endif
      pending = sizeof(buf);
    }
    size_t written = 0;
    i2s_write(PORT, (const uint8_t *)buf + (sizeof(buf) - pending), pending, &written, 0);
    pending -= written;
    if (pending > 0) break;  // DMA voll -> naechste Loop-Runde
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
  }
}

void soundUpdate(uint32_t now, bool screaming, uint8_t volume, uint8_t voice) {
  if (mode == 1) {
    piezoUpdate(now, screaming, volume);
  } else if (mode == 2) {
    // Klang nur zwischen zwei Schreien umschalten, nicht mittendrin
    if (!screaming) useSample = HAVE_SAMPLE && voice == 1;
    i2sUpdate(screaming, volume);
  }
}

bool soundHasSample() { return HAVE_SAMPLE; }
