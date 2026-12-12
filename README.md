# Der seltsame Wecker

Ein Nachbau des schreienden Weckers aus *Die drei ??? und der seltsame Wecker*: ein 3D‑gedrucktes Gehäuse mit
2,1"-Rund-Display und **animiertem Roboter-Zifferblatt**. Die Augen schauen umher und blinzeln, der Mund geht auf und
zu, Zahnräder greifen ineinander, die Zeiger laufen nach der echten Uhrzeit (WLAN/NTP). Zur Weckzeit **schreit** er,
auf Wunsch auch hörbar über einen kleinen Lautsprecher.

Eingestellt wird alles bequem im Browser unter **http://seltsamer-wecker.local**: Zeitzone, Weckzeiten mit
Wochentagen, Schlafenszeit, Helligkeit, Lautstärke, Test-Schrei und Firmware-Updates übers WLAN. Außerdem ist er
**Timer** und **Pomodoro-Uhr** (25/5, 40/10, 50/10 oder frei): Ein farbiger Ring auf dem Zifferblatt zeigt die
Restzeit, am Ende kommt je nach Wahl ein Schrei, ein sanfter Gong oder nichts.

| Zifferblatt | Gehäuse |
|---|---|
| ![Zifferblatt](docs/dial_preview.png) | ![Gehäuse](docs/gehaeuse_vorne.png) |

![Webinterface](docs/webinterface.png)

**Ohne Hardware ansehen:** [`docs/simulator.html`](docs/simulator.html) im Browser öffnen. Die Animationen und
der Schrei-Ton laufen dort genau wie auf dem Wecker.

## Auf einen Blick

| | |
|---|---|
| Mikrocontroller | ESP32‑C3 SuperMini (Strom über USB‑C) |
| Display | 2,1" rund, GC9B72, 360 × 360, SPI |
| Ton (optional) | MAX98357A + Lautsprecher 28 mm **oder** passiver Piezo 12 mm |
| Gehäuse | 4 Druckteile, schraubenlos (Schnapplaschen), ohne Stützen druckbar, Ø 90 × 34 mm |
| Firmware | PlatformIO / Arduino, eigener Ganzzahl-Renderer mit Kantenglättung |
| Webinterface | `http://seltsamer-wecker.local`, Einstellungen in Grund- und Erweitert-Stufe, Timer und Pomodoro, Test-Schrei, Update, Anleitung |

## Los geht's

Die komplette **[Bauanleitung mit Funktionsbeschreibung](docs/ANLEITUNG.md)** führt durch alle Schritte:

1. [Teile besorgen](docs/ANLEITUNG.md#2-stückliste)
2. [Gehäuse drucken](docs/ANLEITUNG.md#4-gehäuse-drucken): jedes Teil einzeln als 3MF/STL in [`cad/druckteile/`](cad/druckteile/)
3. [Verdrahten](docs/ANLEITUNG.md#5-verdrahtung): ![Verdrahtung](docs/verdrahtung.svg)
4. [Firmware flashen](docs/ANLEITUNG.md#6-firmware-flashen-und-einrichten): `pio run -t upload` im Ordner `firmware/`
5. [Im Webinterface einstellen](docs/ANLEITUNG.md#webinterface-httpseltsamer-weckerlocal): Weckzeiten, Zeitzone, Schlafenszeit.
   **Mit Lautsprecher oder Piezo:** unter Einstellungen → Erweitert → Tonausgabe die eingebaute Hardware wählen,
   speichern und neu starten (Werkseinstellung ist „kein Ton“)
6. [Zusammenbauen](docs/ANLEITUNG.md#7-zusammenbau)
7. Bei Problemen hilft die [Fehlersuche](docs/ANLEITUNG.md#8-inbetriebnahme-und-fehlersuche)

## Projektstruktur

```
schreiender-wecker/
├── README.md                  diese Übersicht
├── LICENSE                    MIT (eigener Code und Modelle)
├── requirements.txt           Python-Pakete für die Werkzeuge
├── firmware/                  PlatformIO-Projekt für den ESP32-C3
│   ├── platformio.ini
│   ├── include/config.h       Verdrahtung und Werkseinstellungen
│   ├── include/dial_bg.h      Zifferblatt-Bild (generiert)
│   ├── include/dial_layout.h  Positionen der animierten Teile (generiert)
│   ├── include/scream_sample.h  Original-Schrei als μ-Law (generiert, nur privat, siehe unten)
│   ├── src/main.cpp           Ablauf, Uhrzeit, Weckzeiten, Animationen, Timer-Ring
│   ├── src/timer.cpp/.h       Timer und Pomodoro
│   ├── src/settings.cpp/.h    Laufzeit-Einstellungen im Flash (NVS)
│   ├── src/web.cpp/.h         Webserver, mDNS, REST-API, Firmware-Update
│   ├── web/index.html         Webinterface (wird beim Build eingebettet)
│   ├── web/mock_server.py     Test-Server für das Webinterface ohne Hardware
│   ├── scripts/embed_web.py   packt die Webseite gzip-komprimiert in die Firmware
│   ├── src/render.cpp/.h      Software-Rasterizer mit Anti-Aliasing
│   ├── src/sound.cpp/.h       Ton: Schrei und sanfter Gong über Piezo oder I2S
│   └── lib/Arduino_GC9B72/    Display-Treiber (MIT, MaliosDark)
├── cad/
│   ├── seltsamer_wecker.f3d   Fusion-Modell (mit Zeitleiste, änderbar)
│   ├── seltsamer_wecker.step  neutrales CAD-Format
│   ├── druckteile/            jedes Teil einzeln: 3MF + STL + Vorschau, druckfertig ausgerichtet
│   └── stl_druckausrichtung.py  erzeugt die Druckteile aus einem Fusion-Export
├── tools/make_dial.py         erzeugt Zifferblatt, Layout, Vorschau und Simulator-Bild
├── tools/make_scream.py       macht aus einer eigenen Schrei-Aufnahme die Firmware-Datei
└── docs/
    ├── ANLEITUNG.md           ausführliche Bau- und Funktionsanleitung
    ├── simulator.html         Vorschau im Browser (Animation + Ton)
    ├── verdrahtung.svg        Verdrahtungsplan
    └── *.png                  Bilder von Zifferblatt und Gehäuse
```

## Werkzeuge (optional)

Nur nötig, wenn du Zifferblatt oder Gehäuse änderst. Die fertigen Dateien liegen bereits im Projekt.

```bash
pip install -r requirements.txt
```

```bash
python tools/make_dial.py
```

## Firmware aktualisieren

Nach dem ersten Flashen per USB geht jedes weitere Update übers WLAN: im Webinterface unter **Update** die Datei
`firmware/.pio/build/esp32c3_supermini/firmware.bin` hochladen, oder direkt:

```bash
pio run -e ota -t upload
```

## Lizenz und Hinweis

Eigener Code, Zifferblatt-Generator und 3D-Modelle stehen unter der [MIT-Lizenz](LICENSE). Der Display-Treiber in
`firmware/lib/Arduino_GC9B72` ist ebenfalls MIT-lizenziert (© MaliosDark, siehe dortige `LICENSE`).

**Ausnahme:** `firmware/include/scream_sample.h` enthält einen Ausschnitt aus dem Hörspiel. Er ist urheberrechtlich
geschützt, fällt nicht unter die MIT-Lizenz und ist nur für den privaten Gebrauch bestimmt. Vor einer Veröffentlichung
des Repositorys muss die Datei entfernt werden, auch aus der Git-Historie. Ohne sie nutzt die Firmware automatisch den
synthetischen Schrei.

Dies ist ein privates, nicht-kommerzielles Fan-Projekt. *Die drei ???* ist eine Marke der jeweiligen Rechteinhaber.
Das Zifferblatt ist eine eigene, prozedural gezeichnete Nachempfindung im Stil des Covers und enthält kein
Original-Artwork.
