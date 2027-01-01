#pragma once
// ================================================================
//  KlipperKnob – Einstellungen
//  Nur diese Datei musst du anpassen.
// ================================================================

// ---- WLAN (optional) -------------------------------------------
// Leer lassen: Beim ersten Start öffnet das Display das WLAN
// "KlipperKnob-XXXX", darüber richtest du dein Heimnetz im Browser ein.
// Im Display gespeicherte Daten haben immer Vorrang vor diesen Werten.
#define WIFI_SSID         ""
#define WIFI_PASSWORD     ""

// ---- Moonraker -------------------------------------------------
// Leer lassen: Das Display sucht Drucker im Netz und bietet sie zur Auswahl an.
// Eine im Display getroffene Auswahl hat Vorrang vor diesem Wert.
#define MOONRAKER_HOST    ""
#define MOONRAKER_PORT    7125
// Nur nötig, wenn das Display nicht in [authorization] trusted_clients
// steht. Den Schlüssel zeigt Mainsail/Fluidd unter "API Key".
#define MOONRAKER_API_KEY ""

// Wie oft der Druckerstatus abgefragt wird.
#define POLL_INTERVAL_MS  1000

// Zeitzone der Uhr (POSIX-Format). Vorgabe: Deutschland mit Sommerzeit.
// Die Uhrzeit selbst kommt von Moonraker, ein Zeitserver ist nicht nötig.
#define TIMEZONE          "CET-1CEST,M3.5.0,M10.5.0/3"

// ---- Drucker (Anycubic i3 Mega) --------------------------------
// Obergrenzen im Menü. Klipper prüft zusätzlich max_temp aus printer.cfg.
#define MAX_HOTEND_TEMP   260
#define MAX_BED_TEMP      100

#define PREHEAT_PLA_HOTEND   200
#define PREHEAT_PLA_BED       60
#define PREHEAT_PETG_HOTEND  235
#define PREHEAT_PETG_BED      80

// Schrittweiten pro Rastung des Drehknopfs
#define JOG_STEP_XY       1.0f    // mm
#define JOG_STEP_Z        0.1f    // mm
#define JOG_FEED_XY       3000    // mm/min
#define JOG_FEED_Z        600     // mm/min
#define BABYSTEP_MM       0.01f   // Z-Offset während des Drucks

// ---- Bedienung -------------------------------------------------
// Hintergrund, solange für einen Drucker keiner gewählt ist (Menü System):
// 0 = Schwarz, 1 = Verlauf, 2 = Waben, 3 = Hoehenlinien
#define DEFAULT_BACKGROUND  2
// Thema, solange keins gewählt ist: 0 = Standard, 1 = Tron, 2 = Matrix, 3 = Blade Runner,
// 4 = Cyberpunk, 5 = Nostromo, 6 = LCARS, 7 = Synthwave, 8 = JARVIS, 9 = Dune
#define DEFAULT_THEME       0
#define DISPLAY_BRIGHTNESS  80     // Startwert in Prozent (wird danach gespeichert)
#define DISPLAY_ROTATION    0      // Startwert: Bild um 0 bis 359 Grad drehen (wird danach gespeichert)
// Gehäuselicht: WS2812B-Streifen am UART-Stecker (GND, 5V, RX -> DIN), leuchtet in der
// Farbe des Themas.
#define LED_COUNT           21     // Startwert, 0 = kein Streifen (wird danach gespeichert)
#define LED_COUNT_MAX       60     // so viele lassen sich im Menü einstellen
#define LED_PIN             44     // RX am UART-Stecker
#define LED_BRIGHTNESS      50     // Startwert in Prozent (wird danach gespeichert)
#define LED_MAX_MA          200    // Obergrenze für den Strom des ganzen Streifens
#define ENCODER_REVERSE     0      // auf 1 setzen, falls die Drehrichtung falsch ist
#define ENCODER_FLANKS      2      // Flanken pro Rastung: 2 (gemessen am 2,1"-Board) oder 4
#define ENCODER_DEBUG       0      // 1 = Drehgeber-Signale über USB ausgeben (115200 Baud)
#define TOUCH_DEBUG         0      // 1 = Berührungen über USB ausgeben
#ifndef ZOOM_DEBUG
#define ZOOM_DEBUG          0      // 1 = nach dem Start den Zoom messen und über USB ausgeben
#endif
#define LONG_PRESS_MS       700    // langer Druck = zurück
#define MENU_TIMEOUT_MS     30000  // ohne Eingabe zurück zur Statusanzeige
#define CAMERA_TIMEOUT_MS   300000 // Kamera ohne Eingabe schliessen
#define UPDATE_TIMEOUT_MS   600000 // WLAN-Update ohne Übertragung schliessen
#define CAMERA_INTERVAL_MS  200    // mindestens so lange zwischen zwei Kamerabildern
#define LIVE_SEND_MS        200    // Live-Befehle (Bewegen, Z-Offset) bündeln
