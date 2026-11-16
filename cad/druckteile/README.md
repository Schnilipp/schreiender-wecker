# Druckteile

Jedes Teil des Gehäuses ist eine eigene Datei, schon in der richtigen Lage auf dem Druckbett. Einfach die
gewünschte Datei in den Slicer ziehen und drucken, **ohne Stützen**. Pro Teil gibt es:

* `.3mf`: empfohlen für PrusaSlicer, Bambu Studio, OrcaSlicer, Cura (Einheit mm und Lage sind fest)
* `.stl`: dasselbe Teil für jeden anderen Slicer

| # | Teil | Anzahl | Lage auf dem Bett | Größe (mm) | Dauer ca. | Vorschau |
|---|---|---|---|---|---|---|
| 1 | [Frontring](1_frontring.3mf) | 1 | Sichtseite unten | 90 × 90 × 20 | 2 h | ![](1_frontring.png) |
| 2 | [Gehäuse mit Sockel](2_gehaeuse_mit_sockel.3mf) | 1 | Rückwand unten | 90 × 92,5 × 32 | 5 h | ![](2_gehaeuse_mit_sockel.png) |
| 3 | [Stecker-Attrappe](3_stecker_attrappe.3mf) | 1 | stehend, Zapfen unten | 8 × 14 × 34,7 | 20 min | ![](3_stecker_attrappe.png) |
| 4 | [Weckerknopf](4_weckerknopf.3mf) | 1 | stehend, Zapfen unten | 8 × 8 × 10,7 | 10 min | ![](4_weckerknopf.png) |

## Einstellungen

| | Empfehlung |
|---|---|
| Material | PLA oder PETG, schwarz (PETG federt bei den Schnapplaschen gutmütiger) |
| Düse / Schicht | 0,4 mm / 0,2 mm (Teile 3 und 4 gern mit 0,12 mm) |
| Wände | 3 |
| Infill | 15–20 % (Teile 3 und 4: 100 %) |
| Stützen | keine |
| Haftung | Teile 1 und 2 ohne, Teile 3 und 4 mit Brim (stehen auf kleiner Fläche) |

**Tipps**

* Die beiden kleinen Teile 3 und 4 kannst du zusammen auf eine Platte legen, Teile 1 und 2 passen meist auch
  zusammen auf ein 220×220-Bett.
* Am Weckerknopf sind Kragen und Kappe kleine waagerechte Überhänge (ca. 2 mm). Das druckt ohne Stützen, die
  Unterseite wird nur etwas rauer.
* Zuerst den Frontring drucken und prüfen, ob das Display in die Tasche passt. Erst dann das große Gehäuse.
* Die Zapfen von Teil 3 und 4 sitzen stramm. Sind sie zu fest, kurz mit Schleifpapier nacharbeiten, sind sie zu
  locker, einen Tropfen Sekundenkleber nehmen.

Neu erzeugen nach Änderungen in Fusion: alle Körper (außer „Pruefkoerper“) als STL in einen Ordner exportieren, dann:

```bash
python cad/stl_druckausrichtung.py <ordner_mit_fusion_stl>
```
