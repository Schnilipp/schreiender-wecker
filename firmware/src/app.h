#pragma once
// Schnittstelle zwischen Webinterface (web.cpp) und Wecker-Logik (main.cpp).
#include <stdint.h>
#include <time.h>

void appScream(uint16_t seconds);  // sofort schreien lassen
// Signal fuer Timer/Pomodoro: 0 = still (nur Blinzeln), 1 = sanfter Ton, 2 = Schrei
void appSignal(uint8_t kind);
void appFrameStats(float &fps, uint16_t &maxMs);  // Bilder/s und laengste Pause (letzte 5 s)
void appStopScream();
bool appIsScreaming();
bool appIsNight();
bool appTimeValid();
bool appLocalTime(struct tm &out);         // false, solange keine gueltige Uhrzeit da ist
void appSetTime(time_t epoch);             // Uhrzeit manuell setzen (ohne Internet)
void appApplySettings(bool timeChanged);   // geaenderte Einstellungen sofort uebernehmen
bool appNextAlarm(char *buf, size_t len);  // Text fuer den naechsten Weckruf
void appWifiReset();                       // WLAN-Zugangsdaten loeschen + Neustart
void appRequestRestart(uint32_t delayMs);

// Firmware-Update: Fortschritt auf dem Display anzeigen (-1 = Fehler)
void appUpdateProgress(int percent);
