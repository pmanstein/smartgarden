# Smart Garden – Community-Firmware

Freie Firmware und Home-Assistant-Vorlage für den hydroponischen **Smart Garden von simplePlant**.
Da es den Hersteller nicht mehr gibt, ersetzt dieses Projekt die ursprüngliche App:
Der Garten verbindet sich mit deinem WLAN und wird über MQTT direkt in Home Assistant eingebunden.

> ⚠️ **Es gibt kein Zurück.** Die Original-Firmware von simplePlant ist nicht öffentlich verfügbar.
> Wer die Community-Firmware installiert, kann nicht mehr zur App von simplePlant zurückwechseln.

## Inhalt

| Ordner | Inhalt |
|---|---|
| [`firmware/`](firmware/) | ESP-IDF-Firmware für den ESP32-WROVER-E |
| [`homeassistant/`](homeassistant/) | Dashboard-Vorlage und Paket für Home Assistant |
| [`docs/mqtt.md`](docs/mqtt.md) | MQTT-Topics und Entities (Schnittstelle Firmware ↔ Home Assistant) |

## Funktionen

* Einrichtung über ein offenes WLAN `SmartGarden-XXXX` mit Einrichtungsseite (Captive Portal)
* Home Assistant MQTT Auto Discovery: alle Sensoren und Bedienelemente erscheinen automatisch
* Luft-Temperatur und -Feuchte (ENS210), Wasserstand (VL6180X), TDS/EC
* LED-Licht mit Helligkeit in %, Zeitplan (an/aus) mit Echtzeituhr (MCP7940), Lichtpause („2 Stunden aus“)
* Zeit-Synchronisation per NTP
* Firmware-Updates direkt aus GitHub Releases, installierbar aus Home Assistant
