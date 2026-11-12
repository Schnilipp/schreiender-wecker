#pragma once
// Optionaler Ton fuer den Schrei. Auswahl ueber SOUND_MODE in config.h:
//   0 = kein Ton
//   1 = passiver Piezo-Summer an BUZZER_PIN (PWM-Piepser)
//   2 = Lautsprecher ueber I2S-Verstaerker MAX98357A (synthetischer Schrei)
// Ohne angeschlossene Hardware ist jeder Modus harmlos.
#include <stdint.h>

void soundInit();
// jede Loop-Runde aufrufen; screaming = Schrei aktiv
void soundUpdate(uint32_t nowMs, bool screaming);
