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
* Für Entwickler: eigene Builds per MQTT-Befehl installieren ([`firmware/README.md`](firmware/README.md#schnell-testen-eigene-builds-per-mqtt-installieren))

## Schritt-für-Schritt: Vom simplePlant-Garten zu Home Assistant

Diese Anleitung ist für Einsteiger gedacht. Du brauchst keine Programmierkenntnisse und kein USB-Kabel,
die neue Firmware wird per Bluetooth aus dem Browser übertragen.

### Was du brauchst

* deinen Smart Garden von simplePlant (am Strom)
* einen Rechner oder ein Android-Handy mit **Chrome oder Edge** und Bluetooth
  (Safari und alle Browser auf iPhone/iPad funktionieren **nicht**)
* ein WLAN mit **2,4 GHz** (reine 5-GHz-Netze erkennt der Garten nicht)
* Home Assistant **2026.5 oder neuer**, auf dem du Apps (früher „Add-ons“) installieren kannst,
  z. B. Home Assistant OS auf einem Raspberry Pi oder Home Assistant Green
* ca. 30–45 Minuten Zeit

> ⚠️ Lies vorher den Hinweis oben: Die Umstellung lässt sich **nicht rückgängig** machen.

### Schritt 1: MQTT-Broker in Home Assistant installieren

Der Garten schickt seine Messwerte über MQTT an Home Assistant. Dafür brauchst du einen
„Broker“ – das ist eine Art Postamt für die Nachrichten. Am einfachsten ist die App **Mosquitto broker**.

1. In Home Assistant **Einstellungen → Apps** öffnen (bei älteren Versionen heißt der Punkt **Add-ons**).
2. Unten rechts auf **App-Store** bzw. **Apps installieren** klicken.
3. Nach **Mosquitto broker** suchen, öffnen und **Installieren** klicken.
4. Nach der Installation **Starten** klicken. Schalte am besten auch **Beim Booten starten**
   und **Watchdog** ein.
5. Ein bis zwei Minuten warten. Im Reiter **Protokoll** sollte kein Fehler stehen.

### Schritt 2: MQTT-Integration einrichten

1. **Einstellungen → Geräte & Dienste** öffnen.
2. Meist erscheint oben schon **Entdeckt: MQTT** (bzw. „Mosquitto broker“). Auf **Hinzufügen**
   bzw. **Konfigurieren** klicken und mit **Absenden** bestätigen.
3. Erscheint nichts: unten rechts **Integration hinzufügen** → nach **MQTT** suchen und die
   angebotene Mosquitto-App auswählen.

Danach steht unter Einstellungen → Geräte & Dienste die Kachel **MQTT**.

### Schritt 3: Einen Benutzer für den Garten anlegen

Der Garten meldet sich mit Benutzername und Passwort beim Broker an. Mosquitto akzeptiert dafür
normale Home-Assistant-Benutzer. Lege dafür einen eigenen Benutzer an, damit du nicht dein
persönliches Passwort im Garten speicherst.

1. **Erweiterten Modus einschalten** (sonst fehlt der Reiter „Benutzer“): Unten links in der
   Seitenleiste auf deinen **Namen** klicken (Profil) und **Erweiterter Modus** aktivieren.
2. **Einstellungen → Personen** öffnen und oben den Reiter **Benutzer** wählen.
3. Unten rechts **Benutzer hinzufügen** klicken und ausfüllen:
   * **Anzeigename:** z. B. `Smart Garden`
   * **Benutzername:** z. B. `smartgarden`
     (nicht `homeassistant` oder `addons`, diese Namen sind für Home Assistant reserviert)
   * **Passwort** und **Passwort bestätigen:** ein neues Passwort, am besten ohne Sonderzeichen
     wie `"` oder `\`, damit beim Abtippen nichts schiefgeht
   * **Kann sich nur aus dem lokalen Netzwerk anmelden:** einschalten
   * **Administrator:** ausgeschaltet lassen
4. **Erstellen** klicken. Benutzername und Passwort notieren, du brauchst sie in Schritt 6.

> Der Benutzer erscheint unter Umständen auch als Person in Home Assistant. Das ist harmlos.

### Schritt 4: IP-Adresse von Home Assistant herausfinden

Der Garten braucht die Adresse von Home Assistant. Trage die **IP-Adresse** ein, nicht
`homeassistant.local`: Die Firmware kann solche `.local`-Namen nicht auflösen.

* **Einstellungen → System → Netzwerk** öffnen. Unter **Netzwerkadapter** steht die
  IPv4-Adresse, z. B. `192.168.1.20` (ohne das `/24` am Ende).
* Tipp: Gib Home Assistant in deinem Router eine feste IP-Adresse, sonst verliert der Garten
  die Verbindung, wenn sich die Adresse irgendwann ändert.

### Schritt 5: Community-Firmware per Update-Webseite installieren

1. Falls die **simplePlant-App** auf einem Handy noch mit dem Garten verbunden ist: App schließen
   oder Bluetooth am Handy ausschalten. Der Garten kann immer nur mit einem Gerät verbunden sein.
2. In Chrome oder Edge die Update-Webseite öffnen:
   **<https://pmanstein.github.io/smartgarden/>**
3. Rechner bzw. Handy in **1–2 m Abstand** zum Garten stellen.
4. Die Webseite führt dich durch die Schritte:
   1. Hinweise lesen und das Kästchen „Ich habe verstanden …“ anhaken.
   2. **Neueste Firmware verwenden** wählen.
   3. **Garten suchen** klicken und im Fenster des Browsers deinen Garten auswählen. Er heißt
      `smartGarten` mit sechs Zeichen dahinter, z. B. `smartGarten3FA21C`. Taucht er nicht auf:
      **Alle Bluetooth-Geräte anzeigen** anklicken.
   4. **Update starten** klicken und die Rückfrage bestätigen.
5. Das Update dauert **2 bis 15 Minuten**. Das Browserfenster offen lassen und darauf achten,
   dass der Rechner nicht in den Ruhezustand geht.
6. Bricht die Übertragung ab, ist nichts kaputt: Die alte Firmware bleibt aktiv. Einfach erneut
   versuchen, bei wiederholten Abbrüchen mit **Sicherer Modus**.

Technische Details zur Webseite stehen in [`updater/README.md`](updater/README.md).

### Schritt 6: Garten einrichten (WLAN und MQTT)

Nach dem Update startet der Garten neu und öffnet ein eigenes, offenes WLAN.

1. Mit dem Handy oder Laptop das WLAN **`SmartGarden-XXXX`** auswählen (XXXX sind vier Zeichen,
   die bei jedem Garten anders sind). Ein Passwort ist nicht nötig.
2. Die Einrichtungsseite öffnet sich meist automatisch. Falls nicht: im Browser
   **<http://192.168.4.1>** aufrufen. Fragt das Handy, ob es im WLAN „ohne Internet“ bleiben soll,
   mit **Ja** bzw. **Verbunden bleiben** antworten.
3. Felder ausfüllen:

   | Feld | Was eintragen |
   |---|---|
   | **Netzwerk** | dein WLAN (mit **Netzwerke suchen** auswählen, nur 2,4 GHz) |
   | **Passwort** | WLAN-Passwort |
   | **Server (IP oder Name)** | IP-Adresse von Home Assistant aus Schritt 4, z. B. `192.168.1.20` |
   | **Port** | `1883` lassen |
   | **Benutzer** / **Passwort** | der MQTT-Benutzer aus Schritt 3 |
   | **Name** | leer lassen (= `smartgarden`). Nur bei mehreren Gärten einen eigenen Namen wählen, z. B. `smartgarden_kueche`. |
   | **Zeitzone** | z. B. „Mitteleuropa (Berlin, Wien, Zürich)“ |
   | **Discovery-Präfix** | leer lassen (= `homeassistant`) |

4. **Speichern**. Der Garten startet neu, das Einrichtungs-WLAN verschwindet und dein Handy
   wechselt zurück in dein normales WLAN.

Klappt die Verbindung nicht (z. B. Passwort vertippt), erscheint das WLAN `SmartGarden-XXXX`
nach etwa **3 Minuten** wieder und du kannst die Angaben korrigieren. Später erreichst du die
Einrichtungsseite auch im Heimnetz unter `http://<IP des Gartens>/`.
Mehr zur Einrichtung: [`firmware/README.md`](firmware/README.md#einrichtung).

### Schritt 7: Prüfen, ob der Garten in Home Assistant angekommen ist

Dank **MQTT Auto Discovery** legt Home Assistant das Gerät und alle Sensoren selbst an.

1. **Einstellungen → Geräte & Dienste → MQTT** öffnen.
2. Unter **Geräte** sollte nach höchstens einer Minute **Smart Garden** stehen.
3. Gerät öffnen: Temperatur, Luftfeuchte, Wasserabstand, TDS/EC und das Licht sollten Werte zeigen.
   Schalte testweise das Licht an und aus.

**Kein Gerät zu sehen?**

* **Discovery eingeschaltet?** Einstellungen → Geräte & Dienste → MQTT → ⋮ bzw. Zahnrad →
  **MQTT-Optionen**: „Discovery aktivieren“ muss eingeschaltet und das Präfix `homeassistant` sein.
* **Kommt überhaupt etwas an?** In der MQTT-Kachel → **Konfigurieren** → unter
  „Auf ein Topic hören“ `smartgarden/#` eintragen und **Zuhören starten**. Erscheinen
  Nachrichten, ist der Garten verbunden.
* **Anmeldung abgelehnt?** In der Mosquitto-App im Reiter **Protokoll** nach dem Benutzernamen
  suchen. Steht dort „not authorised“, stimmen Benutzer oder Passwort nicht → Schritt 6 wiederholen.
* **Garten nicht im WLAN?** Erscheint wieder `SmartGarden-XXXX`, hat er dein WLAN nicht gefunden
  (5-GHz-Netz? Passwort?).

### Schritt 8: Dashboard und Package installieren

Jetzt fehlt nur noch die fertige Oberfläche mit Füllstand in Litern, EC-Bewertung,
Nachfüll-Hinweis und Kalibrier-Assistent. Wie du Package und Dashboard einbindest und den
Füllstand kalibrierst, steht in [`homeassistant/README.md`](homeassistant/README.md):

* [Package einbinden](homeassistant/README.md#12-package-einbinden)
* [Dashboard anlegen](homeassistant/README.md#13-dashboard-anlegen)
* [Füllstand kalibrieren](homeassistant/README.md#2-füllstand-kalibrieren-7-l-gn-behälter)

### Später: Firmware-Updates

Neue Versionen der Community-Firmware installierst du direkt in Home Assistant: Sobald ein Update
verfügbar ist, erscheint es unter **Einstellungen → Updates** bzw. auf der Geräteseite des Gartens.
Die Update-Webseite brauchst du dafür nicht mehr. Details: [`firmware/README.md`](firmware/README.md#firmware-updates-ota).

### Mehrere Gärten

Jeden Garten wie oben umstellen und in Schritt 6 jeweils einen eigenen **Namen** vergeben
(z. B. `smartgarden_kueche`, `smartgarden_wohnzimmer`). Wie du Package und Dashboard dann anpasst, steht in
[`homeassistant/README.md`, Abschnitt 1.4](homeassistant/README.md#14-anderer-gerätename--mehrere-gärten).
