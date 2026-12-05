# Smart Garden Firmware (ESP-IDF)

## Hardware

| Funktion | Bauteil | Anschluss |
|---|---|---|
| Prozessor | ESP32-WROVER-E, 8 MB Flash, PSRAM | |
| Luft-Temperatur/-Feuchte | ScioSense ENS210 | I²C 0x43 |
| Wasserstand | ST VL6180X (ToF) | I²C 0x29 |
| Echtzeituhr | Microchip MCP7940N | I²C 0x6F |
| TDS | analoge Sonde | GPIO 39 (ADC1) |
| Licht | 25 W LED über Mean Well LDD-1000H | GPIO 19 (PWM, 1 kHz) |
| I²C | | SDA 21, SCL 22 |

Pins, PWM-Frequenz, Invertierung des PWM-Signals und das GitHub-Repo für Updates lassen sich unter
`idf.py menuconfig` → *Smart Garden* ändern.

## Bauen und flashen

Benötigt [ESP-IDF v5.4](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32/get-started/).

```sh
cd firmware
idf.py set-target esp32   # nur beim ersten Mal
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

## Einrichtung

1. Nach dem ersten Start öffnet der Garten das offene WLAN **SmartGarden-XXXX**.
2. Mit dem Handy verbinden. Die Einrichtungsseite öffnet sich automatisch (sonst `http://192.168.4.1` aufrufen).
3. WLAN, MQTT-Broker (z.B. die IP von Home Assistant mit dem Mosquitto-Add-on, Port 1883, MQTT-Benutzer)
   und optional einen Namen eintragen und speichern.
4. Der Garten startet neu, verbindet sich und erscheint in Home Assistant unter
   *Einstellungen → Geräte & Dienste → MQTT* als **Smart Garden**.

Die Einrichtungsseite bleibt im Heimnetz unter `http://<IP des Gartens>/` erreichbar (Link auch in Home
Assistant auf der Geräteseite). Findet der Garten sein WLAN 3 Minuten lang nicht, öffnet er das
Einrichtungs-WLAN erneut und versucht parallel weiter, sich zu verbinden.

## Verhalten

* **Licht**: Die zuletzt eingestellte Helligkeit wird gespeichert und bei jedem Einschalten genutzt,
  auch nach einem Stromausfall.
* **Zeitplan**: Licht an/aus zu festen Uhrzeiten (auch über Mitternacht). Manuelles Schalten gilt bis zum
  nächsten Schaltzeitpunkt des Zeitplans.
* **Lichtpause**: Licht für X Minuten aus, danach automatisch wieder nach Zeitplan. Überlebt einen Neustart.
* **Uhrzeit**: Die RTC läuft in UTC; die Zeitzone wird im Portal gewählt. NTP-Sync beim Verbinden,
  täglich und per Button. Ohne gültige Uhrzeit ist der Zeitplan inaktiv und das Licht bleibt im zuletzt
  gesetzten Zustand.
* **TDS/EC**: Kennlinie kompatibel zu gängigen analogen TDS-Sonden (Gravity-TDS), temperaturkompensiert
  auf 25 °C mit der Lufttemperatur als Näherung. Mit einer Referenzlösung kalibrieren
  (`number.smartgarden_tds_calibrate`).
* **Wasserstand**: Die Firmware meldet den Abstand Sensor → Wasseroberfläche in mm. Die Umrechnung in
  Liter bzw. % erfolgt in Home Assistant (siehe `homeassistant/`).

MQTT-Topics und Entities: [`docs/mqtt.md`](../docs/mqtt.md).

## Firmware-Updates (OTA)

Die Firmware fragt beim Start und alle 6 Stunden
`https://api.github.com/repos/pmanstein/smartgarden/releases/latest` ab. Ist das Release neuer als die
installierte Version und enthält es das Asset `smartgarden.bin`, zeigt Home Assistant ein Update an,
das sich per Klick installieren lässt. Startet die neue Firmware nicht sauber, kehrt der Bootloader
automatisch zur vorherigen Version zurück.

### Release erstellen

```sh
git tag v1.0.0
git push origin v1.0.0
```

Der Workflow `.github/workflows/firmware.yml` baut die Firmware mit der Version aus dem Tag und hängt an
das GitHub Release an:

* `smartgarden.bin` – App-Image für OTA-Updates
* `smartgarden-full.bin` – komplettes Flash-Image ab Adresse 0x0 (Bootloader, Partitionstabelle, App)
  für die Erstinstallation per USB bzw. Web-Flasher

## Partitionen (8 MB)

| Name | Offset | Größe |
|---|---|---|
| nvs | 0x9000 | 24 KB |
| otadata | 0xF000 | 8 KB |
| phy_init | 0x11000 | 4 KB |
| ota_0 | 0x20000 | 3 MB |
| ota_1 | 0x320000 | 3 MB |
| storage | 0x620000 | 1,9 MB |

Hinweis zur späteren Migration per BLE von der simplePlant-Firmware: Ein OTA-Update tauscht nur die App,
nicht Bootloader und Partitionstabelle. Für diesen Weg muss die App in die OTA-Partition der
Original-Firmware passen (aktuell ca. 1,0 MB). Das wird geprüft, sobald das BLE-Format bekannt ist.

## Noch auf echter Hardware zu prüfen

* Polarität des PWM-Signals zum LDD-1000H (`SG_LED_INVERT`)
* Kennlinie der verbauten TDS-Sonde
* Einbaulage/Messbereich des VL6180X (max. ca. 200 mm)
