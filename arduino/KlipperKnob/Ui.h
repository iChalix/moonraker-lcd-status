#pragma once
#include "Moonraker.h"

// Oberfläche und Menülogik. Alle Funktionen nur aus loop() aufrufen
// (LVGL ist nicht threadsicher).
void uiBegin();
void uiRotate(int detents);      // + im Uhrzeigersinn
void uiPress();                  // kurzer Druck (Knopf oder Tippen)
void uiLongPress();              // langer Druck = zurück
void uiUpdate(const PrinterStatus &status);
void uiLoop();

// In KlipperKnob.ino umgesetzt
void boardSetBrightness(int percent);
void boardSetRotation(int degrees);             // Bild im Uhrzeigersinn drehen, danach alles neu zeichnen
// Anzahl der LEDs am Streifen; mark = die letzte leuchtet beim Einstellen weiß
void boardSetLedCount(int count, bool mark);
void boardSetLeds(uint32_t rgb, int percent);   // Gehäuselicht, 0 = aus
