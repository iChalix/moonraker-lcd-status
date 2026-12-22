#pragma once
// Hintergrundbilder für das runde Display, berechnet statt gespeichert.
// Ohne LVGL und Arduino, damit sie sich am Rechner ansehen lassen.

#include <math.h>
#include <stdint.h>

enum : int { BG_BLACK, BG_GRADIENT, BG_HONEYCOMB, BG_CONTOUR, BG_COUNT };
static const char *const BG_NAMES[BG_COUNT] = {"Schwarz", "Verlauf", "Waben", "Hoehenlinien"};

static constexpr int BG_SIZE = 480;

// sin und cos von k*u+p für jede Spalte oder Zeile. Damit kommt die Schleife
// über alle Pixel ohne Winkelfunktionen aus, die auf dem ESP32 lange dauern.
struct BgWave {
  float s[BG_SIZE], c[BG_SIZE];
  void fill(float k, float p) {
    const float mid = (BG_SIZE - 1) / 2.0f;
    for (int i = 0; i < BG_SIZE; i++) {
      const float a = k * (i - mid) / mid + p;
      s[i] = sinf(a);
      c[i] = cosf(a);
    }
  }
};

// Deckkraft einer Linie: 1 auf der Linie, 0 ab width Pixeln Abstand
inline float bgLine(float dist, float width) {
  return dist < width ? 1 - dist / width : 0;
}

inline float bgWrap(float v, float len) { return v - len * floorf(v / len) - len / 2; }

// Zeichnet nach px (BG_SIZE x BG_SIZE, RGB565). waves = 6 Tabellen als
// Arbeitsspeicher, nur für die Höhenlinien nötig.
inline void backgroundDraw(uint16_t *px, int style, BgWave *waves) {
  // 4x4-Muster gegen sichtbare Farbstufen, RGB565 hat im Dunkeln nur wenige
  static const uint8_t bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  const float mid = (BG_SIZE - 1) / 2.0f;
  const float CELL = 46, ROW = CELL * 1.7320508f;  // Wabenbreite, Abstand gleicher Reihen
  if (style == BG_CONTOUR) {
    // Höhe = sin(2.3u+.6)cos(2v-.4) + .55 sin(3.1u-2.7v+1.1) + .3 cos(1.2u+4.3v)
    waves[0].fill(2.3f, 0.6f);
    waves[1].fill(2.0f, -0.4f);
    waves[2].fill(3.1f, 1.1f);
    waves[3].fill(2.7f, 0);
    waves[4].fill(1.2f, 0);
    waves[5].fill(4.3f, 0);
  }

  for (int y = 0; y < BG_SIZE; y++) {
    const float v = (y - mid) / mid;
    for (int x = 0; x < BG_SIZE; x++) {
      const float u = (x - mid) / mid, d2 = u * u + v * v;
      float r = 0, g = 0, b = 0;
      if (d2 > 1.02f || style <= BG_BLACK || style >= BG_COUNT) {
        // außerhalb des runden Glases
      } else if (style == BG_GRADIENT) {
        // Licht von oben, unten fast schwarz
        const float e = v + 0.9f;
        float t = 1 - sqrtf(u * u * 0.8f + e * e) / 1.75f;
        if (t < 0) t = 0;
        r = 4 + 18 * t; g = 7 + 50 * t; b = 14 + 104 * t;
      } else {
        float line;
        if (style == BG_HONEYCOMB) {
          // nächster Wabenmittelpunkt, daraus der Abstand zur Kante
          const float X = x - mid, Y = y - mid;
          float ax = bgWrap(X, CELL), ay = bgWrap(Y, ROW);
          const float bx = bgWrap(X + CELL / 2, CELL), by = bgWrap(Y + ROW / 2, ROW);
          if (bx * bx + by * by < ax * ax + ay * ay) { ax = bx; ay = by; }
          ax = fabsf(ax);
          const float slope = ax * 0.5f + fabsf(ay) * 0.8660254f;
          line = bgLine(fabsf(CELL / 2 - (ax > slope ? ax : slope) - 0.2f), 1.4f);
        } else {
          const BgWave *w = waves;
          const float s1 = w[2].s[x] * w[3].c[y] - w[2].c[x] * w[3].s[y];
          const float c1 = w[2].c[x] * w[3].c[y] + w[2].s[x] * w[3].s[y];
          const float s2 = w[4].s[x] * w[5].c[y] + w[4].c[x] * w[5].s[y];
          const float c2 = w[4].c[x] * w[5].c[y] - w[4].s[x] * w[5].s[y];
          const float f = w[0].s[x] * w[1].c[y] + 0.55f * s1 + 0.3f * c2;
          // Steigung, damit die Linien überall gleich dick sind
          const float gx = 2.3f * w[0].c[x] * w[1].c[y] + 1.705f * c1 - 0.36f * s2;
          const float gy = -2.0f * w[0].s[x] * w[1].s[y] - 1.485f * c1 - 1.29f * s2;
          const float k = f * 7;
          line = bgLine(fabsf(k - floorf(k + 0.5f)) * mid / (7 * sqrtf(gx * gx + gy * gy) + 0.001f), 1.3f);
        }
        // zur Mitte hin schwächer, damit der Text lesbar bleibt
        const float m = line * (0.25f + 0.75f * (d2 < 0.8f ? d2 * 1.25f : 1));
        r = 5 + 20 * m; g = 9 + 62 * m; b = 16 + 92 * m;
      }
      const float q = (bayer[(y & 3) * 4 + (x & 3)] + 0.5f) / 16;
      px[y * BG_SIZE + x] = (uint16_t)(((int)(r / 8.226f + q) << 11) | ((int)(g / 4.048f + q) << 5) | (int)(b / 8.226f + q));
    }
  }
}
