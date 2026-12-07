# Smart Garden Firmware (ESP-IDF)

## Hardware

| Funktion | Bauteil | Anschluss |
|---|---|---|
| Prozessor | ESP32-WROVER-E, 8 MB Flash (genutzt: 4 MB, siehe unten), PSRAM | |
| Luft-Temperatur/-Feuchte | ScioSense ENS210 | I²C 0x43 |
| Wasserstand | ST VL6180X (ToF) | I²C 0x29 |
| Echtzeituhr | Microchip MCP7940N | I²C 0x6F |
| TDS | analoge Sonde | GPIO 39 (ADC1) |
| Licht | 25 W LED über Mean Well LDD-1000H | GPIO 19 (PWM, 1 kHz) |
| I²C | | SDA 21, SCL 22 |

Pins, PWM-Frequenz, Invertierung des PWM-Signals und das GitHub-Repo für Updates lassen sich unter
`idf.py menuconfig` → *Smart Garden* ändern.

## Bauen und flashen

Benötigt [ESP-IDF v6.1](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32/get-started/).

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
das sich per Klick installieren lässt. Startet die neue Firmware nicht sauber oder erreicht sie MQTT
nicht innerhalb von 10 Minuten, kehrt der Bootloader automatisch zur vorherigen Version zurück (Bootloader-Rollback bei per USB geflashten Geräten,
sonst der Absturzzähler in `boot_guard.c`).

### Schnell testen: eigene Builds per MQTT installieren

Für die Entwicklung gibt es ein OTA-Update von beliebiger URL, ausgelöst per MQTT
(`smartgarden/<name>/ota/set`, Details in [`docs/mqtt.md`](../docs/mqtt.md#ota-von-beliebiger-url-baseotaset-baseotastate)).
Voraussetzung: Auf dem Garten läuft bereits eine Firmware mit dieser Funktion, und der Rechner ist im
selben Netz. Dazu `mosquitto_pub`/`mosquitto_sub` (macOS: `brew install mosquitto`, Debian/Ubuntu:
`apt install mosquitto-clients`) und `python3`.

Einmalig die Zugangsdaten des Brokers eintragen:

```sh
cd firmware
cp tools/ota.env.example tools/ota.env   # Broker-IP, MQTT-Benutzer, Gerätename anpassen
```

Danach bauen und installieren in einem Schritt:

```sh
tools/ota_push.sh --build      # oder: idf.py build && tools/ota_push.sh
```

Das Skript startet auf Port 8070 einen temporären Webserver für `build/smartgarden.bin`, schickt die
URL an den Garten, zeigt den Fortschritt und wartet, bis die neue Firmware läuft (erkannt am
SHA-256 der ELF-Datei, also auch bei gleicher Versionsnummer). Meldet sich danach die alte Firmware,
gab es einen Rollback. Ein Update dauert etwa 30–60 s. `--wait-valid` wartet zusätzlich, bis sich die
Firmware als gültig markiert hat. `tools/ota_push.sh --help` zeigt alle Optionen.

* **macOS-Firewall:** Beim ersten Start fragt macOS evtl., ob Python eingehende Verbindungen annehmen
  darf. Erlauben, sonst kann der Garten die Datei nicht laden.
* **Datei über Home Assistant bereitstellen:** `smartgarden.bin` nach `/config/www/` kopieren
  (z. B. mit der App *Samba share* oder *File editor*) und nur den Befehl senden:
  `tools/ota_push.sh --url http://192.168.1.20:8123/local/smartgarden.bin`
* **Ohne Skript:** `mosquitto_pub -h <broker> -u <user> -P <pass> -t smartgarden/smartgarden/ota/set -m http://<rechner>:8070/smartgarden.bin`
  und den Status mit `mosquitto_sub ... -t smartgarden/smartgarden/ota/state` verfolgen.
* HTTP ist erlaubt (`CONFIG_ESP_HTTPS_OTA_ALLOW_HTTP=y`), HTTPS nur mit öffentlich gültigem Zertifikat.
  Wer ein bestehendes `sdkconfig` hat, übernimmt die neue Einstellung mit `rm sdkconfig` oder
  `idf.py menuconfig`. Die Funktion lässt sich mit `CONFIG_SG_OTA_MQTT=n` abschalten.
* Standardmäßig werden nur Images mit dem Projektnamen `smartgarden` angenommen. Auf einem Testgerät
  kann `CONFIG_SG_OTA_MQTT_CHECK_PROJECT=n` (menuconfig → *Smart Garden*) auch andere ESP-IDF-Projekte
  zulassen. Die haben dann kein OTA per MQTT, zurück geht es per USB. `tools/ota_push.sh` prüft den
  Projektnamen ebenfalls, mit `--any-project` nicht.

**Rollback:** Eine neu installierte Firmware gilt erst als gültig, wenn sie 60 s läuft und mit MQTT
verbunden ist. So bleibt der Garten per MQTT erreichbar: Ein Build, der WLAN oder MQTT kaputt macht,
wird nach 10 Minuten automatisch durch die vorherige Version ersetzt (Bootloader-Rollback, nur bei per
USB geflashten Geräten). Abstürze fängt bei migrierten Geräten weiterhin `boot_guard.c` ab.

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

## Partitionen und Kompatibilität mit der Original-Firmware

Bestandsgeräte bekommen die Firmware über das BLE-OTA der simplePlant-Firmware (Arduino-ESP32 1.0.6,
ESP-IDF v3.3). Dabei wird nur die App getauscht, Bootloader und Partitionstabelle bleiben. Damit alle
Geräte gleich aufgebaut sind, nutzt die Firmware exakt die Arduino-Standardtabelle (4 MB, DIO, 40 MHz),
auch beim Flashen per USB:

| Name | Typ | Offset | Größe |
|---|---|---|---|
| nvs | data/nvs | 0x9000 | 20 KB |
| otadata | data/ota | 0xE000 | 8 KB |
| app0 | app/ota_0 | 0x10000 | 1,25 MB |
| app1 | app/ota_1 | 0x150000 | 1,25 MB |
| spiffs | data/spiffs | 0x290000 | 1,44 MB (ungenutzt) |

Folgen:

* Die App darf höchstens 0x140000 Bytes groß sein. Der Build bricht ab, wenn sie nicht passt
  (aktuell ca. 1,0 MB, 19 % frei).
* `CONFIG_ESP_SYSTEM_ESP32_SRAM1_REGION_AS_IRAM` bleibt aus, sonst startet die App mit dem alten
  Bootloader nicht.
* Der alte Bootloader kann keinen Rollback. Deshalb zählt `boot_guard.c` aufeinanderfolgende Abstürze
  (Panic/Watchdog). Nach 3 Abstürzen ohne 60 s stabilen Betrieb schaltet die App auf den anderen
  OTA-Slot zurück (bei der Migration die alte simplePlant-Firmware, später die vorherige Version).

## Noch auf echter Hardware zu prüfen

* Polarität des PWM-Signals zum LDD-1000H (`SG_LED_INVERT`)
* Kennlinie der verbauten TDS-Sonde
* Einbaulage/Messbereich des VL6180X (max. ca. 200 mm)
