#!/bin/bash
# ESP8266-Bruecke (arduino/MoonrakerLcdBridge) bauen und flashen.
#
#   scripts/esp.sh build [BOARD]          im Container uebersetzen (podman oder docker)
#   scripts/esp.sh flash [BOARD] [PORT]   mit esptool auf den angesteckten ESP schreiben
#
# BOARD: d1_mini_pro (Standard) oder d1_mini. PORT: z. B. /dev/cu.usbserial-0001,
# ohne Angabe wird ein einzelner USB-Seriell-Port gesucht.
#
# Warum ein Container: Den ESP8266-Compiler gibt es fuer macOS nur als
# Intel-Programm (braucht Rosetta), fuer Linux aber auch nativ fuer ARM und x86.
# Zum Flashen reicht esptool (Python), das ueberall nativ laeuft.
set -eu

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SKETCH_DIR="${ROOT}/arduino/MoonrakerLcdBridge"
IMAGE="docker.io/library/python:3.12-slim"
VOLUME="moonraker-lcd-esp"
CLI_VERSION="1.1.1"
CORE="esp8266:esp8266@3.1.2"
CORE_URL="https://arduino.esp8266.com/stable/package_esp8266com_index.json"
ESPTOOL_VENV="${ROOT}/.esp-venv"

COMMAND="${1:-}"
BOARD="${2:-d1_mini_pro}"
case "$BOARD" in
    d1_mini_pro|d1_mini) ;;
    *) echo "unbekanntes Board: $BOARD (d1_mini_pro oder d1_mini)" >&2; exit 2 ;;
esac
OUT="${SKETCH_DIR}/build/${BOARD}"
FIRMWARE="${OUT}/MoonrakerLcdBridge.ino.bin"

engine() {
    if command -v podman >/dev/null 2>&1; then echo podman
    elif command -v docker >/dev/null 2>&1; then echo docker
    else echo "weder podman noch docker gefunden" >&2; exit 1
    fi
}

build() {
    mkdir -p "$OUT"
    # Werkzeuge und Core liegen im Volume und werden nur beim ersten Mal geladen.
    "$(engine)" run --rm \
        -v "${VOLUME}:/data" \
        -v "${SKETCH_DIR}:/sketch/MoonrakerLcdBridge:ro" \
        -v "${OUT}:/out" \
        -e CLI_VERSION="$CLI_VERSION" -e CORE="$CORE" -e CORE_URL="$CORE_URL" -e BOARD="$BOARD" \
        "$IMAGE" sh -eu -c '
            export ARDUINO_DIRECTORIES_DATA=/data/arduino15 \
                   ARDUINO_DIRECTORIES_DOWNLOADS=/data/staging \
                   ARDUINO_DIRECTORIES_USER=/data/user
            CLI=/data/bin/arduino-cli-$CLI_VERSION
            if [ ! -x "$CLI" ]; then
                case "$(uname -m)" in
                    aarch64|arm64) ARCH=ARM64 ;;
                    x86_64) ARCH=64bit ;;
                    *) echo "Architektur $(uname -m) nicht unterstuetzt" >&2; exit 1 ;;
                esac
                echo "lade arduino-cli $CLI_VERSION ($ARCH)"
                mkdir -p /data/bin
                python3 -c "import io,sys,tarfile,urllib.request
url = \"https://downloads.arduino.cc/arduino-cli/arduino-cli_%s_Linux_%s.tar.gz\" % (sys.argv[1], sys.argv[2])
data = urllib.request.urlopen(url).read()
member = tarfile.open(fileobj=io.BytesIO(data)).extractfile(\"arduino-cli\").read()
open(sys.argv[3], \"wb\").write(member)" "$CLI_VERSION" "$ARCH" "$CLI"
                chmod +x "$CLI"
            fi
            if ! "$CLI" core list 2>/dev/null | grep -q "^${CORE%@*} *${CORE#*@}"; then
                echo "lade $CORE"
                "$CLI" core update-index --additional-urls "$CORE_URL" >/dev/null
                "$CLI" core install "$CORE" --additional-urls "$CORE_URL"
            fi
            "$CLI" compile --fqbn "esp8266:esp8266:$BOARD" --warnings all \
                --build-path /tmp/build --output-dir /out /sketch/MoonrakerLcdBridge
        '
    echo "Firmware: ${FIRMWARE}"
}

find_port() {
    local ports=()
    for candidate in /dev/cu.usbserial-* /dev/cu.SLAB_USBtoUART* /dev/cu.wchusbserial* /dev/ttyUSB*; do
        [ -e "$candidate" ] && ports+=("$candidate")
    done
    if [ "${#ports[@]}" -ne 1 ]; then
        echo "Port nicht eindeutig (${#ports[@]} gefunden: ${ports[*]:-keiner})." >&2
        echo "Bitte angeben: scripts/esp.sh flash ${BOARD} /dev/cu.usbserial-..." >&2
        exit 1
    fi
    echo "${ports[0]}"
}

flash() {
    if [ ! -f "$FIRMWARE" ]; then
        echo "Keine Firmware fuer ${BOARD} - erst: scripts/esp.sh build ${BOARD}" >&2
        exit 1
    fi
    local port="${3:-}"
    [ -n "$port" ] || port="$(find_port)"
    if [ ! -x "${ESPTOOL_VENV}/bin/esptool.py" ] && [ ! -x "${ESPTOOL_VENV}/bin/esptool" ]; then
        echo "richte esptool ein (${ESPTOOL_VENV})"
        python3 -m venv "$ESPTOOL_VENV"
        "${ESPTOOL_VENV}/bin/pip" install --quiet "esptool>=5,<6"
    fi
    local tool="${ESPTOOL_VENV}/bin/esptool"
    [ -x "$tool" ] || tool="${ESPTOOL_VENV}/bin/esptool.py"
    "$tool" --chip esp8266 --port "$port" --baud 460800 write-flash 0x0 "$FIRMWARE"
}

case "$COMMAND" in
    build) build ;;
    flash) flash "$@" ;;
    *) sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
