# Smart Garden – MQTT- und Home-Assistant-Schnittstelle

Stand: Firmware 1.0 (Entwurf). Diese Datei ist der Vertrag zwischen Firmware und Dashboard-Vorlage.

## Grundlagen

* **Gerätename / Präfix** (`<name>`): im Einrichtungsportal einstellbar, Standard `smartgarden`.
  Erlaubt sind `a-z`, `0-9` und `_`. Bei mehreren Gärten z.B. `smartgarden_kueche`.
* **Basis-Topic**: `smartgarden/<name>` (im Folgenden `<base>`).
* **Discovery-Präfix**: `homeassistant` (einstellbar im Portal).
* Discovery-Nachrichten pro Entity unter `homeassistant/<component>/<name>/<key>/config`, retained.
* `unique_id` = `<mac>_<key>` (ändert sich nicht, wenn der Name geändert wird).
* `default_entity_id` = `<domain>.<name>_<key>`, also z.B. `sensor.smartgarden_temperature`.
* Verfügbarkeit: `<base>/status` = `online` / `offline` (LWT, retained).
* Alle Messwerte stehen gesammelt als JSON in `<base>/state` (retained, alle 30 s und bei Änderung).
  Die Entities lesen daraus per `value_template`.

## Entities

| Entity-ID (`<name>` = smartgarden)    | Typ / Einheit | Quelle / Befehl |
|---|---|---|
| `sensor.smartgarden_temperature`      | °C, temperature, measurement | `state.temperature` (ENS210) |
| `sensor.smartgarden_humidity`         | %, humidity, measurement | `state.humidity` (ENS210) |
| `sensor.smartgarden_water_distance`   | mm, distance, measurement | `state.water_distance` (VL6180X, Abstand Sensor→Wasser, Median aus 5 Messungen; `null` bei Messfehler). Umrechnung in Liter/% macht das Dashboard. |
| `sensor.smartgarden_tds`              | ppm, measurement | `state.tds` (500er-Skala, auf 25 °C kompensiert) |
| `sensor.smartgarden_ec`               | mS/cm, measurement | `state.ec` (auf 25 °C kompensiert, = tds / 500) |
| `sensor.smartgarden_light_pause_until`| timestamp | `state.light_pause_until` (ISO 8601 UTC, `null` = keine Pause) |
| `sensor.smartgarden_device_time`      | timestamp | `state.device_time` (Uhrzeit der RTC, ISO 8601 UTC) |
| `sensor.smartgarden_wifi_signal`      | dBm, signal_strength, diagnostic | `state.rssi` |
| `sensor.smartgarden_ip`               | diagnostic | `state.ip` |
| `light.smartgarden_light`             | JSON-Schema, brightness_scale 100 | State `<base>/light/state`, Befehl `<base>/light/set` |
| `time.smartgarden_light_on`           | HH:MM:SS | State `state.light_on`, Befehl `<base>/light_on/set` |
| `time.smartgarden_light_off`          | HH:MM:SS | State `state.light_off`, Befehl `<base>/light_off/set` |
| `switch.smartgarden_schedule`         | ON/OFF | State `state.schedule`, Befehl `<base>/schedule/set` |
| `number.smartgarden_light_pause`      | min, 0–720, box | State `state.light_pause` (Restminuten), Befehl `<base>/light_pause/set` |
| `button.smartgarden_sync_time`        | | `<base>/sync_time/set` (NTP → RTC) |
| `button.smartgarden_check_update`     | diagnostic | `<base>/check_update/set` (GitHub sofort abfragen) |
| `button.smartgarden_restart`          | restart, diagnostic | `<base>/restart/set` |
| `update.smartgarden_firmware`         | firmware | State `<base>/firmware/state`, Befehl `<base>/firmware/set` (`install`) |
| – (keine Entity)                      | | OTA von beliebiger URL: Befehl `<base>/ota/set`, Status `<base>/ota/state` (siehe unten) |
| – (keine Entity)                      | | Nur Mock-Builds: Messwerte vorgeben mit `<base>/mock/set` (siehe unten) |
| `number.smartgarden_tds_factor`       | config, 0.50–2.00 | State `state.tds_factor`, Befehl `<base>/tds_factor/set` |
| `number.smartgarden_tds_calibrate`    | ppm, config, 0–3000, box | Befehl `<base>/tds_calibrate/set`: Sonde in Referenzlösung mit bekanntem ppm-Wert (500er-Skala) halten und Wert eintragen. Die Firmware berechnet daraus `tds_factor`. State = zuletzt genutzter Referenzwert. |

## Payloads

### `<base>/state` (Beispiel)

```json
{
  "temperature": 22.4, "humidity": 51.3,
  "water_distance": 63,
  "tds": 612, "ec": 1.22, "tds_factor": 1.0, "tds_ref": 0,
  "light_on": "06:00:00", "light_off": "22:00:00", "schedule": "ON",
  "light_pause": 0, "light_pause_until": null,
  "device_time": "2026-12-05T14:30:00Z", "time_valid": true,
  "rssi": -61, "ip": "192.168.1.50", "uptime": 3600
}
```

### Licht (`<base>/light/state`, `<base>/light/set`)

```json
{"state": "ON", "brightness": 80}
```

* `brightness` ist 0–100 %. Die zuletzt gesetzte Helligkeit wird gespeichert und beim Einschalten
  (manuell, per Zeitplan, nach Pause oder nach Neustart) verwendet.
* Manuelles Ein-/Ausschalten gilt bis zum nächsten Schaltzeitpunkt des Zeitplans.
* Während einer Pause ist `state` = `OFF`. Ein `ON`-Befehl beendet die Pause.

### Lichtpause

* `<base>/light_pause/set` mit Minuten (z.B. `120`): Licht sofort aus, nach Ablauf zurück in den
  Zustand, den der Zeitplan vorgibt. `0` beendet die Pause sofort.
* Das Pausenende wird gespeichert und überlebt einen Neustart (sofern die Uhrzeit gültig ist).

### Firmware-Update (`<base>/firmware/state`)

```json
{
  "installed_version": "1.0.0", "latest_version": "1.1.0",
  "title": "Smart Garden Firmware",
  "release_url": "https://github.com/pmanstein/smartgarden/releases/tag/v1.1.0",
  "release_summary": "…", "in_progress": false, "update_percentage": null
}
```

Die Firmware fragt `https://api.github.com/repos/pmanstein/smartgarden/releases/latest` beim Start und alle
6 Stunden ab und lädt bei `install` das Release-Asset `smartgarden.bin`.

### OTA von beliebiger URL (`<base>/ota/set`, `<base>/ota/state`)

Für Entwicklung und Tests: Die Firmware lädt ein App-Image (`build/smartgarden.bin`) von einer
`http://`- oder `https://`-URL und startet es. Ohne Versionsprüfung, auch ältere oder gleiche
Versionen werden installiert. Abgelehnt werden Images anderer Projekte (`project_name` ≠ `smartgarden`),
außer die Firmware wurde mit `CONFIG_SG_OTA_MQTT_CHECK_PROJECT=n` gebaut (z. B. für ein Testgerät).

Befehl `<base>/ota/set`, nicht retained, entweder die URL als Text oder JSON:

```json
{"url": "http://192.168.1.10:8070/smartgarden.bin"}
```

* `https://` prüft das Zertifikat gegen das eingebaute CA-Bundle (öffentliche Zertifikate, z. B.
  GitHub oder Let's Encrypt). Selbstsignierte Zertifikate werden abgelehnt, lokal daher `http://`.
* URL höchstens 399 Zeichen. Weiterleitungen (bis 5) werden befolgt.
* Wer auf dieses Topic schreiben darf, kann Firmware installieren: Broker mit Benutzer/Passwort schützen.
  Abschaltbar beim Bauen mit `CONFIG_SG_OTA_MQTT=n`.

Status `<base>/ota/state` (retained, bei jeder Änderung, beim Verbinden und alle 5 % Fortschritt):

```json
{
  "state": "downloading", "progress": 35,
  "version": "1.0.0-4-g1a2b3c4", "elf_sha256": "627478ce75271975",
  "source": "url", "target_version": "1.0.0-5-g9f8e7d6", "error": null
}
```

| Feld | Bedeutung |
|---|---|
| `state` | `idle` (Firmware gültig), `pending` (neue Firmware läuft, noch nicht bestätigt, Rollback möglich), `downloading`, `rebooting` (Image geschrieben, Neustart), `failed` |
| `progress` | 0–100 während `downloading`/`rebooting`, sonst `null` |
| `version`, `elf_sha256` | laufende Firmware (SHA-256 der ELF-Datei, erste 16 Zeichen; identifiziert auch Entwicklungs-Builds mit gleicher Version) |
| `source` | `url` oder `github` (letztes Update seit dem Start), sonst `null` |
| `target_version` | Version des Images, das gerade installiert wird |
| `error` | Grund bei `failed`, z. B. `download failed (ESP_FAIL)`, `wrong project 'xyz'`, `update already running` |

Wird ein Befehl sofort abgelehnt (ungültige URL, Update läuft schon), kommt eine einzelne,
nicht retained Nachricht mit `state` = `failed`. Updates über `<base>/ota/set` zeigen ihren
Fortschritt zusätzlich in `update.smartgarden_firmware` (`in_progress`, `update_percentage`).

Ablauf nach dem Neustart:

1. Die neue Firmware meldet sich mit `state` = `pending` (nur mit neuem Bootloader, also per USB
   geflashten Geräten; bei migrierten Geräten mit altem Bootloader gleich `idle`).
2. Sobald sie 60 s läuft **und** mit MQTT verbunden ist, markiert sie sich als gültig: `idle`.
3. Erreicht sie MQTT nicht innerhalb von 10 Minuten, kehrt der Bootloader zur vorherigen Firmware
   zurück. Stürzt sie ab, ebenso (Bootloader-Rollback bzw. Absturzzähler bei altem Bootloader).

Ein neuer `ota/set`-Befehl, während die Firmware noch `pending` ist, bestätigt sie zuerst
(sie hat den Befehl ja per MQTT empfangen) und installiert dann.

### Mock-Werte (`<base>/mock/set`, nur Mock-Builds)

Nur in Firmware-Builds mit Mock-Treibern (`sdkconfig.defaults.mock`, siehe
[`firmware/README.md`](../firmware/README.md#ohne-sensoren-testen-mock-treiber)). In normalen Builds
wird der Befehl als unbekannt ignoriert. Nicht retained, JSON mit beliebigen dieser Felder:

| Feld | Einheit | Ohne Vorgabe (`"auto"`) |
|---|---|---|
| `temperature` | °C | Tageskurve 19–25 °C, am wärmsten um 15 Uhr |
| `humidity` | % | Tageskurve 70–50 % |
| `water_mm` | mm | `CONFIG_SG_MOCK_WATER_MM` (60) |
| `tds_volts` | V | `CONFIG_SG_MOCK_TDS_MV` (0,9 V ≈ 330 ppm) |

Eine Zahl setzt einen festen Wert, `null` simuliert einen Lesefehler des Sensors, `"auto"` schaltet
zurück auf die Simulation. `reset` (als Text) setzt alle Felder auf `auto`. Danach misst die
Firmware sofort und veröffentlicht `<base>/state`.

```sh
mosquitto_pub -t smartgarden/smartgarden/mock/set -m '{"water_mm": 180, "temperature": 31.5}'
mosquitto_pub -t smartgarden/smartgarden/mock/set -m '{"humidity": null}'   # Sensorfehler
mosquitto_pub -t smartgarden/smartgarden/mock/set -m reset
```

## Hinweise

* Zeitplan: Ist `light_on` < `light_off`, leuchtet das Licht dazwischen; sonst über Mitternacht.
  Gleiche Zeiten = Zeitplan wirkt nicht.
* Die Uhrzeit wird in der RTC (UTC) gehalten. Zeitzone wird im Portal als POSIX-TZ eingestellt
  (Standard `CET-1CEST,M3.5.0,M10.5.0/3`). NTP-Sync beim Verbinden, täglich und per Button.
* Die TDS-Temperaturkompensation nutzt die Lufttemperatur des Klimasensors (ENS210) als Näherung, da kein
  Wassertemperatursensor verbaut ist.
* Richtwerte für Kräuter: EC 1,0–1,6 mS/cm (ca. 500–800 ppm).
