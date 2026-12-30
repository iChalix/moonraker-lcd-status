#pragma once
// Kontrast und Farbstärke: eine Tabelle mit dem Ergebnis für jede der 65536 Farben.
// Ohne Arduino-Funktionen, damit es sich am Rechner testen lässt.

#include <math.h>
#include <stdint.h>

// Beide Werte in Prozent, 100 = unverändert. Die Kontrastkurve lässt Schwarz und Weiß
// stehen, damit dunkle Kacheln nicht im Hintergrund verschwinden. Die Farbstärke nähert
// sich dem vollen Farbton nur an, statt abzuschneiden, so behalten Bilder ihre Abstufungen.
inline void colorTable(uint16_t *table, int contrast, int saturation) {
  uint8_t curve[256];
  for (int i = 0; i < 256; i++) {
    const float x = i / 255.0f, k = contrast / 100.0f;
    const float y = x < 0.5f ? 0.5f * powf(2 * x, k) : 1 - 0.5f * powf(2 - 2 * x, k);
    curve[i] = (uint8_t)lroundf(y * 255);
  }
  auto clamp = [](int v) { return v < 0 ? 0 : v > 255 ? 255 : v; };
  for (uint32_t c = 0; c < 65536; c++) {
    const int r = curve[(c >> 11) * 255 / 31], g = curve[(c >> 5 & 63) * 255 / 63], b = curve[(c & 31) * 255 / 31];
    const int grey = (r * 77 + g * 150 + b * 29) >> 8;
    float k = saturation / 100.0f;
    const int low = r < g ? (r < b ? r : b) : (g < b ? g : b);
    if (k > 1 && low < grey) {
      const float room = (float)grey / (grey - low) - 1;      // so weit, bis der kleinste Anteil 0 ist
      k = room > 0.001f ? 1 + room * (1 - expf((1 - k) / room)) : 1;
    }
    const int r2 = clamp((int)lroundf(grey + (r - grey) * k));
    const int g2 = clamp((int)lroundf(grey + (g - grey) * k));
    const int b2 = clamp((int)lroundf(grey + (b - grey) * k));
    table[c] = (uint16_t)(((r2 * 31 + 127) / 255) << 11 | ((g2 * 63 + 127) / 255) << 5 | ((b2 * 31 + 127) / 255));
  }
}
