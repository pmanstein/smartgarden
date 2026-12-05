# Web-Updater

Webseite (GitHub Pages), die die Community-Firmware per **Web Bluetooth** auf einen
simplePlant Smart Garden mit Original-Firmware überträgt. Funktioniert in Chrome und Edge
(Desktop und Android), nicht in Safari/iOS.

* `ota.js` – BLE-OTA-Protokoll der simplePlant-Firmware (ohne Browser-Abhängigkeiten)
* `app.js`, `index.html`, `style.css` – Oberfläche
* `test/` – Tests gegen eine Nachbildung des Gartens: `node --test updater/test/*.mjs`

Der Workflow `.github/workflows/updater.yml` legt `smartgarden.bin` aus dem neuesten
Release unter `firmware/` neben die Seite (GitHub-Release-Downloads sind per CORS nicht
direkt aus dem Browser ladbar) und veröffentlicht alles auf GitHub Pages.
Einmalig nötig: *Settings → Pages → Source: GitHub Actions*.

## Protokoll

Service `71d7fe50-a841-4c27-9a80-5307bee17c2a`, Schreiben auf `b9544010-…` (OTA_RX),
Antworten als Notify auf `b9544011-…` (OTA_STATUS). Zahlen big endian.

| Richtung | Bytes | Bedeutung |
|---|---|---|
| → | `FD` | halbfertiges Update verwerfen (auch zum Ermitteln der Paketgröße genutzt) |
| → | `FF mtu(2) parts(2) size(4)` | Update starten |
| ← | `AA 00` / `0F err` | bereit / Fehler (Arduino `Update.getError()`) |
| → | `FB idx data…` | Daten, werden sofort geschrieben |
| → | `FC part(2) len(2)` | Teil (16 KB) abgeschlossen |
| ← | `F1 next(2)` / `F2 parts(2)` | nächsten Teil senden / alles empfangen |
| ← | `0F err` | Ergebnis der Image-Prüfung, `00` = Erfolg, danach Neustart |
