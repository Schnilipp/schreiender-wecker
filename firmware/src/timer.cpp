#include "timer.h"

#include <Arduino.h>

#include "app.h"
#include "settings.h"

static TimerMode mode = TimerMode::Off;
static TimerPhase phase = TimerPhase::Run;
static bool paused = false;
static uint32_t phaseEnd = 0;      // millis() am Ende der Phase (wenn nicht pausiert)
static uint32_t totalMs = 0;       // Laenge der Phase
static uint32_t pausedRemain = 0;  // Restzeit beim Pausieren
static uint16_t round_ = 0;

static void beginPhase(TimerPhase p, uint32_t ms) {
  phase = p;
  totalMs = ms;
  paused = false;
  phaseEnd = millis() + ms;
}

static uint32_t remaining(uint32_t now) {
  if (mode == TimerMode::Off) return 0;
  if (paused) return pausedRemain;
  int32_t r = (int32_t)(phaseEnd - now);
  return r > 0 ? (uint32_t)r : 0;
}

// Phase ist vorbei: naechste Phase starten oder beenden. Die Laengen werden erst
// hier gelesen, Aenderungen waehrend eines Pomodoros gelten ab der naechsten Phase.
static void finishPhase(bool signal) {
  if (mode == TimerMode::Timer) {
    mode = TimerMode::Off;
    Serial.println("Timer abgelaufen");
    if (signal) appSignal(settings.timerSound);
    return;
  }
  if (phase == TimerPhase::Work) {
    if (settings.pomoRounds && round_ >= settings.pomoRounds) {
      mode = TimerMode::Off;
      Serial.println("Pomodoro: alle Runden geschafft");
      if (signal) appSignal(settings.pomoDoneSound);
      return;
    }
    Serial.printf("Pomodoro: Pause nach Runde %u\n", round_);
    if (signal) appSignal(settings.pomoWorkEndSound);
    beginPhase(TimerPhase::Break, settings.pomoBreak * 60000UL);
  } else {
    round_++;
    Serial.printf("Pomodoro: Runde %u\n", round_);
    if (signal) appSignal(settings.pomoBreakEndSound);
    beginPhase(TimerPhase::Work, settings.pomoWork * 60000UL);
  }
}

void timerStart(uint32_t seconds) {
  if (seconds < 1) seconds = 1;
  if (seconds > 43200) seconds = 43200;
  mode = TimerMode::Timer;
  round_ = 0;
  beginPhase(TimerPhase::Run, seconds * 1000UL);
  Serial.printf("Timer: %lu s\n", (unsigned long)seconds);
}

void pomodoroStart() {
  mode = TimerMode::Pomodoro;
  round_ = 1;
  beginPhase(TimerPhase::Work, settings.pomoWork * 60000UL);
  Serial.printf("Pomodoro: %u/%u min, %u Runden\n", settings.pomoWork, settings.pomoBreak, settings.pomoRounds);
}

void timerPause() {
  if (mode == TimerMode::Off || paused) return;
  pausedRemain = remaining(millis());
  paused = true;
}

void timerResume() {
  if (mode == TimerMode::Off || !paused) return;
  phaseEnd = millis() + pausedRemain;
  paused = false;
}

void timerStop() {
  mode = TimerMode::Off;
  paused = false;
}

void timerSkip() {
  if (mode == TimerMode::Pomodoro) finishPhase(false);
}

void timerUpdate(uint32_t now) {
  if (mode != TimerMode::Off && !paused && (int32_t)(now - phaseEnd) >= 0) finishPhase(true);
}

TimerInfo timerInfo() {
  TimerInfo t;
  t.mode = mode;
  t.phase = phase;
  t.paused = paused;
  t.totalMs = mode == TimerMode::Off ? 0 : totalMs;
  t.remainingMs = remaining(millis());
  t.round = round_;
  t.rounds = settings.pomoRounds;
  return t;
}
