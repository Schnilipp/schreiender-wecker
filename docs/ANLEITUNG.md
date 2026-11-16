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
                    │   └── WLAN: Uhrzeit per NTP, Einrichtung per Hotspot
                    └──I2S──► MAX98357A ──► Lautsprecher 28 mm   (optional)
                    └──PWM──► Piezo-Summer                      (optional, alternativ)
```

* Der **ESP32‑C3** holt die Uhrzeit aus dem Internet, berechnet die Animationen und zeichnet das Zifferblatt.
* Das **Display** zeigt Zifferblatt, Zeiger, Augen, Mund und Zahnräder.
* Zur Weckzeit **schreit** der Wecker. Mit Lautsprecher oder Summer ist das auch zu hören, ohne Ton nur zu sehen.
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
2. Bei Bedarf [`include/config.h`](../firmware/include/config.h) anpassen (siehe unten).
3. ESP per USB‑C anschließen und **Upload** klicken, oder im Terminal:

   ```bash
   pio run -t upload
   ```

4. Startet der Upload nicht: **BOOT** gedrückt halten, **RESET** kurz drücken, BOOT loslassen, erneut hochladen.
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

**Wichtige Einstellungen in `config.h`**

| Einstellung | Bedeutung | Standard |
|---|---|---|
| `SOUND_MODE` | 0 = kein Ton, 1 = Piezo, 2 = MAX98357A + Lautsprecher | 0 |
| `SOUND_VOLUME` | Lautstärke 0–100 (Modus 2) | 60 |
| `ALARM_ENABLED`, `ALARM_HOUR`, `ALARM_MINUTE` | Weckzeit | an, 07:00 |
| `ALARM_DURATION_S` | so lange schreit er | 30 s |
| `HOURLY_SCREAM`, `HOURLY_SCREAM_S` | kurzer Schrei zur vollen Stunde (nicht nachts) | an, 3 s |
| `NIGHT_FROM_HOUR`, `NIGHT_TO_HOUR` | Nachtmodus: gedimmt, Augen fast zu | 22–7 Uhr |
| `BRIGHTNESS_DAY`, `BRIGHTNESS_NIGHT` | Helligkeit 0–255 | 255 / 40 |
| `SHOW_SECOND_HAND` | roter Sekundenzeiger | aus |
| `TIMEZONE` | Zeitzone (POSIX-Format) | Deutschland |
| `TFT_ROTATION` | Bild drehen, falls die „12“ nicht oben ist | 0 |
| `TFT_SPI_HZ` | Display-Takt | 40 MHz |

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
| Display weiß oder Rauschen | SCL/SDA vertauscht, oder Takt zu hoch: `TFT_SPI_HZ` auf `20000000` setzen. |
| Bild gedreht oder gespiegelt | `TFT_ROTATION` auf 1, 2 oder 3 ändern. |
| Farben falsch (rot ↔ blau) | im Treiber `GC9B72_MADCTL_RGB` gegen `GC9B72_MADCTL_BGR` tauschen ([Arduino_GC9B72.cpp](../firmware/lib/Arduino_GC9B72/src/Arduino_GC9B72.cpp)). |
| Zeiger bleiben auf 12 | kein WLAN: Hotspot „Seltsamer-Wecker“ einrichten (Abschnitt 6). Bei schwachem Empfang den Wecker näher an den Router stellen. |
| Uhrzeit um 1 h falsch | `TIMEZONE` prüfen. |
| Kein Ton | `SOUND_MODE` richtig gesetzt? Beim MAX98357A VIN an 5V (nicht 3V3) und Lautsprecher an der Klemme. |
| Ton verzerrt oder zu laut | `SOUND_VOLUME` verringern. |
| Upload schlägt fehl | BOOT halten + RESET tippen, anderes USB-Kabel probieren (manche Kabel können nur laden). |
| PlatformIO: „Could not install package“ / „Dateiname zu lang“ | Projekt in einen kürzeren Pfad verschieben (Windows-Grenze 260 Zeichen). |
| Frontring rastet nicht ein | Kodierfeder bei 12 Uhr ausrichten. Kabel dürfen nicht unter dem Kragen eingeklemmt sein. |
| Display wackelt | dickere Schaumpads verwenden. |

**Schnelltest des Schreis:** Im [Simulator](simulator.html) „Schreien lassen“ klicken, um zu sehen und zu hören,
wie er klingen soll. Auf dem Wecker die Weckzeit kurz auf die nächste Minute stellen und neu flashen.

---

## 9. So funktioniert die Firmware

**Dateien**

| Datei | Aufgabe |
|---|---|
| [`src/main.cpp`](../firmware/src/main.cpp) | Ablauf: WLAN, Uhrzeit, Animationslogik, Szene zeichnen |
| [`src/render.cpp`](../firmware/src/render.cpp) | kleiner Software-Rasterizer mit Kantenglättung |
| [`src/sound.cpp`](../firmware/src/sound.cpp) | Ton: Piezo per PWM oder synthetischer Schrei per I2S |
| [`include/config.h`](../firmware/include/config.h) | alle Einstellungen |
| [`include/dial_bg.h`](../firmware/include/dial_bg.h) | Zifferblatt-Bild (generiert, 360×360 RGB565) |
| [`include/dial_layout.h`](../firmware/include/dial_layout.h) | Positionen von Augen, Mund, Zahnrädern (generiert) |
| [`lib/Arduino_GC9B72/`](../firmware/lib/Arduino_GC9B72/) | Display-Treiber (MIT-Lizenz, MaliosDark) |

**Bildaufbau.** Ein volles Bild hat 360 × 360 Pixel × 2 Byte = 260 KB. Das passt nicht neben WLAN in den RAM des
ESP32‑C3. Deshalb:

1. Das unbewegliche Zifferblatt liegt fertig gerendert im **Flash** (`dial_bg.h`).
2. Pro Frame (bis 30 fps) werden nur die **Bereiche neu berechnet, die sich bewegen**: die beiden Augen, der Mund,
   die vier Zahnräder und, wenn sich die Minute ändert, der Bereich der Zeiger.
3. Jeder Bereich wird in **Streifen zu 24 Zeilen** (17 KB Puffer) zerlegt: Hintergrund aus dem Flash kopieren,
   alle beweglichen Teile darüberzeichnen, Streifen per SPI ans Display schicken. Weil immer die ganze Szene in den
   Streifen gezeichnet wird, liegen Zeiger korrekt über Augen und Mund.

**Rasterizer.** Der ESP32‑C3 hat keine Gleitkomma-Einheit. Der Renderer rechnet pro Pixel nur mit Ganzzahlen
(Festkomma 1/16 Pixel). Kreise, „Kapseln“ (Zeiger) und konvexe Polygone (Zähne, Zahnradzähne) bekommen über den
Abstand zur Kante eine weiche Kante (Anti-Aliasing). Für die Zahnräder setzt `drawGear()` Zähne, Kontur und Speichenlöcher
aus diesen Grundformen zusammen.

**Animationen** (in `updateAnim()`):

* **Augen:** Alle 0,9–3,8 s ein neues zufälliges Blickziel, die Pupillen gleiten weich dorthin. Etwa jedes dritte Mal
  schaut er geradeaus. Blinzeln alle 2,5–7 s, gelegentlich doppelt.
* **Mund:** Zwei überlagerte Sinuswellen ergeben ein unregelmäßiges „Brabbeln“. Die Zähne werden mit der Öffnung länger.
* **Zahnräder:** Paare greifen ineinander. Die Drehzahl ist so gewählt, dass die Umfangsgeschwindigkeit gleich ist
  (kleines Rad dreht schneller, gegenläufig).
* **Schrei:** Mund weit auf, Gesicht wackelt zufällig, Pupillen werden klein, Zahnräder rasen.
* **Nacht:** Helligkeit herunter, Augen fast geschlossen, Mund kaum offen, Zahnräder langsam. Ein Schrei weckt ihn
  trotzdem auf.
* **Ohne Uhrzeit:** Die Augen pendeln suchend links und rechts.

**Uhrzeit.** WiFiManager öffnet beim ersten Start den Hotspot und läuft nicht-blockierend, die Animation geht also
weiter. Danach holt `configTzTime()` die Zeit per NTP und stellt automatisch auf Sommerzeit um.

**Ton.** Im I2S-Modus berechnet `sound.cpp` den Schrei live mit 16 kHz: zwei leicht gegeneinander verstimmte
Stimmen (Sägezahn und Rechteck), deren Tonhöhe zwischen ca. 550 und 1400 Hz heult, mit schnellem Vibrato, etwas
Rauschen und einer kurzen „Atempause“ alle 0,9 s. Eine Hüllkurve blendet ein und aus. Die Daten gehen ohne Warten in den
DMA-Puffer, damit die Animation nicht ruckelt.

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

**Simulator:** [`docs/simulator.html`](simulator.html) im Browser öffnen. Er nutzt dieselbe Animationslogik und
dieselbe Ton-Formel wie die Firmware, sodass man Änderungen ohne Hardware ausprobieren kann.

**Gehäuse ändern:** `cad/seltsamer_wecker.f3d` in Fusion öffnen, in der Zeitleiste die Skizzen bzw. Features
anpassen. Danach jeden Körper (außer den Prüfkörpern) als STL in einen Ordner exportieren und ausrichten:

```bash
python cad/stl_druckausrichtung.py <ordner_mit_fusion_stl>
```

**Ideen für Erweiterungen**

* Taster am freien GPIO 0, um den Schrei abzustellen oder die Weckzeit einzustellen
* Weckzeit über eine kleine Webseite statt in `config.h` einstellen
* Echte Audio-Datei (WAV im Flash) statt synthetischem Schrei
* Helligkeitssensor statt fester Nachtzeiten
