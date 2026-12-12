# Bauanleitung und Funktionsweise

Diese Anleitung beschreibt den kompletten Weg vom Einkauf bis zum fertigen Wecker. Dazu erklärt sie, wie
Firmware, Zifferblatt und Gehäuse funktionieren, damit du alles selbst anpassen kannst.

**Inhalt**

1. [Überblick](#1-überblick)
2. [Stückliste](#2-stückliste)
3. [Werkzeug und Software](#3-werkzeug-und-software)
4. [Gehäuse drucken](#4-gehäuse-drucken)
5. [Verdrahtung](#5-verdrahtung)
6. [Firmware flashen und einrichten](#6-firmware-flashen-und-einrichten)
   * [Webinterface](#webinterface-httpseltsamer-weckerlocal)
   * [Firmware-Update übers WLAN](#firmware-update-übers-wlan)
7. [Zusammenbau](#7-zusammenbau)
8. [Inbetriebnahme und Fehlersuche](#8-inbetriebnahme-und-fehlersuche)
9. [So funktioniert die Firmware](#9-so-funktioniert-die-firmware)
10. [So funktioniert das Gehäuse](#10-so-funktioniert-das-gehäuse)
11. [Anpassen und erweitern](#11-anpassen-und-erweitern)

---

## 1. Überblick

```
 USB-C 5 V ──► ESP32-C3 SuperMini ──SPI──► Rund-Display GC9B72 (360×360)
                    │   ▲
                    │   └── WLAN: Uhrzeit per NTP, Einrichtung per Hotspot,
                    │             Webinterface http://seltsamer-wecker.local
                    └──I2S──► MAX98357A ──► Lautsprecher 28 mm   (optional)
                    └──PWM──► Piezo-Summer                      (optional, alternativ)
```

* Der **ESP32‑C3** holt die Uhrzeit aus dem Internet, berechnet die Animationen und zeichnet das Zifferblatt.
* Das **Display** zeigt Zifferblatt, Zeiger, Augen, Mund und Zahnräder.
* Zur Weckzeit **schreit** der Wecker. Mit Lautsprecher oder Summer ist das auch zu hören, ohne Ton nur zu sehen.
* Als **Timer** und **Pomodoro-Uhr** (z.B. 25/5, 40/10, 50/10 oder frei) zeigt er die Restzeit als farbigen Ring
  und meldet sich am Ende mit Schrei, einem sanften Gong oder still.
* Alles Einstellbare (Zeitzone, Weckzeiten, Schlafenszeit, Helligkeit, Ton, Drehung, ...) erledigst du im
  **Webinterface** im Browser, ebenso Test-Schrei und Firmware-Updates.
* Strom kommt über ein normales USB‑C-Netzteil (5 V, mind. 1 A). Das Kabel läuft unsichtbar hinten aus dem Gehäuse,
  vorne rechts steckt eine Eurostecker-Attrappe wie auf dem Cover.

---

## 2. Stückliste

| Anzahl | Teil | Hinweis | Beispiel-Link |
|---|---|---|---|
| 1 | Rund-Display 2,1", **GC9B72**, 360×360, SPI | nur 3,3 V | [Amazon B0HJG1BHL5](https://www.amazon.de/dp/B0HJG1BHL5) |
| 1 | **ESP32‑C3 SuperMini** | ohne eingelötete Stiftleisten | [Amazon B0H3ZY3KC3](https://www.amazon.de/dp/B0H3ZY3KC3) |
| 4 | Schaumstoff- oder Moosgummipads, ca. 5×5 mm, 1–2 mm dick | drücken das Display an | |
| ~12 | dünne Litzen, 0,14 mm², je ca. 8 cm | möglichst verschiedene Farben | |
| 1 | USB‑C-Kabel + Netzteil 5 V / 1 A | | |
| ~60 g | Filament PLA oder PETG, schwarz | | |
| **optional, Ton A** | | | |
| 1 | I2S-Verstärker **MAX98357A** | Platine ca. 19,3 × 17,8 mm | [AZDelivery (3 Stk.)](https://www.amazon.de/AZDelivery-I2S-Class-Amplifier-Breakout/dp/B09PL8XKPX) |
| 1 | Lautsprecher **Ø 28 mm**, 8 Ω, 0,5–2 W | max. 15 mm tief | [28 mm, 8 Ω, 1 W (2 Stk.)](https://www.amazon.de/Lautsprecher-Stereo-ausgestattet-Premium-Durchmesser/dp/B07Y66J2CF) |
| **optional, Ton B** | | | |
| 1 | **passiver** Piezo-Summer Ø 12 mm | „passiv“, nicht „aktiv“ | |

Ton A und Ton B schließen sich aus. Ohne beides funktioniert der Wecker genauso, nur stumm.

---

## 3. Werkzeug und Software

* Lötkolben (feine Spitze), Lötzinn, Seitenschneider, Abisolierzange
* 3D‑Drucker (Bauraum mind. 95 × 95 mm)
* PC mit **VS Code + PlatformIO-Erweiterung** (oder `pip install platformio`)
* Optional: **Python 3** für Zifferblatt-Generator und STL-Werkzeug (`pip install -r requirements.txt`)
* Optional: **Autodesk Fusion**, um das Gehäuse zu ändern

---

## 4. Gehäuse drucken

Jedes Teil liegt einzeln in [`cad/druckteile/`](../cad/druckteile/), als **3MF** (empfohlen) und als **STL**,
schon richtig auf dem Druckbett. Einfach die Datei in den Slicer ziehen und **ohne Stützen** drucken. Die
[Druckliste](../cad/druckteile/README.md) dort zeigt jedes Teil mit Vorschaubild.

| Datei | Lage auf dem Bett | Dauer ca. |
|---|---|---|
| `1_frontring.3mf` / `.stl` | Front (Sichtseite) unten | 2 h |
| `2_gehaeuse_mit_sockel.3mf` / `.stl` | Rückwand unten | 5 h |
| `3_stecker_attrappe.3mf` / `.stl` | stehend, Zapfen unten | 20 min |
| `4_weckerknopf.3mf` / `.stl` | stehend, Zapfen unten | 10 min |

**Empfohlene Einstellungen:** 0,2 mm Schichthöhe, 3 Wände, 15–20 % Infill, Düse 0,4 mm, Brim nur bei den beiden
kleinen Teilen. PETG federt bei den Schnapplaschen gutmütiger, PLA geht aber auch.

**Toleranzen** (falls dein Drucker eng oder weit druckt):

| Stelle | Spiel |
|---|---|
| Kragen Frontring ↔ Gehäusewand | 0,15 mm |
| Rastnase in Nut | 0,25 mm Überdeckung |
| Display-Glas in Tasche | 0,35 mm |
| Zapfen Stecker/Knopf | 0,1 mm (stramm, ggf. leicht schleifen) |

Wer unsicher ist, druckt zuerst nur den Frontring und testet, ob das Display passt.

---

## 5. Verdrahtung

![Verdrahtung](verdrahtung.svg)

**Display → ESP32‑C3**

| Display | ESP32‑C3 | Funktion |
|---|---|---|
| VCC | **3V3** | Versorgung (niemals 5 V) |
| GND | GND | Masse |
| SCL | GPIO 4 | SPI-Takt |
| SDA | GPIO 6 | SPI-Daten |
| RST | GPIO 3 | Reset |
| DC | GPIO 5 | Daten/Befehl |
| CS | GPIO 7 | Chip-Select |
| BL | GPIO 1 | Hintergrundlicht (PWM, Nachtmodus) |
| SDO, TE | frei | |

**Ton A: MAX98357A + Lautsprecher** (`SOUND_MODE 2`)

| MAX98357A | ESP32‑C3 |
|---|---|
| VIN | **5V** |
| GND | GND |
| BCLK | GPIO 20 |
| LRC | GPIO 21 |
| DIN | GPIO 10 |
| SD, GAIN | frei lassen |
| Schraubklemme + / − | Lautsprecher + / − |

**Ton B: passiver Piezo** (`SOUND_MODE 1`): Plus an GPIO 10, Minus an GND.

**Löt-Tipps**

* Pins auf der ESP-Platine nach der Beschriftung suchen, die Reihenfolge ist je nach Hersteller etwas anders.
* Am ESP **keine Stiftleisten** einlöten: Er steht hochkant im Halter, die Litzen kommen direkt auf die Pads.
* Am Display ist die Stiftleiste meist schon dran. Du kannst Dupont-Buchsen aufstecken (passt ins Gehäuse) oder Litzen
  direkt anlöten.
* GND brauchst du mehrfach: Litzen am ESP-GND zusammenlöten oder einen kleinen Sternpunkt bauen.
* Litzen etwa 8 cm lang lassen, damit sich das Gehäuse beim Zusammenstecken noch öffnen lässt.

---

## 6. Firmware flashen und einrichten

> **Windows:** Das Projekt in einen kurzen Pfad legen, z. B. `C:\Projekte\schreiender-wecker`. In sehr tief
> verschachtelten Ordnern scheitert PlatformIO beim Herunterladen der Bibliotheken an der 260-Zeichen-Grenze.

1. Ordner [`firmware/`](../firmware/) in VS Code öffnen (PlatformIO erkennt das Projekt automatisch).
2. [`include/config.h`](../firmware/include/config.h) musst du nur anpassen, wenn du anders verdrahtest. Alle
   anderen Einstellungen macht man später im Webinterface.
3. ESP per USB‑C anschließen und **Upload** klicken, oder im Terminal:

   ```bash
   pio run -t upload
   ```

4. Startet der Upload nicht: **BOOT** gedrückt halten, **RESET** kurz drücken, BOOT loslassen, erneut hochladen.
   Der erste Upload muss per USB erfolgen (er legt die Partitionen für spätere Updates übers WLAN an). Danach geht
   es auch ohne Kabel, siehe [Firmware-Update übers WLAN](#firmware-update-übers-wlan).
5. Ausgaben ansehen:

   ```bash
   pio device monitor
   ```

**Beim ersten Start**

1. Auf dem Display steht das Zifferblatt, die Zeiger zeigen auf 12, die Augen suchen hin und her: Es gibt noch kein WLAN.
2. Mit dem Handy zum WLAN-Hotspot **„Seltsamer-Wecker“** verbinden. Die Einrichtungsseite geht von selbst auf
   (sonst im Browser `192.168.4.1` öffnen).
3. „Configure WiFi“ wählen, Heim-WLAN und Passwort eingeben, speichern.
4. Nach wenigen Sekunden springen die Zeiger auf die richtige Uhrzeit. Die WLAN-Daten bleiben gespeichert.

5. Danach ist der Wecker im WLAN unter **http://seltsamer-wecker.local** erreichbar (siehe nächster Abschnitt).

### Webinterface (http://seltsamer-wecker.local)

Sobald der Wecker im WLAN ist, öffnest du auf Handy, Tablet oder PC im selben Netz im Browser
**http://seltsamer-wecker.local**. Manche Android-Geräte können keine `.local`-Adressen auflösen. Dann die
IP-Adresse aus dem Router oder aus der seriellen Ausgabe (`pio device monitor`) verwenden.

![Webinterface](webinterface.png)

**Übersicht**

* Uhrzeit, Datum und Status des Weckers (Uhrzeit synchron, Schlafenszeit, schreit gerade, Tonausgabe)
* nächster geplanter Weckruf
* **„Jetzt schreien lassen“** für eine wählbare Dauer, **„Stopp“** beendet jeden Schrei sofort
* ohne Internet: „Uhrzeit von diesem Gerät übernehmen“ stellt die Uhr nach Handy oder PC
* Geräteinfos: IP-Adresse, WLAN und Signalstärke, Laufzeit, freier Speicher, Firmware-Version
* **Lautstärke**-Regler direkt beim Test-Schrei: wirkt sofort, auch mitten im Schrei, und wird beim Loslassen
  gespeichert
* läuft ein Timer oder Pomodoro, zeigt ein farbiges Feld oben Phase und Restzeit (Klick öffnet den Reiter „Timer“)

**Timer**

![Webinterface: Übersicht und Timer](webinterface_timer.png)

| Bereich | Bedeutung | Werkseinstellung |
|---|---|---|
| Timer | Dauer in Minuten und Sekunden (bis 12 h) oder Schnellwahl 1–60 min, Signal am Ende | 10 min, Schrei |
| Pomodoro | Verhältnis 25/5, 40/10, 50/10, 90/20 oder frei: Arbeitsphase 1–180 min, Pause 1–120 min | 25/5 |
| Runden | Anzahl Arbeitsphasen (nach der letzten keine Pause mehr), 0 = endlos | 4 |
| Signal je Übergang | Arbeitsphase vorbei, Pause vorbei, alle Runden geschafft: je **Schrei**, **sanfter Ton** oder **still** | Schrei, sanfter Ton, Schrei |
| Schreidauer | Länge des Schreis bei Timer und Pomodoro | 5 s |
| Laufend | Countdown, Fortschrittsbalken, **Pause/Weiter**, **Phase überspringen** (ohne Signal), **Beenden** | |

Alles auf diesem Reiter wird sofort gespeichert, ohne „Speichern“. „Sanften Ton anhören“ und „Schrei anhören“
spielen die Signale zum Ausprobieren ab. Geänderte Zeiten gelten ab der nächsten Phase. Timer und Pomodoro laufen
mit der internen Zeitbasis, also auch ohne WLAN, ohne Uhrzeit und in der Schlafenszeit. Ein laufender Timer übersteht
keinen Neustart.

Auf dem Display erscheint innen am Minutenkranz ein **Fortschrittsring**. Er zeigt die Restzeit der Phase und wird im
Uhrzeigersinn kürzer, bis er bei 12 Uhr verschwindet. Rot = Arbeitsphase, grün = Pause, bernstein = Timer, blass =
pausiert. Beim sanften Ton schaut der Wecker dich an und macht staunend „Oh“; bei „still“ blinzelt er nur.

![Fortschrittsring](timer_ring.png)


**Einstellungen, Grundstufe** (immer sichtbar)

| Einstellung | Bedeutung | Werkseinstellung |
|---|---|---|
| Zeitzone | Auswahl aus gängigen Zonen, „Zeitzone dieses Geräts übernehmen“ oder eigener POSIX-Wert | Deutschland |
| Weckzeiten | bis zu 8 Zeiten, je mit Wochentagen und Schreidauer | 07:00 Mo–Fr, 30 s |
| Stundenschrei | kurzer Schrei zur vollen Stunde, nicht in der Schlafenszeit | an, 3 s |
| Schlafenszeit | von/bis (auch über Mitternacht): gedimmt, Augen fast zu | 22:00–07:00 |
| Helligkeit tagsüber / nachts | 0–255 | 255 / 40 |
| Sekundenzeiger | roter Sekundenzeiger ein/aus | aus |
| Schrei-Klang | Original-Aufnahme oder synthetischer Schrei (nur mit Lautsprecher, nur sichtbar, wenn die Aufnahme in der Firmware steckt) | Original |
| Lautstärke | 0–100 %, Kurve nach Gehör, für Lautsprecher und Piezo. Regler in der Übersicht (beim Test-Schrei) und hier; wirkt sofort, auch mitten im Schrei, und wird beim Loslassen gespeichert, ohne „Speichern“. 0 % = stumm | 75 % |

**Einstellungen, erweitert** (Häkchen „Erweiterte Einstellungen anzeigen“)

| Einstellung | Bedeutung | Werkseinstellung |
|---|---|---|
| Bild drehen | 0°, 90°, 180°, 270°, falls die „12“ nicht oben ist | 0° |
| Bilder pro Sekunde | Obergrenze der Animation | 30 |
| Display-Takt (SPI) | bei Bildfehlern auf 20 MHz senken (wirkt nach Neustart) | 40 MHz |
| Tonausgabe | kein Ton, Piezo oder Lautsprecher über MAX98357A (wirkt nach Neustart) | kein Ton |
| Gerätename | ergibt die Adresse `http://<name>.local` (wirkt nach Neustart) | seltsamer-wecker |
| Zeitserver 1/2 | NTP-Server | pool.ntp.org, time.cloudflare.com |
| Passwort | schützt Webinterface und Updates, Benutzername `admin` | keins |
| System | Neu starten, WLAN vergessen (öffnet wieder den Hotspot), Werkseinstellungen | |

Gespeichert wird im Flash des ESP (NVS). Einstellungen und WLAN überstehen Stromausfall und Firmware-Updates.
Änderungen gelten sofort. Nur die mit „wirkt nach Neustart“ markierten fragen nach dem Speichern, ob neu gestartet
werden soll.

Der Reiter **„Anleitung“** im Webinterface erklärt alle Punkte noch einmal direkt am Gerät.

### Firmware-Update übers WLAN

Variante A, im Browser:

1. Firmware bauen: im Ordner `firmware/` `pio run` (oder in VS Code auf „Build“).
2. Im Webinterface den Reiter **Update** öffnen und
   `firmware/.pio/build/esp32c3_supermini/firmware.bin` auswählen.
3. **Hochladen**: Das Display zeigt einen Fortschrittsbalken, danach startet der Wecker neu.

Variante B, direkt aus PlatformIO:

```bash
pio run -e ota -t upload
```

Ist ein Passwort gesetzt, in `platformio.ini` bei `[env:ota]` die Zeile `upload_flags = --auth=<passwort>` ergänzen.

Schlägt ein Update fehl (z. B. Verbindungsabbruch), läuft einfach die alte Firmware weiter. Der ESP32 schreibt
neue Firmware immer in den zweiten Speicherbereich und schaltet erst um, wenn sie vollständig und gültig ist.

---

## 7. Zusammenbau

![Gehäuse innen](gehaeuse_innen.png)

1. **Probelauf vor dem Einbau:** Alles verlöten, flashen und am Tisch testen. Erst wenn Bild, Uhrzeit und ggf. Ton
   funktionieren, wird eingebaut.
2. **ESP einsetzen:** Der ESP steht hochkant rechts im Gehäuse, die USB‑C-Buchse zeigt zur Rückwand, die
   Bauteilseite nach außen zur Gehäusewand. Platine so halten, die Buchse in den rechten, breiten Teil des Schlitzes
   in der Rückwand setzen und den ESP dann **seitlich zur Gehäusemitte schieben**: Die Buchse gleitet im Schlitz mit,
   das obere Platinenende rutscht unter die kleine Anschlag-Lippe, und die zwei federnden Arme rasten mit einem
   leisen Klick über der Platine ein. Jetzt liegt die Platine auf der Auflage und kann weder kippen noch beim
   Einstecken des Kabels nach vorn rutschen.
3. **Optional Ton:** Den Lautsprecher mit der Membran zur Rückwand in den großen Ring drücken bzw. den Piezo in den
   kleinen Ring. Den MAX98357A mit der Bauteilseite nach oben in den Rahmen drücken.
4. **Schaumpads** auf die vier Andruckstifte kleben.
5. **Display einlegen:** Den Frontring mit der Vorderseite nach unten auf ein weiches Tuch legen. Das Display mit dem
   Glas nach unten in die Tasche legen, die Steckerlasche zeigt zur Lücke im Führungsrand, also nach unten (6 Uhr).
6. **Schließen:** Kabel ordnen. Frontring so ansetzen, dass die kleine Feder am Kragen bei 12 Uhr in die Nut oben im
   Gehäuse greift. Rundum gleichmäßig eindrücken, bis alle vier Laschen hörbar einrasten.
7. **Deko:** Die Stecker-Attrappe rechts in die quadratische Aufnahme im Sockel stecken, den Knopf oben links (10 Uhr)
   in seine Aufnahme. Sitzen sie zu locker, hilft ein Tropfen Sekundenkleber.
8. **Strom:** USB‑C-Kabel hinten einstecken. Fertig.

**Öffnen:** Mit einem flachen Kunststoffhebel zwischen Frontring und Gehäuse an einer Lasche (bei 1:30, 4:30, 7:30
oder 10:30) ansetzen und den Ring vorsichtig heraushebeln. Die Nasen sind schräg und geben nach.

---

## 8. Inbetriebnahme und Fehlersuche

| Problem | Ursache / Lösung |
|---|---|
| Display bleibt schwarz | BL-Leitung (GPIO 1) prüfen. Zum Test BL direkt an 3V3 legen. VCC muss 3V3 sein. |
| Display weiß oder Rauschen | SCL/SDA vertauscht, oder Takt zu hoch: Webinterface → erweitert → Display-Takt 20 MHz. |
| Bild gedreht | Webinterface → erweitert → Bild drehen. |
| Farben falsch (rot ↔ blau) | im Treiber `GC9B72_MADCTL_RGB` gegen `GC9B72_MADCTL_BGR` tauschen ([Arduino_GC9B72.cpp](../firmware/lib/Arduino_GC9B72/src/Arduino_GC9B72.cpp)). |
| Zeiger bleiben auf 12 | kein WLAN: Hotspot „Seltsamer-Wecker“ einrichten (Abschnitt 6). Bei schwachem Empfang den Wecker näher an den Router stellen. |
| Uhrzeit um 1 h falsch | Zeitzone im Webinterface prüfen. |
| Kein Ton | 1. Werkseinstellung ist „kein Ton“: Webinterface → Einstellungen → Erweitert → Tonausgabe wählen, speichern und **neu starten**. Zeigt die Übersicht „Ton: Neustart nötig“, fehlt der Neustart noch. 2. Zeigt sie „Ton-Fehler“, startet der I2S-Treiber nicht (serielle Ausgabe mit `pio device monitor` ansehen). 3. Verdrahtung MAX98357A: VIN an **5V**, GND, BCLK an GPIO 20, LRC an GPIO 21, DIN an GPIO 10, SD und GAIN frei, Lautsprecher fest in der Schraubklemme. BCLK und LRC vertauscht ergibt Stille. 4. Test: Lautstärke 100 %, „Jetzt schreien lassen“. Firmware älter als 1.4.1? Aktualisieren: Sie gibt den Ton jetzt auf beiden Kanälen aus, ältere Versionen blieben mit manchen Verstärker-Platinen stumm. |
| Ton nur, wenn man die Verstärker-Platine berührt (z. B. mit der Messspitze an GND), oder Ton setzt immer wieder aus | Die Masse-Verbindung des MAX98357A ist schlecht: GND-Pin nachlöten, die Litze direkt vom GND-Pin des Verstärkers zum GND-Pin des ESP32‑C3 führen und prüfen, ob sie fest sitzt. Das Multimeter zeigt trotzdem 5 V, weil es fast keinen Strom zieht. Gegenprobe: Kommt der Ton auch, wenn man nur mit einem Zahnstocher auf die GND-Lötstelle drückt, ist es eine kalte Lötstelle. Nur bei Firmware bis 1.4.1: Ton stockt auch bei guter Verdrahtung, weil der Puffer zu klein war; auf 1.4.2 aktualisieren. |
| Ton verzerrt oder zu laut | Lautstärke im Webinterface verringern (Übersicht → Schrei testen). |
| Timer nach Stromausfall weg | Gewollt: laufende Timer werden nicht gespeichert, nur ihre Einstellungen. Einfach neu starten. |
| `seltsamer-wecker.local` nicht erreichbar | Gleiches WLAN? Android: IP-Adresse statt `.local` nehmen. Gerätename geändert? Dann `http://<neuer-name>.local`. |
| Passwort vergessen | Per USB neu flashen und dabei den Speicher löschen: `pio run -t erase` und danach `pio run -t upload` (WLAN muss neu eingerichtet werden). |
| Update im Browser schlägt fehl | Richtige Datei (`firmware.bin`, nicht `bootloader.bin`)? Wurde einmal per USB mit der aktuellen `platformio.ini` geflasht (Partitionen)? |
| Upload schlägt fehl | BOOT halten + RESET tippen, anderes USB-Kabel probieren (manche Kabel können nur laden). |
| PlatformIO: „Could not install package“ / „Dateiname zu lang“ | Projekt in einen kürzeren Pfad verschieben (Windows-Grenze 260 Zeichen). |
| Frontring rastet nicht ein | Kodierfeder bei 12 Uhr ausrichten. Kabel dürfen nicht unter dem Kragen eingeklemmt sein. |
| Display wackelt | dickere Schaumpads verwenden. |
| Animation ruckelt | Firmware 1.4.3 oder neuer aufspielen (zeichnet die Zeiger deutlich sparsamer neu). In der Übersicht unter „Gerät“ zeigt „Bildrate“ die echten fps und die längste Pause; 30 fps und unter 50 ms sind normal. Hilft weiter: Sekundenzeiger aus, oder Display-Takt 80 MHz (bei Bildfehlern zurück auf 40 MHz). |

**Schnelltest des Schreis:** Im Webinterface in der Übersicht auf „Jetzt schreien lassen“ klicken. Wie er klingen
soll, zeigt vorab auch der [Simulator](simulator.html) im Browser.

---

## 9. So funktioniert die Firmware

**Dateien**

| Datei | Aufgabe |
|---|---|
| [`src/main.cpp`](../firmware/src/main.cpp) | Ablauf: WLAN, Uhrzeit, Weckzeiten, Animationslogik, Szene zeichnen |
| [`src/settings.cpp`](../firmware/src/settings.cpp) | Laufzeit-Einstellungen: Werkswerte, Laden/Speichern im NVS, JSON |
| [`src/web.cpp`](../firmware/src/web.cpp) | Webserver, mDNS (`.local`), REST-API, Firmware-Upload, ArduinoOTA |
| [`web/index.html`](../firmware/web/index.html) | die Webseite selbst (HTML/CSS/JS in einer Datei) |
| [`scripts/embed_web.py`](../firmware/scripts/embed_web.py) | packt die Webseite beim Build gzip-komprimiert in `include/webpage.h` |
| [`web/mock_server.py`](../firmware/web/mock_server.py) | Test-Server: Webinterface ohne Hardware ausprobieren |
| [`src/render.cpp`](../firmware/src/render.cpp) | kleiner Software-Rasterizer mit Kantenglättung |
| [`src/timer.cpp`](../firmware/src/timer.cpp) | Timer und Pomodoro: Phasen, Pause, Signale am Phasenende |
| [`src/sound.cpp`](../firmware/src/sound.cpp) | Ton: Piezo per PWM oder per I2S Original-Schrei, synthetischer Schrei und sanfter Gong |
| [`include/config.h`](../firmware/include/config.h) | Verdrahtung und Werkseinstellungen |
| [`include/dial_bg.h`](../firmware/include/dial_bg.h) | Zifferblatt-Bild (generiert, 360×360 RGB565) |
| [`include/dial_layout.h`](../firmware/include/dial_layout.h) | Positionen von Augen, Mund, Zahnrädern (generiert) |
| [`lib/Arduino_GC9B72/`](../firmware/lib/Arduino_GC9B72/) | Display-Treiber (MIT-Lizenz, MaliosDark) |

**Bildaufbau.** Ein volles Bild hat 360 × 360 Pixel × 2 Byte = 260 KB. Das passt nicht neben WLAN in den RAM des
ESP32‑C3. Deshalb:

1. Das unbewegliche Zifferblatt liegt fertig gerendert im **Flash** (`dial_bg.h`).
2. Pro Frame (bis 30 fps) werden nur die **Bereiche neu berechnet, die sich bewegen**: die beiden Augen, der Mund,
   die vier Zahnräder und jeder Zeiger, der sich bewegt hat. Bei den Zeigern nicht das Rechteck um den Zeiger,
   sondern pro Streifen nur das schmale Stück entlang der alten und der neuen Lage (`renderHands()`). Ein schräger
   Sekundenzeiger kostet so rund 6.000 statt 32.000 Pixel pro Sekunde. Bis 1.4.2 war es ein Rechteck um alle drei
   Zeiger, je nach Uhrzeit fast das halbe Zifferblatt, was einmal pro Sekunde sichtbar ruckelte. Beim Timer-Ring
   nur das kleine Stück, um das er gerade kürzer geworden ist (etwa 1 Pixel Umfang pro Schritt).
   `/api/status` meldet mit `fps` und `frameMaxMs` die tatsächliche Bildrate und die längste Pause zwischen zwei
   Bildern der letzten 5 s (Webinterface: Übersicht → Gerät).
3. Jeder Bereich wird in **Streifen zu 24 Zeilen** (17 KB Puffer) zerlegt: Hintergrund aus dem Flash kopieren,
   alle beweglichen Teile darüberzeichnen, Streifen per SPI ans Display schicken. Weil immer die ganze Szene in den
   Streifen gezeichnet wird, liegen Zeiger korrekt über Augen und Mund.

**Rasterizer.** Der ESP32‑C3 hat keine Gleitkomma-Einheit. Der Renderer rechnet pro Pixel nur mit Ganzzahlen
(Festkomma 1/16 Pixel). Kreise, „Kapseln“ (Zeiger) und konvexe Polygone (Zähne, Zahnradzähne) bekommen über den
Abstand zur Kante eine weiche Kante (Anti-Aliasing). Für die Zahnräder setzt `drawGear()` Zähne, Kontur und Speichenlöcher
aus diesen Grundformen zusammen. Der Timer-Ring (`fillRingArc()`) prüft den Winkel ohne Trigonometrie über
Kreuzprodukte und rechnet pro Bildzeile nur die zwei Abschnitte, die den Ring schneiden.

**Animationen** (in `updateAnim()`):

* **Augen:** Alle 0,9–3,8 s ein neues zufälliges Blickziel, die Pupillen gleiten weich dorthin. Etwa jedes dritte Mal
  schaut er geradeaus. Blinzeln alle 2,5–7 s, gelegentlich doppelt.
* **Mund:** Zwei überlagerte Sinuswellen ergeben ein unregelmäßiges „Brabbeln“. Die Zähne werden mit der Öffnung länger.
* **Zahnräder:** Paare greifen ineinander. Die Drehzahl ist so gewählt, dass die Umfangsgeschwindigkeit gleich ist
  (kleines Rad dreht schneller, gegenläufig).
* **Schrei:** Mund weit auf, Gesicht wackelt zufällig, Pupillen werden klein, Zahnräder rasen.
* **Sanfter Ton:** Blick geradeaus zum Betrachter, Mund halb offen („Oh“), Zahnräder etwas schneller, ca. 3 s.
* **Nacht:** Helligkeit herunter, Augen fast geschlossen, Mund kaum offen, Zahnräder langsam. Ein Schrei weckt ihn
  trotzdem auf.
* **Ohne Uhrzeit:** Die Augen pendeln suchend links und rechts.

**Uhrzeit.** WiFiManager öffnet beim ersten Start den Hotspot und läuft nicht-blockierend, die Animation geht also
weiter. Danach holt `configTzTime()` die Zeit per NTP und stellt automatisch auf Sommerzeit um. Gelesen wird die
Uhr mit `time()` und `localtime_r()`. Die bequemere Arduino-Funktion `getLocalTime(&t, 0)` meldet sporadisch „keine
Zeit“, wenn `millis()` genau während ihres Aufrufs weiterzählt, und ließ die Zeiger kurz auf 12 springen. Hat der
Wecker einmal eine gültige Zeit, läuft die interne Uhr weiter, auch wenn das WLAN später ausfällt.

**Weckzeiten.** Einmal pro Minutenwechsel prüft `checkAlarms()` alle Weckzeiten (Uhrzeit + Wochentag) und den
Stundenschrei. Direkt nach dem Start wird bewusst nichts nachträglich ausgelöst.

**Timer und Pomodoro.** `timer.cpp` rechnet mit `millis()` (Ende der Phase als Zeitpunkt, beim Pausieren die
Restzeit). Ist eine Phase vorbei, ruft es `appSignal()` mit dem eingestellten Signal auf und startet die nächste
Phase: Arbeit → Pause → Arbeit … Nach der letzten Arbeitsphase (Runden ≠ 0) ist Schluss. Die Phasenlängen werden
erst beim Phasenwechsel aus den Einstellungen gelesen. `main.cpp` macht aus dem Zustand den Fortschrittsring.

**Webinterface.** Startet, sobald das WLAN verbunden und das Einrichtungsportal geschlossen ist. `web.cpp` meldet
den Wecker per mDNS als `<gerätename>.local` an und liefert die gzip-komprimierte Seite aus (ca. 10 KB). Die Seite
spricht über eine kleine JSON-API mit dem Wecker:

| Methode | Pfad | Zweck |
|---|---|---|
| GET | `/api/status` | Uhrzeit, Status, nächster Weckruf, Geräteinfos, Timer (`timer`: mode, phase, paused, remaining, total, round, rounds) |
| GET / POST | `/api/config` | Einstellungen lesen / ändern (nur geänderte Felder nötig) |
| POST | `/api/volume` `{"volume":60,"save":true}` | Lautstärke sofort setzen; `save` speichert sie zusätzlich dauerhaft |
| POST | `/api/scream` `{"seconds":5}` | Schrei auslösen |
| POST | `/api/stop` | Schrei beenden |
| POST | `/api/timer` `{"action":"timer","seconds":600}` | Timer starten; weitere Aktionen: `pomodoro`, `pause`, `resume`, `skip`, `stop` |
| POST | `/api/chime` | sanften Ton abspielen |
| POST | `/api/time` `{"epoch":…}` | Uhrzeit manuell setzen |
| POST | `/api/restart`, `/api/factory`, `/api/wifireset` | Neustart, Werkseinstellungen, WLAN vergessen |
| POST | `/update` (multipart) | Firmware-Upload |

Ist ein Passwort gesetzt, verlangen alle Pfade HTTP-Basic-Auth (Benutzer `admin`). Weil der Webserver in der
Hauptschleife läuft, gibt es keine Nebenläufigkeit zwischen Web-Anfragen und Animation.

**Ton.** Im I2S-Modus spielt `sound.cpp` mit 22,05 kHz entweder die Original-Aufnahme oder einen live
berechneten Schrei. Ausgegeben wird Stereo mit demselben Signal links und rechts (16 Bit, 32 Bit-Takte pro Frame).
So spielt der MAX98357A unabhängig davon, ob er per SD-Pin auf links, rechts oder (L+R)/2 eingestellt ist. Mono
(„nur links“) blieb auf dem ESP32‑C3 je nach Platine stumm. `/api/status` meldet mit `soundActive` die gerade
laufende Tonausgabe (eine Änderung wirkt erst nach Neustart) und mit `soundOk`, ob der I2S-Treiber gestartet ist.
Den DMA-Puffer (8 × 256 Frames, rund 93 ms) füllt ein eigener FreeRTOS-Task mit Priorität 5, also vor der Animation
in `loop()`. Er schreibt blockierend und läuft damit unabhängig davon, wie lange ein Bild zum Zeichnen braucht. Bis
1.4.1 wurde nur einmal pro Bild nachgefüllt (alle 33 ms bei 30 fps) bei nur 35 ms Puffer, was hörbare Aussetzer gab.

*Original-Aufnahme:* Sie liegt als μ-Law-kodierte Daten (8 Bit, ca. 200 KB) in
[`include/scream_sample.h`](../firmware/include/scream_sample.h). Bei jedem Schrei läuft sie einmal von vorn mit
dem Aufbau. Danach wiederholt sich der kreischende Teil (`SCREAM_LOOP_START` bis Ende) nahtlos, weil das Ende der
Aufnahme schon beim Erzeugen in den Bereich vor dem Schleifenstart übergeblendet wurde. Endet der Schrei, blendet
der Ton in 120 ms aus. Fehlt die Datei beim Bauen, erkennt die Firmware das per `__has_include` und baut nur den
synthetischen Schrei ein.

*Synthetischer Schrei:* Er wird live berechnet: zwei leicht gegeneinander verstimmte
Stimmen (Sägezahn und Rechteck), deren Tonhöhe zwischen ca. 550 und 1400 Hz heult, mit schnellem Vibrato, etwas
Rauschen und einer kurzen „Atempause“ alle 0,9 s. Eine Hüllkurve blendet ein und aus. Die Daten gehen ohne Warten in den
DMA-Puffer, damit die Animation nicht ruckelt.

*Sanfter Ton (Gong):* drei weiche Glockentöne C5, E5 und G5 im Abstand von 0,28 s. Jeder hat 5 ms Anschlag, einen
Grundton und eine leise Oktave, die schneller abklingt (Zeitkonstanten 0,45 s und 0,16 s). Gesamtlänge ca. 2,8 s,
Spitze bei 75 % Lautstärke ca. −9 dBFS, also deutlich leiser als der Schrei. Berechnet wird er nur mit Ganzzahlen
(Sinustabelle mit Interpolation, Hüllkurven in Q30). Ein Schrei hat immer Vorrang. Mit Piezo sind es drei kurze,
leise Töne (C6, E6, G6) mit kleinem Tastverhältnis.

*Lautstärke:* Regler 0–100 % mit Kurve nach Gehör (Verstärkung = Regler², 50 % ≈ −12 dB). Beim Lautsprecher
gleitet eine Änderung in ca. 20 ms auf den neuen Wert (kein Knacken). Beim Piezo steuert das PWM-Tastverhältnis die
Lautstärke: Die Grundwelle eines Rechtecks hat die Amplitude ~ sin(π·D), 50 % ist am lautesten.

---

## 10. So funktioniert das Gehäuse

Das Modell liegt als Fusion-Datei [`cad/seltsamer_wecker.f3d`](../cad/seltsamer_wecker.f3d) (mit Zeitleiste, also
änderbar) und als neutrale [`STEP`-Datei](../cad/seltsamer_wecker.step) vor.

| Komponente in Fusion | Aufgabe |
|---|---|
| **Frontring** | Sichtfenster mit 45°-Fase, Tasche für das Glas, Führungsrand für die runde Platine und die Steckerlasche, Kragen mit 4 Schnapplaschen und Kodierfeder |
| **Gehaeuse** | runder Körper mit Rückwand und durchgehendem Sockel, umlaufende Schnapp-Nut, Kodier-Nut, Halter für ESP, MAX98357A, Lautsprecher und Summer, 4 Andruckstifte, USB-C-Schlitz, Aufnahmen für die Deko |
| **Stecker-Attrappe** | Kabelstück und Eurostecker wie auf dem Cover |
| **Weckerknopf** | kleiner Knopf bei 10 Uhr |
| **Pruefkoerper (nicht drucken)** | Platzhalter für Display, Stiftleiste mit Dupont, ESP, MAX98357A, Lautsprecher, Summer für die Kollisionsprüfung |

**Wichtige Maße (mm)**

| Maß | Wert |
|---|---|
| Außendurchmesser / Tiefe | 90 / 34 |
| Sockel (B × H) | 81 × 23,5 |
| Sichtfenster | Ø 53,4 (aktive Fläche Ø 52,9) |
| Display-Platine / Glas | Ø 59,24 / Ø 55,92, Lasche 23,88 × 37,85 ab Mitte |
| Schnapplaschen | 4 Stück bei 45°, 135°, 225°, 315°, 9 mm breit, 11 mm lang, Nase 0,4 mm |
| ESP-Halter | Platine hochkant, Unterseite bei x = 24, Mitte y = −12 |

**Konstruktionsideen**

* **Schraubenlos:** Die Laschen biegen sich beim Aufstecken um ca. 0,4 mm, die Dehnung bleibt unter 1 %. Damit halten
  sie auch nach vielen Öffnungen.
* **Druckbar ohne Stützen:** Alle Überhänge sind 45° oder kleiner als 1,5 mm. Die Fase am Fenster, die Flanken von Nut
  und Nasen und der Übergang Kabel → Stecker (Loft) sind darauf ausgelegt.
* **Kabel unsichtbar:** Die USB‑C-Buchse des ESP sitzt direkt in der Rückwand. Eine Mulde außen nimmt die
  Steckerumspritzung auf.
* **Alles hat seinen Platz:** Jedes Bauteil wird formschlüssig oder per Presspassung gehalten, nichts liegt lose. Die
  Kollisionsprüfung in Fusion ist ohne Befund, bis auf die gewollten Quetschrippen.

---

## 11. Anpassen und erweitern

**Zifferblatt ändern** ([`tools/make_dial.py`](../tools/make_dial.py)):

```bash
python tools/make_dial.py
```

Das Skript erzeugt `dial_bg.h`, `dial_layout.h`, die Vorschaubilder und aktualisiert den Simulator. Danach die
Firmware neu flashen. Positionen von Augen, Mund und Zahnrädern stehen oben im Skript (`EYE_L`, `MOUTH_*`, `GEARS`).
Neue animierte Zahnräder dort eintragen, die Firmware übernimmt sie automatisch. Im Simulator steht die Liste
noch einmal von Hand (`const GEARS` in [`simulator.html`](simulator.html)), dort mitziehen.

**Webinterface ändern:** [`firmware/web/index.html`](../firmware/web/index.html) bearbeiten und mit dem
Test-Server ausprobieren, er bildet die API des Weckers nach:

```bash
python firmware/web/mock_server.py
```

Dann `http://localhost:8080` öffnen. Beim nächsten `pio run` landet die Seite automatisch in der Firmware.

**Schrei-Aufnahme erzeugen oder ersetzen** ([`tools/make_scream.py`](../tools/make_scream.py)):

```bash
python tools/make_scream.py "<eigene Aufnahme.mp3>"
```

Das Skript arbeitet in diesen Schritten:
1. Es nimmt den ersten lauten Abschnitt der Datei. Enthält sie den Schrei zweimal, zählt nur der erste.
2. Es filtert die Musik am Anfang heraus: per Hochpass 250 Hz und gezielter Entfernung der stillstehenden
   Akkord-Töne. Die gleitenden Töne des Schreis bleiben erhalten.
3. Es schneidet ab dem Einsatz des Schreis und baut eine nahtlose Schleife für den kreischenden Teil.
4. Es schreibt `firmware/include/scream_sample.h` und daneben eine Vorschau-WAV, die so klingt wie auf dem Wecker.

Mit `--kein-filter` bleibt die Aufnahme ungefiltert, mit `--schleife 2.5` wird die Schleife kürzer. Danach die
Firmware neu bauen und flashen.

> **Wichtig:** Die Aufnahme stammt aus dem Hörspiel und ist urheberrechtlich geschützt. Nur eine eigene Kopie
> verwenden und das Ergebnis nur privat nutzen. Bevor das Repository öffentlich wird, `firmware/include/scream_sample.h`
> entfernen (auch aus der Git-Historie). Die Firmware fällt dann automatisch auf den synthetischen Schrei zurück.

**Simulator:** [`docs/simulator.html`](simulator.html) im Browser öffnen. Er nutzt dieselbe Animationslogik und
dieselbe Ton-Formel wie die Firmware, sodass man Änderungen ohne Hardware ausprobieren kann.

**Gehäuse ändern:** `cad/seltsamer_wecker.f3d` in Fusion öffnen, in der Zeitleiste die Skizzen bzw. Features
anpassen. Danach jeden Körper (außer den Prüfkörpern) als STL in einen Ordner exportieren und ausrichten:

```bash
python cad/stl_druckausrichtung.py <ordner_mit_fusion_stl>
```

**Ideen für Erweiterungen**

* Taster am freien GPIO 0, um den Schrei abzustellen oder die Weckzeit einzustellen
* Sanften Ton auch als Weckton für einzelne Weckzeiten wählbar machen
* Helligkeitssensor statt fester Nachtzeiten
