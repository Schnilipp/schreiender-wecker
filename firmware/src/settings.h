#pragma once
// Laufzeit-Einstellungen: im Webinterface aenderbar, im NVS-Flash gespeichert.
#include <ArduinoJson.h>
#include <stdint.h>

static constexpr int MAX_ALARMS = 8;

struct AlarmEntry {
  uint8_t enabled;
  uint8_t hour, minute;
  uint8_t days;       // Bit 0 = Montag ... Bit 6 = Sonntag
  uint16_t duration;  // Sekunden
};

struct Settings {
  // Zeit / Netz
  char timezone[64];  // POSIX-TZ, z.B. "CET-1CEST,M3.5.0,M10.5.0/3"
  char tzLabel[40];   // Anzeigename im Webinterface, z.B. "Europe/Berlin"
  char ntp1[48], ntp2[48];
  char hostname[32];
  char webPassword[32];  // leer = kein Passwort

  // Wecker
  AlarmEntry alarms[MAX_ALARMS];
  uint8_t alarmCount;
  uint8_t hourlyEnabled;
  uint16_t hourlyDuration;

  // Schlafenszeit
  uint8_t nightEnabled;
  uint8_t nightFromH, nightFromM, nightToH, nightToM;
  uint8_t brightnessDay, brightnessNight;

  // Anzeige / Ton
  uint8_t showSecondHand;
  uint8_t soundMode;  // 0 aus, 1 Piezo, 2 I2S
  uint8_t volume;     // 0..100
  uint8_t rotation;   // 0..3
  uint8_t maxFps;
  uint32_t spiHz;

  // Neue Felder nur HINTEN anhaengen: aeltere, kuerzere Datensaetze werden dann
  // beim Laden uebernommen und nur die neuen Felder auf Werkswerte gesetzt.
  uint8_t screamVoice;  // 0 = synthetisch, 1 = Original-Aufnahme

  // ab Firmware 1.4: Timer und Pomodoro. Signal: 0 = still, 1 = sanfter Ton, 2 = Schrei
  uint16_t timerSeconds;      // zuletzt eingestellte Timer-Dauer, 1..43200 s
  uint8_t timerSound;         // Timer abgelaufen
  uint8_t pomoWork;           // Minuten Arbeitsphase, 1..180
  uint8_t pomoBreak;          // Minuten Pause, 1..120
  uint8_t pomoRounds;         // Anzahl Arbeitsphasen, 0 = endlos
  uint8_t pomoWorkEndSound;   // Arbeitsphase vorbei (Pause beginnt)
  uint8_t pomoBreakEndSound;  // Pause vorbei (naechste Arbeitsphase)
  uint8_t pomoDoneSound;      // alle Runden geschafft
  uint8_t signalScreamSecs;   // Schreidauer bei Timer und Pomodoro, 1..60 s
};

extern Settings settings;

void settingsDefaults(Settings &s);
void settingsLoad();
bool settingsSave();

void settingsToJson(const Settings &s, JsonObject o);
// Uebernimmt die im JSON vorhandenen Felder (fehlende bleiben unveraendert).
// needsRestart wird true, wenn eine Aenderung erst nach Neustart wirkt.
void settingsFromJson(Settings &s, JsonObjectConst o, bool &needsRestart);
