#pragma once
// Optionaler Ton fuer den Schrei. Modus kommt aus den Einstellungen:
//   0 = kein Ton
//   1 = passiver Piezo-Summer an BUZZER_PIN (PWM-Piepser)
//   2 = Lautsprecher ueber I2S-Verstaerker MAX98357A (synthetischer Schrei)
// Ohne angeschlossene Hardware ist jeder Modus harmlos.
#include <stdint.h>

// Einmal beim Start aufrufen (Moduswechsel wirkt erst nach Neustart).
void soundInit(uint8_t mode);
// jede Loop-Runde aufrufen; screaming = Schrei aktiv, volume 0..100
void soundUpdate(uint32_t nowMs, bool screaming, uint8_t volume);
