#pragma once
// ================================================================
//  KlipperTablet – Einstellungen
//  Nur diese Datei musst du anpassen.
// ================================================================

#define DEVICE_NAME       "KlipperTablet"   // so heißt auch das Einrichtungs-WLAN
#define MDNS_NAME         "klippertablet"

// ---- WLAN (optional) -------------------------------------------
// Leer lassen: Beim ersten Start öffnet das Display das WLAN
// "KlipperTablet-XXXX", darüber richtest du dein Heimnetz im Browser ein.
#define WIFI_SSID         ""
#define WIFI_PASSWORD     ""

// ---- Moonraker -------------------------------------------------
// Leer lassen: Das Display sucht Drucker im Netz und bietet sie zur Auswahl an.
#define MOONRAKER_HOST    ""
#define MOONRAKER_PORT    7125
// Nur nötig, wenn das Display nicht in [authorization] trusted_clients steht.
#define MOONRAKER_API_KEY ""
#define POLL_INTERVAL_MS  1000

// Zeitzone der Uhr (POSIX-Format), die Uhrzeit selbst kommt von Moonraker.
#define TIMEZONE          "CET-1CEST,M3.5.0,M10.5.0/3"

// ---- Drucker ---------------------------------------------------
// Ersatzwerte, solange max_temp aus der printer.cfg noch nicht geladen ist
#define MAX_HOTEND_TEMP   260
#define MAX_BED_TEMP      100

#define PREHEAT_PLA_HOTEND   200
#define PREHEAT_PLA_BED       60
#define PREHEAT_PETG_HOTEND  235
#define PREHEAT_PETG_BED      80

#define JOG_FEED_XY       3000    // mm/min
#define JOG_FEED_Z        600     // mm/min

// ---- Bedienung -------------------------------------------------
// Thema: 0 = Standard, 1 = Tron, 2 = Matrix, 3 = Blade Runner, 4 = Cyberpunk,
// 5 = Nostromo, 6 = LCARS, 7 = Synthwave, 8 = JARVIS, 9 = Dune
#define DEFAULT_THEME       0
#define DISPLAY_BRIGHTNESS  80     // Startwert in Prozent (wird danach gespeichert)
// Das 7-Zoll-Display zeigt Farben blass, auch bei voller Signalstärke. Darum kräftige Startwerte.
#define DISPLAY_CONTRAST    200    // Startwert in Prozent, 100 = unverändert (wird danach gespeichert)
#define DISPLAY_SATURATION  250    // Startwert der Farbstärke in Prozent, ebenso
#define DEEP_SLEEP          1      // Startwert: 1 = nach dem Bild auch WLAN und Licht aus, wenn der Drucker ruht
#define SLEEP_MINUTES       5      // Startwert: Bild aus nach so vielen Minuten, 0 = nie
#define TOUCH_DEBUG         0      // 1 = Berührungen über USB ausgeben

// Kamera: Bild im Bereich neben den Seitenknöpfen
#define CAMERA_W            708
#define CAMERA_H            428
#define CAMERA_TIMEOUT_MS   60000  // ohne Berührung schließen
#define CAMERA_INTERVAL_MS  200    // mindestens so lange zwischen zwei Kamerabildern

#ifndef NET_DEBUG
#define NET_DEBUG           0      // 1 = WLAN-Messwerte über USB, dazu Testbefehle (siehe .ino)
#endif
#define UI_PERIOD_MS        15     // so oft wird der Touch gelesen und Geändertes gezeichnet
#define DRAW_ROWS           30     // Zeilen im Zeichenpuffer, je 1,6 KB interner Speicher
// Bildtakt, 14 MHz = 29 Bilder/s. Am Gerät gemessen: Mit 16 MHz kommen die Bilddaten beim
// Zeichnen manchmal zu spät, das Bild flackert dann.
#define LCD_PCLK_HZ         14000000
// Treiberstärke der Bildleitungen, 0 bis 3. Am Gerät gemessen: Vor allem der Takt stört
// das WLAN. Takt 1 und Daten 0 antworten nach 8 ms, ab Takt 2 sind es über 130 ms mit
// Aussetzern. Mit Takt 0 bleibt das Bild schwarz.
#define LCD_DRIVE_CLOCK     1      // Takt und Synchronsignale
#define LCD_DRIVE_DATA      0      // Datenleitungen

// ---- Statuslicht -----------------------------------------------
// WS2812B-Streifen, 16 LEDs hinter 8 Segmenten, Daten an J7 Pin 1.
#define LED_PIN             38
#define LED_COUNT           16
#define LED_BRIGHTNESS      20     // Startwert in Prozent, 0 = aus (wird danach gespeichert)
#define LED_MAX_MA          300    // Obergrenze für den Strom des ganzen Streifens
#define LED_TEST_MS         120000 // LED-Test ohne Berührung von selbst beenden
// Je LED-Paar der Kette: welches Segment es beleuchtet. Die Segmente zählen von vorn
// gesehen im Uhrzeigersinn, 0 ist links ganz unten, 3 links ganz oben, 4 rechts ganz
// oben, 7 rechts ganz unten. In dieser Reihenfolge füllt sie der Fortschritt.
// Kette: rechts oben, links oben, links unten, rechts unten.
#define LED_SEGMENTS        {5, 4, 3, 2, 1, 0, 7, 6}

// ---- Vorschaubilder --------------------------------------------
#define THUMB_BOXES
static constexpr int THUMB_W = 226, THUMB_H = 206;           // Statusseite
static constexpr int FILE_THUMB_W = 196, FILE_THUMB_H = 84;  // Dateiauswahl
static constexpr int BIG_THUMB_D = 432;                      // wird hier nicht genutzt
