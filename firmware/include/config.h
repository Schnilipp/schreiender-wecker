#pragma once
// ============================================================================
//  Konfiguration "Der seltsame Wecker"
//
//  Fest eingebaut sind hier nur die Verdrahtung und die Werkseinstellungen.
//  Alles andere (Zeitzone, Weckzeiten, Schlafenszeit, Helligkeit, Ton, ...)
//  wird im Webinterface eingestellt und im Flash (NVS) gespeichert:
//      http://seltsamer-wecker.local
// ============================================================================

#define FW_VERSION "1.3.0"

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

// Ton (optional):
//   Piezo:      BUZZER_PIN -> Piezo -> GND
//   MAX98357A:  VIN -> 5V, GND -> GND, BCLK -> I2S_BCLK, LRC -> I2S_LRC, DIN -> I2S_DOUT
#define BUZZER_PIN 10
#define I2S_BCLK 20
#define I2S_LRC 21
#define I2S_DOUT 10

// ---------------------------------------------------------------- WLAN-Einrichtung
// Ohne gespeichertes WLAN oeffnet der Wecker einen Hotspot mit diesem Namen.
#define WIFI_AP_NAME "Seltsamer-Wecker"

// ---------------------------------------------------------------- Werkseinstellungen
// Gelten beim allerersten Start und nach "Werkseinstellungen" im Webinterface.
#define DEF_HOSTNAME "seltsamer-wecker"   // -> http://seltsamer-wecker.local
#define DEF_TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"  // Deutschland (MEZ/MESZ)
#define DEF_NTP1 "pool.ntp.org"
#define DEF_NTP2 "time.cloudflare.com"

#define DEF_ALARM_HOUR 7
#define DEF_ALARM_MINUTE 0
#define DEF_ALARM_DURATION_S 30
#define DEF_HOURLY_SCREAM 1          // kurzer Schrei zur vollen Stunde (nicht nachts)
#define DEF_HOURLY_SCREAM_S 3

#define DEF_NIGHT_ENABLED 1          // Schlafenszeit: gedimmt, Augen fast zu
#define DEF_NIGHT_FROM_H 22
#define DEF_NIGHT_FROM_M 0
#define DEF_NIGHT_TO_H 7
#define DEF_NIGHT_TO_M 0

#define DEF_BRIGHTNESS_DAY 255       // 0..255
#define DEF_BRIGHTNESS_NIGHT 40
#define DEF_SHOW_SECOND_HAND 0       // das Original hat keinen Sekundenzeiger

#ifndef DEF_SOUND_MODE
#define DEF_SOUND_MODE 0             // 0 = aus, 1 = Piezo, 2 = MAX98357A + Lautsprecher
#endif
#define DEF_SOUND_VOLUME 75          // 0..100, Kurve nach Gehoer (75 % ~ -5 dB)
#define DEF_SCREAM_VOICE 1           // 1 = Original-Aufnahme (falls vorhanden), 0 = synthetisch

#define DEF_ROTATION 0               // 0..3, falls die "12" nicht oben ist
#define DEF_SPI_HZ 40000000          // bei Bildfehlern 20000000
#define DEF_MAX_FPS 30
