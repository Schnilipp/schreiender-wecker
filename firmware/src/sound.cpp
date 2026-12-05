#include "sound.h"

#include <Arduino.h>
#include <driver/i2s.h>
#include <esp_random.h>
#include <math.h>

#include "config.h"

static uint8_t mode = 0;

// ---------------------------------------------------------------- Piezo (PWM)
#if ESP_ARDUINO_VERSION_MAJOR >= 3
#define TONE_ATTACH() ledcAttach(BUZZER_PIN, 2000, 8)
#define TONE_SET(f) ledcWriteTone(BUZZER_PIN, f)
#else
#define TONE_ATTACH() (ledcSetup(1, 2000, 8), ledcAttachPin(BUZZER_PIN, 1))
#define TONE_SET(f) ledcWriteTone(1, f)
#endif

static void piezoUpdate(uint32_t now, bool screaming) {
  static uint32_t last = 0, lastFreq = 1;
  uint32_t f = 0;
  if (screaming) {
    uint32_t ph = now % 600;  // zwei schrille Piepser, kurze Pause
    if (ph < 120) f = 2600;
    else if (ph < 160) f = 0;
    else if (ph < 280) f = 3100;
  }
  if (f != lastFreq || now - last > 1000) {
    TONE_SET(f);
    lastFreq = f;
    last = now;
  }
}

// ---------------------------------------------------------------- I2S + MAX98357A
static constexpr int RATE = 16000;
static constexpr int CHUNK = 128;  // Samples pro Schreibvorgang
static const i2s_port_t PORT = I2S_NUM_0;
static int16_t buf[CHUNK];
static float phase = 0, phase2 = 0;
static uint32_t t = 0;  // Sample-Zaehler
static float env = 0;   // Huellkurve
static bool i2sOk = false;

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
static void synth(bool screaming, float vol) {
  for (int i = 0; i < CHUNK; i++, t++) {
    float target = screaming ? 1.f : 0.f;
    env += (target - env) * (target > env ? 0.004f : 0.0015f);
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
    buf[i] = (int16_t)(s * vol * 26000.f);
  }
}

static void i2sUpdate(bool screaming, uint8_t volume) {
  static bool silentSent = false;
  static size_t pending = 0;  // noch offene Bytes von buf
  if (!i2sOk) return;
  if (!screaming && env < 0.001f && pending == 0) {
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
      synth(screaming, volume / 100.f);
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

void soundUpdate(uint32_t now, bool screaming, uint8_t volume) {
  if (mode == 1) piezoUpdate(now, screaming);
  else if (mode == 2) i2sUpdate(screaming, volume);
}
