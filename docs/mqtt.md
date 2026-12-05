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

## Hinweise

* Zeitplan: Ist `light_on` < `light_off`, leuchtet das Licht dazwischen; sonst über Mitternacht.
  Gleiche Zeiten = Zeitplan wirkt nicht.
* Die Uhrzeit wird in der RTC (UTC) gehalten. Zeitzone wird im Portal als POSIX-TZ eingestellt
  (Standard `CET-1CEST,M3.5.0,M10.5.0/3`). NTP-Sync beim Verbinden, täglich und per Button.
* Die TDS-Temperaturkompensation nutzt die Lufttemperatur des ENS210 als Näherung, da kein
  Wassertemperatursensor verbaut ist.
* Richtwerte für Kräuter: EC 1,0–1,6 mS/cm (ca. 500–800 ppm).
