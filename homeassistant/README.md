# Smart Garden – Home Assistant Vorlage

Dashboard-Vorlage, Helfer und Kalibrier-Assistent für den Smart Garden (ehem. simplePlant)
mit der neuen ESP-IDF-Firmware. Die Entities kommen automatisch per **MQTT Discovery**
(siehe `docs/mqtt.md` bzw. `mqtt-spec.md`).

| Datei | Inhalt |
|---|---|
| `packages/smartgarden.yaml` | Helfer, Füllstand in Liter/%, Kalibrier-Assistent, EC-Bewertung, Nachfüll-Hinweis |
| `dashboards/smartgarden.yaml` | Dashboard mit zwei Ansichten: **Garten** und **Einstellungen** |

**Voraussetzungen:** Home Assistant **2026.5 oder neuer** (wegen der MQTT-Zeit-Entities
„Licht an/aus um“), MQTT-Integration mit Broker (z. B. Mosquitto-Add-on), Garten per
Einrichtungsportal mit WLAN und MQTT verbunden. Keine HACS-Karten nötig.

---

## 1. Installation

### 1.1 Garten in Home Assistant prüfen
Einstellungen → Geräte & Dienste → MQTT → Geräte → **Smart Garden**.
Dort sollten u. a. `sensor.smartgarden_temperature` und `light.smartgarden_light` auftauchen.

### 1.2 Package einbinden
1. In `configuration.yaml` (einmalig) Packages aktivieren:
   ```yaml
   homeassistant:
     packages: !include_dir_named packages
   ```
2. Ordner `packages/` neben der `configuration.yaml` anlegen und `smartgarden.yaml` hineinkopieren
   (z. B. mit dem File-Editor- oder Studio-Code-Server-Add-on).
3. Entwicklerwerkzeuge → YAML → **Konfiguration prüfen**, dann Home Assistant **neu starten**.
   Beim ersten Start werden Standardwerte gesetzt (7 L Becken, Warnung bei 25 %, EC 1,0–1,6).

### 1.3 Dashboard anlegen
1. Einstellungen → Dashboards → **Dashboard hinzufügen** → „Neues Dashboard von Grund auf“,
   Name „Smart Garden“.
2. Dashboard öffnen → Stift (Bearbeiten) → ⋮ → **Raw-Konfigurationseditor**.
3. Den gesamten Inhalt durch `dashboards/smartgarden.yaml` ersetzen und speichern.

### 1.4 Anderer Gerätename / mehrere Gärten
Alle Entity-IDs beginnen mit dem Gerätenamen aus dem Einrichtungsportal (Standard `smartgarden`).
Hast du einen anderen Namen vergeben (z. B. `smartgarden_kueche`), ersetze in **beiden** Dateien
`smartgarden_` durch deinen Präfix + `_`:

```bash
sed -i 's/smartgarden_/smartgarden_kueche_/g' packages/smartgarden.yaml dashboards/smartgarden.yaml
mv packages/smartgarden.yaml packages/smartgarden_kueche.yaml
```

Für mehrere Gärten einfach je eine umbenannte Kopie von Package und Dashboard anlegen.

---

## 2. Füllstand kalibrieren (7-L-GN-Behälter)

### Warum?
Der VL6180-Sensor sitzt oben und misst den **Abstand zur Wasseroberfläche** in Millimetern.
GN-Behälter haben schräge Wände, deshalb ist „mm“ nicht linear zu „Liter“. Der Assistent misst
den Behälter Liter für Liter ein (8 Punkte: 0–7 L) und rechnet dazwischen linear.
Einzelne Punkte darf man überspringen, es werden mindestens **zwei** gebraucht.

### Was du brauchst
* einen Messbecher (1 L, möglichst genau) und Leitungswasser
* ca. 10 Minuten

### Ablauf
1. **Vorbereiten:** Den Garten so zusammenbauen wie im Betrieb (Einsatz/Deckel drauf), denn
   die Messung bezieht sich auf die Einbauposition des Sensors. Becken **leeren und trocknen**.
2. Dashboard → Ansicht **Einstellungen** → **Kalibrierung starten**.
3. **Schritt 1 (0 L):** ca. 30 s warten, bis sich „Aktueller Messwert (60-s-Mittel)“ beruhigt hat,
   dann **Messpunkt speichern**. Wirkt der Wert unsinnig (Boden außerhalb der Sensorreichweite),
   **Überspringen**.
4. **Schritte 2–8:** jeweils **genau 1 Liter** nachgießen, Wasser zur Ruhe kommen lassen
   (≈ 30 s, nicht wackeln), **Messpunkt speichern**.
5. Wenn das Becken vor 7 L schon an der Maximal-Markierung ist: restliche Schritte
   **überspringen**. Bei Bedarf unter „Grenzwerte“ das **Beckenvolumen** anpassen
   (Bezugsgröße für die %-Anzeige).
6. Nach dem letzten Schritt meldet Home Assistant „Kalibrierung abgeschlossen“. Das Wasser
   kann drinbleiben – jetzt sollte z. B. „7,0 L / 100 %“ angezeigt werden.

**Tipps**
* Sensorfenster vorher sauber und trocken wischen; Kondenswasser verfälscht die Messung.
* Die Werte stehen unter „Gespeicherte Messpunkte“ und lassen sich dort auch von Hand korrigieren
  (0 = Punkt ignorieren). Ein einzelner Punkt kann so nachträglich neu gesetzt werden.
* Wird der Garten umgebaut (anderer Einsatz, Sensor verschoben) → neu kalibrieren.
* Plausibilitätscheck: Je mehr Wasser, desto **kleiner** muss der mm-Wert werden.

---

## 3. TDS, EC oder ppm – was soll man anzeigen?

**Empfehlung: EC in mS/cm als Hauptwert, ppm nur als Zusatz.**

* Die Sonde misst eigentlich die **elektrische Leitfähigkeit (EC)** des Wassers. „TDS in ppm“ ist
  nur ein daraus **geschätzter** Wert: ppm = EC × Umrechnungsfaktor. Je nach Hersteller wird
  0,5 („500er-Skala“, Hanna), 0,64 oder 0,7 („700er-Skala“, Truncheon) verwendet – derselbe
  Wert kann also als 700 oder 980 ppm angezeigt werden. Die Firmware nutzt die **500er-Skala**
  (EC 1,0 mS/cm = 500 ppm).
* Düngerhersteller und Anbautabellen geben fast immer **EC** an, damit lassen sich Werte direkt
  vergleichen.
* **Temperaturkompensation:** Die Leitfähigkeit steigt um ca. 2 % pro °C. Deshalb rechnet die
  Firmware auf 25 °C um: EC₂₅ = EC / (1 + 0,02 · (T − 25)). Da kein Wassertemperatursensor
  verbaut ist, nutzt sie die Lufttemperatur des ENS210 als Näherung. Im Zimmer ist das Wasser
  meist 1–2 °C kühler als die Luft → Fehler ca. 2–4 %, für Kräuter unkritisch.
* **Was EC nicht kann:** EC sagt nur, *wie viel* gelöst ist, nicht *was* (Nährstoffverhältnis)
  und nichts über den pH-Wert. Für Kräuter ideal ist pH 5,5–6,5; das kann der Garten nicht messen.
* **Leitungswasser** hat bereits 0,2–0,8 mS/cm (je nach Härte). Einmal das reine Wasser messen,
  dann weißt du, wie viel davon „Dünger“ ist.

### Richtwerte (mS/cm, auf 25 °C)

| Pflanze | EC | ppm (500er) |
|---|---|---|
| Keimlinge / junge Pflanzen | 0,6–0,9 | 300–450 |
| Basilikum | 1,0–1,6 | 500–800 |
| Minze, Salbei, allgemeine Küchenkräuter | 1,0–1,6 | 500–800 |
| Petersilie | 1,0–2,2 | 500–1100 |
| Rosmarin, Thymian | bis 1,6–2,0 | bis 800–1000 |
| Salat (zum Vergleich) | 1,2–1,8 | 600–900 |

**Gemischter Kräutergarten: 1,0–1,6 mS/cm** – das ist die Voreinstellung (Gauge grün, Status
„Optimal“). Junge Pflanzen am unteren Ende starten und pro Anpassung höchstens um 0,5 mS/cm
erhöhen. Grenzen sind unter **Einstellungen → Grenzwerte** änderbar.

Steigt der EC zwischen zwei Nachfüllungen stark an, verdunstet vor allem Wasser → mit reinem
Wasser auffüllen statt mit Nährlösung.

Quellen: [Oklahoma State University – EC and pH Guide for Hydroponics](https://extension.okstate.edu/fact-sheets/electrical-conductivity-and-ph-guide-for-hydroponics.html),
[Rise Gardens – Nutrient Solution EC Levels](https://risegardens.com/blogs/communitygarden/nutrient-solution-ec-levels-for-different-plants).

---

## 4. Funktionen im Dashboard

| Bereich | Funktion |
|---|---|
| Licht | An/Aus und Helligkeit (%), wird im Garten gespeichert; Zeitplan an/aus; Uhrzeit „Licht an“ und „Licht aus“ |
| Licht kurz ausschalten | 30 min / 1 / 2 / 3 Std Pause, danach automatisch wieder nach Zeitplan; Anzeige „geht wieder an um …“; „Pause beenden“ |
| Wasser | Füllstand in % (Gauge) und Liter, Hinweis wenn nicht kalibriert, Nachfüll-Benachrichtigung |
| Nährstoffe | EC-Gauge mit Kräuter-Bereich, Bewertung, TDS in ppm, 48-h-Verlauf |
| Gerät | Firmware-Update anzeigen und installieren (mit Rückfrage), nach Updates suchen, Uhrzeit des Gartens + Abweichung, Zeit synchronisieren, WLAN, IP, Neustart |
| Einstellungen | Füllstand-Kalibrier-Assistent, TDS-Sonde kalibrieren, Grenzwerte, EC-Richtwerte |

## 5. Fehlersuche
* **Entities „nicht verfügbar“:** Garten offline? Unter MQTT → Gerät → „MQTT-Info“ prüfen, ob
  `smartgarden/<name>/status` = `online` ist.
* **Füllstand bleibt „nicht verfügbar“:** Es sind weniger als 2 Kalibrierpunkte gesetzt.
* **„Licht an um“ fehlt:** Home Assistant älter als 2026.5.
* **Entity-IDs heißen anders** (z. B. `_2` am Ende): Unter Einstellungen → Entitäten umbenennen
  oder Präfix wie in 1.4 anpassen.
