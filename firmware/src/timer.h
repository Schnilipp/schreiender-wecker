#pragma once
// Kurzzeit-Timer und Pomodoro (Arbeiten und Pause im Wechsel).
// Laeuft mit millis(), braucht also weder WLAN noch Uhrzeit. Ein laufender Timer
// wird nicht gespeichert: nach Neustart oder Stromausfall ist er weg.
// Am Ende einer Phase ruft das Modul appSignal() mit dem eingestellten Signal auf
// (0 = still, 1 = sanfter Ton, 2 = Schrei).
#include <stdint.h>

enum class TimerMode : uint8_t { Off = 0, Timer = 1, Pomodoro = 2 };
enum class TimerPhase : uint8_t { Run = 0, Work = 1, Break = 2 };  // Run = einfacher Timer

struct TimerInfo {
  TimerMode mode;
  TimerPhase phase;
  bool paused;
  uint32_t totalMs;      // Laenge der aktuellen Phase
  uint32_t remainingMs;  // Restzeit der aktuellen Phase
  uint16_t round;        // Pomodoro: aktuelle Arbeitsphase (ab 1)
  uint8_t rounds;        // Pomodoro: Anzahl Arbeitsphasen, 0 = endlos
};

void timerStart(uint32_t seconds);  // einfacher Timer
void pomodoroStart();               // Pomodoro mit den Zeiten aus den Einstellungen
void timerPause();
void timerResume();
void timerStop();
void timerSkip();                   // Pomodoro: sofort zur naechsten Phase (ohne Signal)
void timerUpdate(uint32_t nowMs);   // jede Loop-Runde aufrufen
TimerInfo timerInfo();
