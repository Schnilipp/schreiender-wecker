#include "web.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>

#include "app.h"
#include "config.h"
#include "settings.h"
#include "sound.h"
#include "timer.h"
#include "webpage.h"

static WebServer server(80);
static bool started = false;
static String updateError;
static size_t updateTotal = 0;

static const char *AUTH_USER = "admin";

// Passwortschutz (HTTP Basic Auth), nur wenn ein Passwort gesetzt ist
static bool authOk() {
  if (settings.webPassword[0] == 0) return true;
  if (server.authenticate(AUTH_USER, settings.webPassword)) return true;
  server.requestAuthentication(BASIC_AUTH, "Der seltsame Wecker");
  return false;
}

static void sendJson(JsonDocument &doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", out);
}

static bool parseBody(JsonDocument &doc) {
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "text/plain", String("Ungueltiges JSON: ") + err.c_str());
    return false;
  }
  return true;
}

// Timer/Pomodoro-Zustand: mode 0 aus, 1 Timer, 2 Pomodoro; phase 0 Timer, 1 Arbeit, 2 Pause
static void timerToJson(JsonObject o) {
  TimerInfo t = timerInfo();
  o["mode"] = (int)t.mode;
  o["phase"] = (int)t.phase;
  o["paused"] = t.paused;
  o["remaining"] = t.remainingMs;
  o["total"] = t.totalMs;
  o["round"] = t.round;
  o["rounds"] = t.rounds;
}

// ---------------------------------------------------------------- Handler
static void handleIndex() {
  if (!authOk()) return;
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html; charset=utf-8", (const char *)INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
}

static void handleStatus() {
  if (!authOk()) return;
  JsonDocument doc;
  struct tm t;
  bool valid = appLocalTime(t);
  doc["timeValid"] = valid;
  if (valid) {
    JsonArray l = doc["local"].to<JsonArray>();
    l.add(t.tm_year + 1900);
    l.add(t.tm_mon + 1);
    l.add(t.tm_mday);
    l.add(t.tm_hour);
    l.add(t.tm_min);
    l.add(t.tm_sec);
  }
  doc["screaming"] = appIsScreaming();
  doc["night"] = appIsNight();
  char next[48];
  if (appNextAlarm(next, sizeof(next))) doc["nextAlarm"] = next;
  doc["ip"] = WiFi.localIP().toString();
  doc["ssid"] = WiFi.SSID();
  doc["rssi"] = WiFi.RSSI();
  doc["hostname"] = settings.hostname;
  doc["uptime"] = millis() / 1000;
  doc["heap"] = ESP.getFreeHeap();
  float fps;
  uint16_t frameMaxMs;
  appFrameStats(fps, frameMaxMs);
  doc["fps"] = roundf(fps * 10) / 10;
  doc["frameMaxMs"] = frameMaxMs;
  doc["version"] = FW_VERSION;
  doc["build"] = __DATE__ " " __TIME__;
  doc["soundMode"] = settings.soundMode;  // eingestellt
  doc["soundActive"] = soundActiveMode();  // laeuft gerade (Aenderung erst nach Neustart)
  doc["soundOk"] = soundOk();
  doc["hasSample"] = soundHasSample();
  timerToJson(doc["timer"].to<JsonObject>());
  sendJson(doc);
}

static void handleGetConfig() {
  if (!authOk()) return;
  JsonDocument doc;
  settingsToJson(settings, doc.to<JsonObject>());
  sendJson(doc);
}

static void handlePostConfig() {
  if (!authOk()) return;
  JsonDocument in;
  if (!parseBody(in)) return;
  char oldTz[sizeof(settings.timezone)], oldNtp1[sizeof(settings.ntp1)], oldNtp2[sizeof(settings.ntp2)];
  strcpy(oldTz, settings.timezone);
  strcpy(oldNtp1, settings.ntp1);
  strcpy(oldNtp2, settings.ntp2);
  bool restart = false;
  settingsFromJson(settings, in.as<JsonObjectConst>(), restart);
  bool timeChanged = strcmp(oldTz, settings.timezone) || strcmp(oldNtp1, settings.ntp1) || strcmp(oldNtp2, settings.ntp2);
  bool saved = settingsSave();
  appApplySettings(timeChanged);
  JsonDocument doc;
  doc["ok"] = saved;
  doc["restart"] = restart;
  settingsToJson(settings, doc["config"].to<JsonObject>());
  sendJson(doc, saved ? 200 : 500);
}

// Lautstaerke sofort uebernehmen (Regler im Webinterface). Waehrend des Ziehens
// nur anwenden, beim Loslassen ("save":true) auch dauerhaft speichern.
static void handleVolume() {
  if (!authOk()) return;
  JsonDocument in;
  if (!parseBody(in)) return;
  if (in["volume"].isNull()) {
    server.send(400, "text/plain", "volume fehlt");
    return;
  }
  int v = in["volume"].as<int>();
  settings.volume = (uint8_t)(v < 0 ? 0 : (v > 100 ? 100 : v));
  bool ok = !(in["save"] | false) || settingsSave();
  JsonDocument doc;
  doc["ok"] = ok;
  doc["volume"] = settings.volume;
  sendJson(doc, ok ? 200 : 500);
}

static void handleScream() {
  if (!authOk()) return;
  JsonDocument in;
  uint16_t s = 5;
  if (server.hasArg("plain") && !deserializeJson(in, server.arg("plain"))) s = in["seconds"] | 5;
  if (s < 1) s = 1;
  if (s > 600) s = 600;
  appScream(s);
  server.send(200, "application/json", "{\"ok\":true}");
}

// Timer/Pomodoro steuern: {"action":"timer","seconds":600} | "pomodoro" | "pause" |
// "resume" | "stop" | "skip". Die Timer-Dauer wird als letzter Wert gespeichert.
static void handleTimer() {
  if (!authOk()) return;
  JsonDocument in;
  if (!parseBody(in)) return;
  const char *a = in["action"] | "";
  if (!strcmp(a, "timer")) {
    long s = in["seconds"] | (long)settings.timerSeconds;
    s = s < 1 ? 1 : (s > 43200 ? 43200 : s);
    if (s != settings.timerSeconds) {
      settings.timerSeconds = (uint16_t)s;
      settingsSave();
    }
    timerStart((uint32_t)s);
  } else if (!strcmp(a, "pomodoro")) {
    pomodoroStart();
  } else if (!strcmp(a, "pause")) {
    timerPause();
  } else if (!strcmp(a, "resume")) {
    timerResume();
  } else if (!strcmp(a, "stop")) {
    timerStop();
  } else if (!strcmp(a, "skip")) {
    timerSkip();
  } else {
    server.send(400, "text/plain", "Unbekannte Aktion");
    return;
  }
  JsonDocument doc;
  timerToJson(doc.to<JsonObject>());
  sendJson(doc);
}

// sanften Ton zum Anhoeren abspielen
static void handleChime() {
  if (!authOk()) return;
  appSignal(1);
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleStop() {
  if (!authOk()) return;
  appStopScream();
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleSetTime() {
  if (!authOk()) return;
  JsonDocument in;
  if (!parseBody(in)) return;
  uint32_t epoch = in["epoch"] | 0;
  if (epoch < 1700000000UL) {  // Plausibilitaet: nach Nov. 2023
    server.send(400, "text/plain", "Ungueltige Zeit");
    return;
  }
  appSetTime((time_t)epoch);
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleRestart() {
  if (!authOk()) return;
  server.send(200, "application/json", "{\"ok\":true}");
  appRequestRestart(800);
}

static void handleFactory() {
  if (!authOk()) return;
  settingsDefaults(settings);
  settingsSave();
  server.send(200, "application/json", "{\"ok\":true}");
  appRequestRestart(800);
}

static void handleWifiReset() {
  if (!authOk()) return;
  server.send(200, "application/json", "{\"ok\":true}");
  delay(200);
  appWifiReset();
}

// ---- Firmware-Update ueber den Browser (multipart/form-data)
static void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    updateError = "";
    if (settings.webPassword[0] && !server.authenticate(AUTH_USER, settings.webPassword)) {
      updateError = "Passwort erforderlich";
      return;
    }
    updateTotal = server.hasArg("size") ? (size_t)server.arg("size").toInt() : 0;
    Serial.printf("Update: %s (%u Bytes)\n", up.filename.c_str(), (unsigned)updateTotal);
    if (!Update.begin(updateTotal > 0 ? updateTotal : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      updateError = String("Update.begin: ") + Update.errorString();
      return;
    }
    appUpdateProgress(0);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (updateError.length() || !Update.isRunning()) return;
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      updateError = String("Schreiben fehlgeschlagen: ") + Update.errorString();
      Update.abort();
      appUpdateProgress(-1);
      return;
    }
    if (updateTotal) appUpdateProgress((int)(Update.progress() * 100ULL / updateTotal));
  } else if (up.status == UPLOAD_FILE_END) {
    if (updateError.length() || !Update.isRunning()) return;
    if (!Update.end(true)) {
      updateError = String("Abschluss fehlgeschlagen: ") + Update.errorString();
      appUpdateProgress(-1);
    } else {
      appUpdateProgress(100);
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (Update.isRunning()) Update.abort();
    updateError = "Upload abgebrochen";
    appUpdateProgress(-1);
  }
}

static void handleUpdateDone() {
  if (updateError.length() || Update.hasError()) {
    if (updateError == "Passwort erforderlich") {
      server.requestAuthentication(BASIC_AUTH, "Der seltsame Wecker");
      return;
    }
    server.send(500, "text/plain", updateError.length() ? updateError : String(Update.errorString()));
    appApplySettings(false);  // Anzeige wiederherstellen
    return;
  }
  server.send(200, "text/plain", "OK");
  appRequestRestart(1000);
}

// ---------------------------------------------------------------- OTA aus PlatformIO
static void otaBegin() {
  ArduinoOTA.setHostname(settings.hostname);
  if (settings.webPassword[0]) ArduinoOTA.setPassword(settings.webPassword);
  ArduinoOTA.onStart([]() { appUpdateProgress(0); });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    if (total) appUpdateProgress((int)(done * 100ULL / total));
  });
  ArduinoOTA.onEnd([]() { appUpdateProgress(100); });
  ArduinoOTA.onError([](ota_error_t) {
    appUpdateProgress(-1);
    appApplySettings(false);
  });
  ArduinoOTA.begin();  // startet auch mDNS unter <hostname>.local
}

// ---------------------------------------------------------------- Start / Loop
void webBegin() {
  if (started) return;
  otaBegin();
  MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, handleIndex);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/config", HTTP_GET, handleGetConfig);
  server.on("/api/config", HTTP_POST, handlePostConfig);
  server.on("/api/volume", HTTP_POST, handleVolume);
  server.on("/api/scream", HTTP_POST, handleScream);
  server.on("/api/stop", HTTP_POST, handleStop);
  server.on("/api/timer", HTTP_POST, handleTimer);
  server.on("/api/chime", HTTP_POST, handleChime);
  server.on("/api/time", HTTP_POST, handleSetTime);
  server.on("/api/restart", HTTP_POST, handleRestart);
  server.on("/api/factory", HTTP_POST, handleFactory);
  server.on("/api/wifireset", HTTP_POST, handleWifiReset);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound([]() { server.send(404, "text/plain", "Nicht gefunden"); });
  server.begin();
  started = true;
  Serial.printf("Webinterface: http://%s.local  (http://%s)\n", settings.hostname, WiFi.localIP().toString().c_str());
}

void webLoop() {
  if (!started) return;
  server.handleClient();
  ArduinoOTA.handle();
}

bool webStarted() { return started; }
