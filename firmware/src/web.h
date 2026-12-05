#pragma once
// Webinterface (http://<hostname>.local), REST-API, Firmware-Update ueber Browser und
// ArduinoOTA. Startet erst, wenn das WLAN verbunden ist.

void webBegin();   // nach erfolgreicher WLAN-Verbindung aufrufen
void webLoop();    // in jeder Loop-Runde aufrufen
bool webStarted();
