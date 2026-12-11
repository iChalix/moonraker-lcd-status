/*
 * BLE-USB-Bruecke: gemeinsame Schnittstellen der Firmware-Teile.
 *
 * Jeder Arduino (CH34x am USB-Host des S3) bekommt einen "Slot". Die Bruecke
 * hat eine BLE-Verbindung zum Pi, darin pro Slot eigene Merkmale - so nutzt
 * jeder Dienst am Pi seinen Arduino, ohne den anderen zu stoeren.
 *
 *   Slot 0: Arduino direkt am S3 oder an Hub-Port 1, 3, ...
 *   Slot 1: Arduino an Hub-Port 2, 4, ...
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define BRIDGE_SLOTS 2

/* ---- USB-Seite (usb_side.c) ---- */

void usb_side_start(void);

/** Haengt an diesem Slot gerade ein geoeffneter Arduino? */
bool usb_slot_present(int slot);

/** Daten zum Arduino; puffert, blockiert nicht. Ohne Arduino verworfen. */
void usb_slot_write(int slot, const uint8_t *data, size_t len);

/** Baudrate merken und, falls verbunden, sofort setzen. */
esp_err_t usb_slot_set_baud(int slot, uint32_t baud);

/** DTR/RTS setzen (true = aktiv). Aktives DTR setzt einen Nano zurueck. */
esp_err_t usb_slot_set_lines(int slot, bool dtr, bool rts);

/** Nano zuruecksetzen: DTR kurz aktiv (asynchron). */
void usb_slot_reset(int slot);

/** Zustand als Text, z. B. "usb=1 baud=57600 vid=1a86 pid=7523". */
void usb_slot_describe(int slot, char *buf, size_t len);

/* ---- BLE-Seite (ble_side.c) ---- */

void ble_side_start(void);

/** Ist ein Pi mit der BLE-Identitaet dieses Slots verbunden? */
bool ble_slot_connected(int slot);

/** Vom USB-Empfang aufgerufen: Daten an den verbundenen Pi weiterreichen. */
void ble_side_from_usb(int slot, const uint8_t *data, size_t len);

/** Vom USB-Teil aufgerufen, wenn ein Arduino kommt oder geht. */
void ble_side_usb_changed(int slot);

/** Alle Kopplungen loeschen (langer Druck auf BOOT). */
void ble_side_forget_bonds(void);

/** Duerfen sich gerade neue Geraete koppeln? */
bool ble_side_pairing_allowed(void);

/* ---- Status-LED und BOOT-Taste (status.c) ---- */

void status_start(void);

/** Zustand hat sich geaendert, LED neu setzen. */
void status_changed(void);

/** Laeuft gerade das Kopplungsfenster (kurzer Druck auf BOOT)? */
bool status_pairing_window(void);
