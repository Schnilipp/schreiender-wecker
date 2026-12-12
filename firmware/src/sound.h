#pragma once
// Optionaler Ton fuer den Schrei. Modus kommt aus den Einstellungen:
//   0 = kein Ton
//   1 = passiver Piezo-Summer an BUZZER_PIN (PWM-Piepser)
//   2 = Lautsprecher ueber I2S-Verstaerker MAX98357A
//       (Original-Aufnahme aus scream_sample.h oder synthetischer Schrei)
// Ohne angeschlossene Hardware ist jeder Modus harmlos.
#include <stdint.h>

// Einmal beim Start aufrufen (Moduswechsel wirkt erst nach Neustart).
void soundInit(uint8_t mode);
// jede Loop-Runde aufrufen; screaming = Schrei aktiv,
// volume 0..100 (Lautsprecher und Piezo, wirkt sofort, auch mitten im Schrei),
// voice: 0 = synthetischer Schrei, 1 = Original-Aufnahme (falls einkompiliert)
void soundUpdate(uint32_t nowMs, bool screaming, uint8_t volume, uint8_t voice);
// sanften Ton (Gong, ca. 2,7 s) einmal abspielen; ein Schrei hat Vorrang
void soundChime();
// true, wenn firmware/include/scream_sample.h beim Bauen vorhanden war
bool soundHasSample();
// tatsaechlich laufender Modus (ein geaenderter Modus wirkt erst nach Neustart)
uint8_t soundActiveMode();
// false, wenn der I2S-Treiber fuer den MAX98357A nicht starten konnte
bool soundOk();
