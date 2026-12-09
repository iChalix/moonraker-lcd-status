#!/bin/bash
# Firmware der BLE-USB-Bruecke (firmware/ble-usb-bridge, ESP32-S3) bauen,
# flashen und mitlesen.
#
#   scripts/bridge.sh build            im Container mit ESP-IDF uebersetzen
#   scripts/bridge.sh flash [PORT]     ueber die Buchse "UART" (CH343) schreiben
#   scripts/bridge.sh monitor [PORT]   Meldungen der Bruecke anzeigen (Strg+] beendet)
#   scripts/bridge.sh menuconfig       Einstellungen (LED-Pin, Baudrate, ...) aendern
#
# Gebaut wird im Container espressif/idf; die Komponenten (USB-Host-Treiber,
# LED) laedt der Component-Manager beim ersten Bau nach managed_components/.
# Zum Flashen reicht esptool aus .esp-venv, das auch scripts/esp.sh nutzt.
set -eu

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJECT="${ROOT}/firmware/ble-usb-bridge"
IMAGE="docker.io/espressif/idf:v5.5"
ESPTOOL_VENV="${ROOT}/.esp-venv"

COMMAND="${1:-}"

engine() {
    if command -v podman >/dev/null 2>&1; then echo podman
    elif command -v docker >/dev/null 2>&1; then echo docker
    else echo "weder podman noch docker gefunden" >&2; exit 1
    fi
}

idf() {
    local tty=()
    [ -t 0 ] && tty=(-it)
    "$(engine)" run --rm ${tty[@]+"${tty[@]}"} \
        -v "${PROJECT}:/project" -w /project \
        -e IDF_TARGET=esp32s3 \
        -e IDF_COMPONENT_CACHE_PATH=/project/build/.component-cache \
        "$IMAGE" idf.py "$@"
}

find_port() {
    local found=()
    for candidate in /dev/cu.usbserial-* /dev/cu.wchusbserial* /dev/cu.usbmodem* /dev/ttyACM* /dev/ttyUSB*; do
        [ -e "$candidate" ] && found+=("$candidate")
    done
    if [ "${#found[@]}" -ne 1 ]; then
        echo "Port nicht eindeutig (${found[*]:-keiner}). Bitte angeben: scripts/bridge.sh $COMMAND /dev/cu.usbserial-..." >&2
        exit 1
    fi
    echo "${found[0]}"
}

esptool_venv() {
    if [ ! -x "${ESPTOOL_VENV}/bin/esptool" ]; then
        echo "richte esptool ein (${ESPTOOL_VENV})"
        python3 -m venv "$ESPTOOL_VENV"
        "${ESPTOOL_VENV}/bin/pip" install --quiet "esptool>=5,<6"
    fi
}

case "$COMMAND" in
    build)
        idf build
        echo "Firmware: ${PROJECT}/build/ble_usb_bridge.bin"
        ;;
    menuconfig)
        idf menuconfig
        ;;
    flash)
        [ -f "${PROJECT}/build/flash_args" ] || { echo "erst bauen: scripts/bridge.sh build" >&2; exit 1; }
        port="${2:-}"
        [ -n "$port" ] || port="$(find_port)"
        esptool_venv
        cd "${PROJECT}/build"
        "${ESPTOOL_VENV}/bin/esptool" --chip esp32s3 --port "$port" --baud 460800 \
            --before default-reset --after hard-reset write-flash @flash_args
        ;;
    monitor)
        port="${2:-}"
        [ -n "$port" ] || port="$(find_port)"
        esptool_venv
        "${ESPTOOL_VENV}/bin/python" -m serial.tools.miniterm --raw "$port" 115200
        ;;
    *)
        sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'
        exit 2
        ;;
esac
