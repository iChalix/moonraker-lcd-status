#pragma once
#include "Moonraker.h"

// Oberfläche für 800x480 mit Touch. Alle Funktionen nur aus loop() aufrufen
// (LVGL ist nicht threadsicher).
void uiBegin();
void uiUpdate(const PrinterStatus &status);
void uiLoop();
// Vor jeder Berührung aufrufen. false = nicht weitergeben, sie hat nur das Bild geweckt.
bool uiTouch(bool down);
bool uiWantsSleep();                     // ausgeschaltet, oder Bild aus und Drucker ruht: Schlafmodus
int uiTheme();
const char *uiPrinterName();
void uiBench();                          // nur NET_DEBUG: Seiten zeichnen, Zeiten über USB
int uiLedLevel();                       // Statuslicht in Prozent, 0 = aus
bool uiLightTest(uint32_t &ms);         // LED-Test läuft, seit ms Millisekunden

// In KlipperTablet.ino umgesetzt
void boardSetBrightness(int percent);
void boardSetColors(int contrast, int saturation);   // Prozent, zeichnet danach alles neu
