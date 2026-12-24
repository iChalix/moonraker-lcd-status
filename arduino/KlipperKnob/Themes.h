#pragma once
// Themen: Farben, Formen und Hintergrund der Oberfläche.

#include <stdint.h>
#include "Background.h"

struct Theme {
  const char *name;
  int background;       // eigenes Hintergrundbild, solange keins gewählt ist
  uint32_t bg, text, dim;
  uint32_t onColor;     // Schrift auf farbigen Flächen
  uint32_t ring;        // leere Ringe, Rahmen nicht gewählter Kreise
  uint32_t accent, ok, warn, err, hot, bed;
  uint32_t node, nodeSel;   // Füllung der Kreise
  int radius;           // Ecken der Kreise, 100 = rund
  int ringWidth;        // Ring am Rand der Statusanzeige
  bool ringRound;       // runde Enden
  int glow;             // Leuchten um den gewählten Kreis, 0 = aus
  bool blocks;          // Kreise farbig gefüllt, Ringe in Blöcke geteilt
};

// Rot bleibt in jedem Thema Gefahr (Not-Aus, Fehler).
static constexpr Theme THEMES[] = {
  {"Standard", BG_HONEYCOMB, 0x000000, 0xFFFFFF, 0x8A8F98, 0xFFFFFF, 0x1E2229,
   0x2F9BFF, 0x34C759, 0xFF9F0A, 0xFF453A, 0xFF6B35, 0x5AC8FA, 0x14171C, 0x1C2633, 100, 16, true, 0, false},
  {"Tron", BG_GRID, 0x00060A, 0xE6FBFF, 0x7DB4C4, 0x00141C, 0x0D3A4A,
   0x00E5FF, 0x5CFFC8, 0xFFB020, 0xFF3B30, 0xFF7A1A, 0x4FD8FF, 0x031018, 0x06303F, 100, 8, false, 26, false},
  {"Matrix", BG_CODE, 0x000300, 0xC4FFD0, 0x74C98A, 0x001A06, 0x0E3A18,
   0x00FF66, 0x8CFF3C, 0xFFC400, 0xFF3B30, 0xFFB000, 0x00E0A0, 0x021006, 0x06361A, 12, 12, false, 0, false},
  {"Blade Runner", BG_CITY, 0x07040A, 0xFFEBD6, 0xBFA28C, 0x1A0A04, 0x40261E,
   0xFF8A1E, 0x2FD6B8, 0xFFD23F, 0xFF2D2D, 0xFF5C8A, 0x36C8E0, 0x140C12, 0x4A230E, 24, 14, true, 22, false},
  {"Cyberpunk", BG_GLITCH, 0x050308, 0xFFF9D6, 0xB0A4BC, 0x0A0800, 0x3A3410,
   0xFCEE0A, 0x2CF5A0, 0xFF9A1F, 0xFF2A3C, 0xFF2BD6, 0x00E5FF, 0x14110A, 0x4A4300, 0, 12, false, 0, false},
  {"Nostromo", BG_CRT, 0x0A0500, 0xFFD890, 0xC08C42, 0x1A0C00, 0x3D2606,
   0xFFB000, 0xB4DC5A, 0xFF6F1A, 0xFF3B24, 0xFF9A3C, 0xFFD98A, 0x160B00, 0x4A2D00, 6, 10, false, 0, false},
  {"LCARS", BG_BLOCKS, 0x000000, 0xFFE3C2, 0xC4A6CC, 0x000000, 0x3B2F55,
   0xFF9C2A, 0x9BE08C, 0xFFD75E, 0xFF4A3D, 0xFF7F50, 0x99B8FF, 0x241C34, 0x3B2F55, 22, 18, false, 0, true},
  {"Synthwave", BG_SUNSET, 0x0A0218, 0xFFE9FB, 0xBFA4D6, 0x22002E, 0x3A1A5A,
   0xFF5AC8, 0x3CF0C5, 0xFFC23C, 0xFF3344, 0xFF8A3C, 0x5AB8FF, 0x170828, 0x52145A, 100, 14, true, 24, false},
  {"JARVIS", BG_HUD, 0x01060C, 0xEAF8FF, 0x8FB4C8, 0x00121C, 0x123246,
   0x7FD4FF, 0x6FF0D0, 0xFFC45A, 0xFF453A, 0xFFA24A, 0x4FA8FF, 0x041422, 0x114060, 100, 6, false, 18, false},
  {"Dune", BG_DUNES, 0x0A0503, 0xFFEFD8, 0xCBAA8A, 0x1C0D02, 0x46301F,
   0xF2B25C, 0xA6D46C, 0xFFD23C, 0xFF3B2A, 0xFF7A33, 0x58B4FF, 0x1C0F08, 0x5C371A, 100, 10, true, 16, false},
};
// Füllfarben der Blöcke, reihum
static constexpr uint32_t BLOCK_COLORS[] = {0xFF9C2A, 0xC99AE0, 0x99B8FF, 0xFFCC99};
static constexpr int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);
