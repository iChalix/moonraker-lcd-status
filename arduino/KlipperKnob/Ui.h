#pragma once
#include "Moonraker.h"
#include "Zoom.h"

// Oberfläche und Menülogik. Alle Funktionen nur aus loop() aufrufen
// (LVGL ist nicht threadsicher).
void uiBegin();
void uiRotate(int detents);      // + im Uhrzeigersinn
void uiPress();                  // kurzer Druck auf den Knopf
void uiTap(int x, int y);        // kurz angetippt, Position im Bild (0 bis 479)
void uiLongPress();              // langer Druck = zurück
void uiUpdate(const PrinterStatus &status);
void uiLoop();

// In KlipperKnob.ino umgesetzt
void boardSetBrightness(int percent);
void boardSetRotation(int degrees);             // Bild im Uhrzeigersinn drehen, danach alles neu zeichnen
// Zoomt ein Bild an LVGL vorbei und kehrt danach zurück. Den Bildschirm danach neu laden.
void boardZoom(const ZoomImage &image, const ZoomPlace &from, const ZoomPlace &to, uint32_t ms);
// Anzahl der LEDs am Streifen; mark = die letzte leuchtet beim Einstellen weiß
void boardSetLedCount(int count, bool mark);
void boardSetLeds(uint32_t rgb, int percent);   // Gehäuselicht, 0 = aus
