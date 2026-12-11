#include "settings.h"

#include <Preferences.h>
#include <stddef.h>
#include <string.h>

#include "config.h"

Settings settings;

// Bei Aenderung der Struktur hochzaehlen: alte Daten werden dann verworfen.
static constexpr uint32_t SETTINGS_VERSION = 2;
static const char *NS = "wecker";

static void copyStr(char *dst, size_t n, const char *src) {
  strncpy(dst, src ? src : "", n - 1);
  dst[n - 1] = 0;
}

template <typename T>
static T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

void settingsDefaults(Settings &s) {
  memset(&s, 0, sizeof(s));
  copyStr(s.timezone, sizeof(s.timezone), DEF_TIMEZONE);
  copyStr(s.tzLabel, sizeof(s.tzLabel), "Europe/Berlin");
  copyStr(s.ntp1, sizeof(s.ntp1), DEF_NTP1);
  copyStr(s.ntp2, sizeof(s.ntp2), DEF_NTP2);
  copyStr(s.hostname, sizeof(s.hostname), DEF_HOSTNAME);
  s.alarmCount = 1;
  s.alarms[0] = {1, DEF_ALARM_HOUR, DEF_ALARM_MINUTE, 0x1F /* Mo-Fr */, DEF_ALARM_DURATION_S};
  s.hourlyEnabled = DEF_HOURLY_SCREAM;
  s.hourlyDuration = DEF_HOURLY_SCREAM_S;
  s.nightEnabled = DEF_NIGHT_ENABLED;
  s.nightFromH = DEF_NIGHT_FROM_H;
  s.nightFromM = DEF_NIGHT_FROM_M;
  s.nightToH = DEF_NIGHT_TO_H;
  s.nightToM = DEF_NIGHT_TO_M;
  s.brightnessDay = DEF_BRIGHTNESS_DAY;
  s.brightnessNight = DEF_BRIGHTNESS_NIGHT;
  s.showSecondHand = DEF_SHOW_SECOND_HAND;
  s.soundMode = DEF_SOUND_MODE;
  s.volume = DEF_SOUND_VOLUME;
  s.rotation = DEF_ROTATION;
  s.maxFps = DEF_MAX_FPS;
  s.spiHz = DEF_SPI_HZ;
  s.screamVoice = DEF_SCREAM_VOICE;
}

void settingsLoad() {
  settingsDefaults(settings);
  Preferences p;
  if (!p.begin(NS, true)) return;  // noch nie gespeichert
  // Kuerzere Datensaetze (aeltere Firmware, Felder wurden hinten angehaengt) sind erlaubt:
  // fehlende Felder behalten ihre Werkseinstellung.
  static constexpr size_t MIN_LEN = offsetof(Settings, spiHz) + sizeof(uint32_t);
  size_t len = p.getBytesLength("cfg");
  if (p.getUInt("ver", 0) == SETTINGS_VERSION && len >= MIN_LEN && len <= sizeof(Settings)) {
    Settings tmp = settings;  // Werkswerte als Basis
    if (p.getBytes("cfg", &tmp, len) == len) {
      // Strings sicher terminieren, Bereiche pruefen
      tmp.timezone[sizeof(tmp.timezone) - 1] = 0;
      tmp.tzLabel[sizeof(tmp.tzLabel) - 1] = 0;
      tmp.ntp1[sizeof(tmp.ntp1) - 1] = 0;
      tmp.ntp2[sizeof(tmp.ntp2) - 1] = 0;
      tmp.hostname[sizeof(tmp.hostname) - 1] = 0;
      tmp.webPassword[sizeof(tmp.webPassword) - 1] = 0;
      tmp.alarmCount = clampv<uint8_t>(tmp.alarmCount, 0, MAX_ALARMS);
      tmp.rotation &= 3;
      tmp.maxFps = clampv<uint8_t>(tmp.maxFps, 5, 60);
      tmp.spiHz = clampv<uint32_t>(tmp.spiHz, 10000000, 80000000);
      tmp.screamVoice = tmp.screamVoice ? 1 : 0;
      if (tmp.hostname[0] == 0) copyStr(tmp.hostname, sizeof(tmp.hostname), DEF_HOSTNAME);
      settings = tmp;
    }
  }
  p.end();
}

bool settingsSave() {
  Preferences p;
  if (!p.begin(NS, false)) return false;
  bool ok = p.putBytes("cfg", &settings, sizeof(settings)) == sizeof(settings);
  ok = ok && p.putUInt("ver", SETTINGS_VERSION);
  p.end();
  return ok;
}

// ---------------------------------------------------------------- JSON
void settingsToJson(const Settings &s, JsonObject o) {
  o["timezone"] = s.timezone;
  o["tzLabel"] = s.tzLabel;
  o["ntp1"] = s.ntp1;
  o["ntp2"] = s.ntp2;
  o["hostname"] = s.hostname;
  o["hasPassword"] = s.webPassword[0] != 0;  // Passwort selbst wird nie ausgegeben
  JsonArray a = o["alarms"].to<JsonArray>();
  for (int i = 0; i < s.alarmCount; i++) {
    JsonObject e = a.add<JsonObject>();
    e["enabled"] = (bool)s.alarms[i].enabled;
    char t[6];
    snprintf(t, sizeof(t), "%02u:%02u", s.alarms[i].hour, s.alarms[i].minute);
    e["time"] = t;
    e["days"] = s.alarms[i].days;
    e["duration"] = s.alarms[i].duration;
  }
  o["hourlyEnabled"] = (bool)s.hourlyEnabled;
  o["hourlyDuration"] = s.hourlyDuration;
  o["nightEnabled"] = (bool)s.nightEnabled;
  char t[6];
  snprintf(t, sizeof(t), "%02u:%02u", s.nightFromH, s.nightFromM);
  o["nightFrom"] = t;
  snprintf(t, sizeof(t), "%02u:%02u", s.nightToH, s.nightToM);
  o["nightTo"] = t;
  o["brightnessDay"] = s.brightnessDay;
  o["brightnessNight"] = s.brightnessNight;
  o["showSecondHand"] = (bool)s.showSecondHand;
  o["soundMode"] = s.soundMode;
  o["volume"] = s.volume;
  o["rotation"] = s.rotation;
  o["maxFps"] = s.maxFps;
  o["spiHz"] = s.spiHz;
  o["screamVoice"] = s.screamVoice;
}

static bool parseHHMM(const char *str, uint8_t &h, uint8_t &m) {
  if (!str) return false;
  unsigned hh, mm;
  if (sscanf(str, "%u:%u", &hh, &mm) != 2 || hh > 23 || mm > 59) return false;
  h = hh;
  m = mm;
  return true;
}

void settingsFromJson(Settings &s, JsonObjectConst o, bool &needsRestart) {
  needsRestart = false;
  if (o["timezone"].is<const char *>()) copyStr(s.timezone, sizeof(s.timezone), o["timezone"]);
  if (o["tzLabel"].is<const char *>()) copyStr(s.tzLabel, sizeof(s.tzLabel), o["tzLabel"]);
  if (o["ntp1"].is<const char *>()) copyStr(s.ntp1, sizeof(s.ntp1), o["ntp1"]);
  if (o["ntp2"].is<const char *>()) copyStr(s.ntp2, sizeof(s.ntp2), o["ntp2"]);
  if (o["hostname"].is<const char *>()) {
    // nur a-z, 0-9 und '-' (mDNS-Name)
    char h[sizeof(s.hostname)];
    size_t n = 0;
    for (const char *p = o["hostname"].as<const char *>(); *p && n < sizeof(h) - 1; p++) {
      char ch = *p;
      if (ch >= 'A' && ch <= 'Z') ch += 32;
      if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-') h[n++] = ch;
    }
    h[n] = 0;
    if (n > 0 && strcmp(h, s.hostname) != 0) {
      copyStr(s.hostname, sizeof(s.hostname), h);
      needsRestart = true;
    }
  }
  if (o["webPassword"].is<const char *>()) copyStr(s.webPassword, sizeof(s.webPassword), o["webPassword"]);

  if (o["alarms"].is<JsonArrayConst>()) {
    JsonArrayConst a = o["alarms"];
    uint8_t n = 0;
    for (JsonObjectConst e : a) {
      if (n >= MAX_ALARMS) break;
      AlarmEntry al{};
      if (!parseHHMM(e["time"] | "", al.hour, al.minute)) continue;
      al.enabled = e["enabled"] | true;
      al.days = (uint8_t)((e["days"] | 0x7F) & 0x7F);
      al.duration = clampv<uint16_t>(e["duration"] | 30, 1, 600);
      s.alarms[n++] = al;
    }
    s.alarmCount = n;
  }
  if (o["hourlyEnabled"].is<bool>()) s.hourlyEnabled = o["hourlyEnabled"];
  if (!o["hourlyDuration"].isNull()) s.hourlyDuration = clampv<uint16_t>(o["hourlyDuration"], 1, 60);
  if (o["nightEnabled"].is<bool>()) s.nightEnabled = o["nightEnabled"];
  parseHHMM(o["nightFrom"] | "", s.nightFromH, s.nightFromM);
  parseHHMM(o["nightTo"] | "", s.nightToH, s.nightToM);
  if (!o["brightnessDay"].isNull()) s.brightnessDay = clampv<int>(o["brightnessDay"], 5, 255);
  if (!o["brightnessNight"].isNull()) s.brightnessNight = clampv<int>(o["brightnessNight"], 0, 255);
  if (o["showSecondHand"].is<bool>()) s.showSecondHand = o["showSecondHand"];
  if (!o["soundMode"].isNull()) {
    uint8_t m = clampv<int>(o["soundMode"], 0, 2);
    if (m != s.soundMode) needsRestart = true;
    s.soundMode = m;
  }
  if (!o["volume"].isNull()) s.volume = clampv<int>(o["volume"], 0, 100);
  if (!o["rotation"].isNull()) s.rotation = (uint8_t)((int)o["rotation"] & 3);
  if (!o["maxFps"].isNull()) s.maxFps = clampv<int>(o["maxFps"], 5, 60);
  if (!o["screamVoice"].isNull()) s.screamVoice = ((int)o["screamVoice"]) ? 1 : 0;
  if (!o["spiHz"].isNull()) {
    uint32_t hz = clampv<uint32_t>(o["spiHz"], 10000000, 80000000);
    if (hz != s.spiHz) needsRestart = true;
    s.spiHz = hz;
  }
}
