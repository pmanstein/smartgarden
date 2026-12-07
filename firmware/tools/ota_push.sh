#!/usr/bin/env bash
# Install a locally built firmware on a Smart Garden via MQTT.
#
#   tools/ota_push.sh            # build/smartgarden.bin bereitstellen und installieren
#   tools/ota_push.sh --build    # vorher idf.py build ausführen
#   tools/ota_push.sh --url http://192.168.1.20:8123/local/smartgarden.bin
#
# Serves the .bin with a temporary HTTP server on this computer, publishes the URL to
# smartgarden/<name>/ota/set and follows smartgarden/<name>/ota/state until the new
# firmware has started. Needs mosquitto_pub/mosquitto_sub and python3.
#
# Settings come from environment variables or tools/ota.env (not in git):
#   SG_MQTT_HOST  broker (required), e.g. 192.168.1.20
#   SG_MQTT_PORT  default 1883
#   SG_MQTT_USER / SG_MQTT_PASS
#   SG_NAME       device name, default smartgarden
#   SG_HTTP_PORT  port of the temporary web server, default 8070
#   SG_HOST_IP    IP of this computer as seen by the garden (default: detected)
set -euo pipefail

TOOLS_DIR=$(cd "$(dirname "$0")" && pwd)
FW_DIR=$(dirname "$TOOLS_DIR")
[ -f "$TOOLS_DIR/ota.env" ] && . "$TOOLS_DIR/ota.env"

BIN="$FW_DIR/build/smartgarden.bin"
URL=""
BUILD=0
WAIT_VALID=0
ANY_PROJECT=0
TIMEOUT=300

usage() {
    sed -n '2,19p' "$0" | sed 's/^# \{0,1\}//'
    cat <<'EOF'

Optionen:
  -b, --build        vorher "idf.py build" im Ordner firmware/ ausführen
  --bin DATEI        anderes App-Image statt build/smartgarden.bin
  --url URL          Datei liegt schon auf einem Webserver (z.B. Home Assistant /local/),
                     nur den Befehl senden
  -n, --name NAME    Gerätename (SG_NAME)
  -H, --host HOST    MQTT-Broker (SG_MQTT_HOST)
  --any-project      auch Images anderer Projekte senden (Gerät mit CONFIG_SG_OTA_MQTT_CHECK_PROJECT=n)
  --wait-valid       warten, bis die neue Firmware als gültig markiert ist (ca. 60 s)
  -t, --timeout SEK  Gesamtzeit bis zum Abbruch (Standard 300)
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        -b|--build) BUILD=1 ;;
        --bin) BIN="$2"; shift ;;
        --url) URL="$2"; shift ;;
        -n|--name) SG_NAME="$2"; shift ;;
        -H|--host) SG_MQTT_HOST="$2"; shift ;;
        --wait-valid) WAIT_VALID=1 ;;
        --any-project) ANY_PROJECT=1 ;;
        -t|--timeout) TIMEOUT="$2"; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unbekannte Option: $1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done

die() { echo "Fehler: $*" >&2; exit 1; }

: "${SG_MQTT_HOST:?SG_MQTT_HOST fehlt (Umgebungsvariable, -H oder tools/ota.env)}"
SG_MQTT_PORT=${SG_MQTT_PORT:-1883}
SG_NAME=${SG_NAME:-smartgarden}
SG_HTTP_PORT=${SG_HTTP_PORT:-8070}
BASE="smartgarden/$SG_NAME"

for c in mosquitto_pub mosquitto_sub python3; do
    command -v "$c" >/dev/null || die "$c nicht gefunden (macOS: brew install mosquitto, Debian/Ubuntu: apt install mosquitto-clients)"
done

MQ=(-h "$SG_MQTT_HOST" -p "$SG_MQTT_PORT")
[ -n "${SG_MQTT_USER:-}" ] && MQ+=(-u "$SG_MQTT_USER")
[ -n "${SG_MQTT_PASS:-}" ] && MQ+=(-P "$SG_MQTT_PASS")

if [ "$BUILD" = 1 ]; then
    command -v idf.py >/dev/null || die "idf.py nicht gefunden: vorher ESP-IDF aktivieren (. \$IDF_PATH/export.sh)"
    (cd "$FW_DIR" && idf.py build)
fi

TMP=$(mktemp -d)
SERVER_PID=""
SUB_PID=""
cleanup() {
    [ -n "$SUB_PID" ] && kill "$SUB_PID" 2>/dev/null || true
    [ -n "$SERVER_PID" ] && kill "$SERVER_PID" 2>/dev/null || true
    rm -rf "$TMP"
}
trap cleanup EXIT INT TERM

EXPECT_SHA=""
if [ -z "$URL" ]; then
    [ -f "$BIN" ] || die "$BIN fehlt, zuerst bauen (idf.py build oder --build)"
    # App description of an ESP-IDF image: version at byte 48, project at 80, ELF SHA-256 at 176
    read -r MAGIC VERSION PROJECT EXPECT_SHA < <(python3 -I - "$BIN" <<'EOF'
import sys
d = open(sys.argv[1], 'rb').read(256)
s = lambda a, b: d[a:b].split(b'\0')[0].decode(errors='replace') or '-'
print(d[32:36].hex(), s(48, 80), s(80, 112), d[176:184].hex())
EOF
    )
    [ "$MAGIC" = "3254cdab" ] || die "$BIN ist kein ESP-IDF-App-Image"
    [ "$PROJECT" = "smartgarden" ] || [ "$ANY_PROJECT" = 1 ] || die "$BIN gehört zum Projekt '$PROJECT', nicht smartgarden (--any-project erlaubt das)"
    echo "Firmware: $VERSION (ELF $EXPECT_SHA), $(wc -c < "$BIN" | tr -d ' ') Bytes"

    HOST_IP=${SG_HOST_IP:-$(python3 -I - "$SG_MQTT_HOST" "$SG_MQTT_PORT" <<'EOF'
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.connect((sys.argv[1], int(sys.argv[2])))  # no packet is sent, only picks the route
print(s.getsockname()[0])
EOF
    )}
    NAME="smartgarden-$EXPECT_SHA.bin"
    cp "$BIN" "$TMP/$NAME"
    python3 -m http.server "$SG_HTTP_PORT" --bind 0.0.0.0 --directory "$TMP" >"$TMP/http.log" 2>&1 &
    SERVER_PID=$!
    sleep 1
    kill -0 "$SERVER_PID" 2>/dev/null || die "Webserver startet nicht auf Port $SG_HTTP_PORT: $(cat "$TMP/http.log")"
    URL="http://$HOST_IP:$SG_HTTP_PORT/$NAME"
fi

# Follow the status. -R: ignore the retained message from before this update.
mkfifo "$TMP/state"
mosquitto_sub "${MQ[@]}" -R -t "$BASE/ota/state" >"$TMP/state" 2>"$TMP/sub.log" &
SUB_PID=$!
exec 3<"$TMP/state"
sleep 0.5
kill -0 "$SUB_PID" 2>/dev/null || die "MQTT-Verbindung fehlgeschlagen: $(cat "$TMP/sub.log")"

echo "Sende $URL an $BASE/ota/set"
mosquitto_pub "${MQ[@]}" -q 1 -t "$BASE/ota/set" -m "{\"url\":\"$URL\"}"

field() { python3 -I -c 'import json,sys
v = json.loads(sys.argv[1]).get(sys.argv[2])
print("" if v is None else v)' "$1" "$2" 2>/dev/null || true; }

start=$SECONDS
answered=0
rebooted=0
last_pct=""
while :; do
    left=$((TIMEOUT - (SECONDS - start)))
    # The device answers within seconds; if not, it is offline or runs a firmware without MQTT OTA.
    [ "$answered" = 0 ] && [ $((SECONDS - start)) -lt 20 ] && left=$((20 - (SECONDS - start)))
    if [ "$left" -le 0 ] || ! read -r -t "$left" line <&3; then
        if [ "$answered" = 0 ]; then
            die "keine Antwort von $BASE. Ist der Garten online und läuft schon eine Firmware mit OTA per MQTT?"
        fi
        die "Zeitüberschreitung nach $TIMEOUT s"
    fi
    answered=1
    state=$(field "$line" state)
    case "$state" in
        downloading)
            pct=$(field "$line" progress)
            if [ "$pct" != "$last_pct" ]; then
                echo "  Download ${pct:-0} %"
                last_pct=$pct
            fi
            ;;
        rebooting)
            echo "  Image geschrieben, Garten startet neu ..."
            rebooted=1
            # the image has been downloaded, the web server is no longer needed
            [ -n "$SERVER_PID" ] && kill "$SERVER_PID" 2>/dev/null || true
            SERVER_PID=""
            ;;
        failed)
            die "Update fehlgeschlagen: $(field "$line" error)"
            ;;
        pending|idle)
            [ "$rebooted" = 1 ] || continue   # status change of the old firmware
            version=$(field "$line" version)
            sha=$(field "$line" elf_sha256)
            if [ -n "$EXPECT_SHA" ] && [ "${sha:0:16}" != "$EXPECT_SHA" ]; then
                die "Garten läuft mit $version (ELF $sha) statt der neuen Firmware: Rollback?"
            fi
            if [ "$state" = pending ] && [ "$WAIT_VALID" = 1 ]; then
                echo "  $version läuft, warte auf Validierung (60 s nach MQTT-Verbindung) ..."
                continue
            fi
            echo "Fertig: $version läuft (ELF $sha)."
            [ "$state" = pending ] && echo "  Wird nach 60 s mit MQTT-Verbindung als gültig markiert, sonst Rollback."
            exit 0
            ;;
    esac
done
