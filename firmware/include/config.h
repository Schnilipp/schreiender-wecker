#pragma once
// ============================================================================
//  Konfiguration "Der seltsame Wecker"
// ============================================================================

// ---------------------------------------------------------------- Verdrahtung
// Display (GC9B72, 10-polig)  ->  ESP32-C3 SuperMini
//   GND -> GND,  VCC -> 3V3  (NUR 3,3 V!)
//   SCL -> GPIO 4, SDA -> GPIO 6, CS -> GPIO 7, DC -> GPIO 5,
//   RST -> GPIO 3, BL -> GPIO 1, SDO/TE -> frei lassen
#define TFT_SCLK 4
#define TFT_MOSI 6
#define TFT_CS 7
#define TFT_DC 5
#define TFT_RST 3
#define TFT_BL 1           // -1, wenn BL fest an 3V3 haengt (dann kein Dimmen)

#define TFT_SPI_HZ 40000000  // bei Bildfehlern auf 20000000 reduzieren
#define TFT_ROTATION 0       // 0..3, falls "12" nicht oben ist

// ---------------------------------------------------------------- Ton (optional)
// 0 = kein Ton (Standard)
// 1 = passiver Piezo-Summer 12 mm:  BUZZER_PIN -> Piezo -> GND
// 2 = Lautsprecher 28 mm ueber I2S-Verstaerker MAX98357A:
//       MAX VIN -> 5V, GND -> GND, BCLK -> I2S_BCLK, LRC -> I2S_LRC, DIN -> I2S_DOUT,
//       SD und GAIN frei lassen, Lautsprecher an die Schraubklemme (+/-)
#ifndef SOUND_MODE
#define SOUND_MODE 0
#endif
#define BUZZER_PIN 10
#define I2S_BCLK 20
#define I2S_LRC 21
#define I2S_DOUT 10
#define SOUND_VOLUME 60          // 0..100 (nur Modus 2)

// ---------------------------------------------------------------- Zeit / WLAN
// Beim ersten Start oeffnet der Wecker einen WLAN-Hotspot mit diesem Namen.
// Handy verbinden -> Heim-WLAN auswaehlen -> fertig (wird gespeichert).
#define WIFI_AP_NAME "Seltsamer-Wecker"
#define NTP_SERVER1 "pool.ntp.org"
#define NTP_SERVER2 "time.cloudflare.com"
#define TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"  // Deutschland (MEZ/MESZ)

// ---------------------------------------------------------------- Anzeige
#define SHOW_SECOND_HAND 0      // 1 = roter Sekundenzeiger (Original hat keinen)
#define BRIGHTNESS_DAY 255      // 0..255
#define BRIGHTNESS_NIGHT 40
#define NIGHT_FROM_HOUR 22      // Nachtmodus: gedimmt, Augen meist zu
#define NIGHT_TO_HOUR 7
#define MAX_FPS 30

// ---------------------------------------------------------------- Wecker
#define ALARM_ENABLED 1
#define ALARM_HOUR 7
#define ALARM_MINUTE 0
#define ALARM_DURATION_S 30     // so lange "schreit" der Wecker
#define HOURLY_SCREAM 1         // kurzer Schrei zur vollen Stunde (nicht nachts)
#define HOURLY_SCREAM_S 3
