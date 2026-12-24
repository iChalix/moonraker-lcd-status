#pragma once
// Hintergrundbilder für das runde Display, berechnet statt gespeichert.
// Ohne LVGL und Arduino, damit sie sich am Rechner ansehen lassen.

#include <math.h>
#include <stdint.h>

enum : int { BG_BLACK, BG_GRADIENT, BG_HONEYCOMB, BG_CONTOUR, BG_GRID, BG_CODE, BG_CITY,
             BG_GLITCH, BG_CRT, BG_BLOCKS, BG_SUNSET, BG_HUD, BG_DUNES, BG_COUNT };
static const char *const BG_NAMES[BG_COUNT] = {"Schwarz", "Verlauf", "Waben", "Hoehenlinien",
                                                "Lichtraster", "Code-Regen", "Neonstadt",
                                                "Stoerung", "Roehre", "Bloecke", "Abendsonne", "Technikringe",
                                                "Wueste"};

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

// Wiederholbarer Zufall, damit das Bild bei jedem Start gleich aussieht
inline uint32_t bgHash(uint32_t a, uint32_t b, uint32_t c = 0) {
  uint32_t h = a * 374761393u + b * 668265263u + c * 2246822519u + 0x9E3779B9u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h = (h ^ (h >> 15)) * 2654435761u;
  return h ^ (h >> 16);
}

// Lichtraster: Boden mit Fluchtpunkt, darüber glühender Horizont
inline void bgGrid(int x, int y, float d2, float &r, float &g, float &b) {
  const int HORIZON = 226;
  const float X = x - (BG_SIZE - 1) / 2.0f, Y = y - HORIZON;
  const float glow = 26 / (26 + fabsf(Y) * (Y < 0 ? 1.0f : 1.6f));
  float line = 0;
  if (Y > 0) {
    // Längslinien laufen im Fluchtpunkt zusammen, Querlinien werden enger
    const float gap = Y * 0.62f;
    const float k = X / gap;
    const float along = bgLine(fabsf(k - floorf(k + 0.5f)) * gap, 1.5f) * fminf(1, gap / 16);
    const float z = 1500 / (Y + 6), dz = z / (Y + 6);
    const float across = bgLine(fabsf(z / 4 - floorf(z / 4 + 0.5f)) * 4 / dz, 1.5f) * fminf(1, 4 / dz / 9);
    line = fmaxf(along, across) * (0.35f + 0.65f * fminf(1, Y / 200));
  }
  const float m = 0.4f + 0.6f * fminf(1, d2 * 1.3f);
  const float edge = bgLine(fabsf(Y), 1.6f) * 0.5f;
  const float t = fmaxf(line, edge) * m;
  r = 0 + 4 * glow + 10 * t; g = 5 + 34 * glow * m + 120 * t; b = 9 + 48 * glow * m + 145 * t;
}

// Code-Regen: Spalten aus Schriftzeichen, unten hell, nach oben verlöschend
inline void bgCode(int x, int y, float d2, float &r, float &g, float &b) {
  const int CW = 16, CH = 20, ROWS = BG_SIZE / CH;
  const int cx = x / CW, cy = y / CH;
  float level = 0;
  bool head = false;
  for (int k = 0; k < 2; k++) {
    const uint32_t h = bgHash(cx, k, 7);
    const int end = (int)(h % (ROWS + 10)), len = 6 + (int)((h >> 8) % 12);
    const int back = end - cy;
    if (back < 0 || back >= len) continue;
    const float v = 1 - (float)back / len;
    if (v > level) { level = v; head = back == 0; }
  }
  r = 0; g = 5; b = 2;
  if (level <= 0) return;
  // Zeichen auf 5x7 Punkten aus einigen Strichen, je Punkt 2 Pixel
  const int px = (x % CW - 3) / 2, py = (y % CH - 3) / 2;
  if (x % CW < 3 || y % CH < 3 || px > 4 || py > 6) return;
  const uint32_t s = bgHash(cx, cy, 3);
  bool on = false;
  if ((s & 3) != 0 && py == (int)((s >> 2) % 2)) on = true;             // Querstrich oben
  if ((s & 48) == 16 && py == 3 && px > 0) on = true;                    // Mitte
  if ((s & 192) == 64 && py == 6) on = true;                             // unten
  if (px == (int)((s >> 8) % 5) && py >= (int)((s >> 11) % 3)) on = true;  // senkrecht
  if ((s & 0x6000) && px + py == 3 + (int)((s >> 15) % 5) && py > 1) on = true;  // schräg
  if ((s & 0x60000) == 0 && px == 4 && py < 4) on = true;
  if (!on) return;
  // in der Mitte steht auf ganzer Höhe Text, dort bleibt der Regen schwach
  const float u = fabsf(x - BG_SIZE / 2.0f) / (BG_SIZE / 2.0f);
  const float side = fmaxf(0, fminf(1, (u - 0.42f) / 0.3f));
  const float m = (0.2f + 0.8f * side) * (0.12f + 0.88f * level * level) * (0.6f + 0.4f * fminf(1, d2));
  r = head ? 90 * m : 4 * m; g = 5 + (head ? 200 : 150) * m; b = 2 + (head ? 120 : 45) * m;
}

// Neonstadt: Dunst über der Stadt, zwei Reihen Hochhäuser, Regen
inline void bgCity(int x, int y, float d2, float &r, float &g, float &b) {
  const float m = 0.45f + 0.55f * fminf(1, d2 * 1.2f);
  const float haze = fmaxf(0, 1 - fabsf(y - 300.0f) / 250);
  r = 8 + 104 * haze * haze * m; g = 5 + 40 * haze * haze * m; b = 14 + 10 * haze * m;

  for (int layer = 0; layer < 2; layer++) {
    const int bw = layer ? 46 : 34, off = layer ? 11 : 0;
    const int id = (x + off) / bw, in = (x + off) % bw;
    const uint32_t h = bgHash(id, layer, 11);
    // zur Mitte hin niedriger, dort steht der Text
    const float side = fabsf(x - BG_SIZE / 2.0f) / (BG_SIZE / 2.0f);
    const float sideId = fabsf(id * bw - off + bw / 2 - BG_SIZE / 2.0f) / (BG_SIZE / 2.0f);
    int top = (layer ? 392 : 330) - (int)(sideId * (layer ? 150 : 120)) - (int)(h % 46);
    const int step = 4 + (int)((h >> 8) % 6);
    if (in < step || in >= bw - step) top += 12 + (int)((h >> 12) % 20);   // Absatz am Dach
    const bool mast = in == bw / 2 && (h & 0x10000) && y >= top - 26;
    if (y < top && !mast) continue;
    if (layer) { r = 9; g = 6; b = 12; }
    else { r = 30 + 16 * haze * m; g = 13 + 5 * haze * m; b = 16; }
    if (y < top + 8) continue;
    // Neonschild an manchen vorderen Häusern, nur ganz außen neben dem Text
    if (layer && sideId > 0.68f && (h & 0x20000) == 0 && in > bw - 16 && in < bw - 10 && y > top + 34 && y < top + 100) {
      const bool pink = h & 0x80000;
      const float n = ((y - top) / 9) % 3 ? 0.9f : 0.35f;
      r = (pink ? 210 : 20) * n; g = (pink ? 40 : 170) * n; b = (pink ? 110 : 185) * n;
      continue;
    }
    // Fenster
    const int wx = in % 7, wy = (y - top) % 10;
    if (wx >= 2 && wx < 5 && wy >= 3 && wy < 7 && in > 3 && in < bw - 4) {
      const uint32_t w = bgHash(id * 16 + in / 7, (y - top) / 10, 23 + layer);
      if (w % 100 < (layer ? 24u : 14u)) {
        const float n = (layer ? 0.75f : 0.4f) * (0.4f + 0.6f * side);
        if (w & 0x700) { r += 190 * n; g += 105 * n; b += 30 * n; }
        else { r += 30 * n; g += 150 * n; b += 165 * n; }
      }
    }
  }
  // schräger Regen
  const int rx = x + y / 5;
  const uint32_t h = bgHash(rx / 3, 5, 31);
  if (rx % 3 == 0 && h % 4 == 0) {
    const int len = 22 + (int)((h >> 8) % 30), p = (y + (int)((h >> 14) % 200)) % 130;
    if (p < len) {
      const float n = 26 * m * p / len;
      r += n; g += n; b += n * 1.2f;
    }
  }
}

// Störung: Warnstreifen am Rand, eckige Leiterbahnen, verrutschte Bildzeilen
inline void bgGlitch(int x, int y, float d2, float &r, float &g, float &b) {
  const float u = fabsf(x - BG_SIZE / 2.0f) / (BG_SIZE / 2.0f);
  const float side = fmaxf(0, fminf(1, (u - 0.4f) / 0.3f));
  r = 9 + 10 * (1 - d2); g = 6 + 4 * (1 - d2); b = 14 + 14 * (1 - d2);
  // Leiterbahnen auf einem Raster von 30 Pixeln
  const int cx = x / 30, cy = y / 30, ix = x % 30 - 15, iy = y % 30 - 15;
  const uint32_t h = bgHash(cx, cy, 41);
  float line = 0;
  if ((h & 3) == 0) line = bgLine(fabsf((float)iy), 1.2f);
  else if ((h & 3) == 1) line = bgLine(fabsf((float)ix), 1.2f);
  else if ((h & 3) == 2) line = bgLine(fabsf((float)(ix + iy)) * 0.7f, 1.2f);
  if ((h & 0x70) == 0 && ix * ix + iy * iy < 16) line = 1.3f;
  const float t = line * (0.18f + 0.5f * side);
  r += 120 * t; g += 108 * t; b += 6 * t;
  // Warnstreifen oben links und unten rechts
  const float diag = (x + y - BG_SIZE) * 0.7071f;
  if (fabsf(diag) > 206 && fabsf(diag) < 230 && ((x - y + 960) / 14) % 2 == 0) { r = 150; g = 140; b = 6; }
  // verrutschte Bildzeilen
  const uint32_t row = bgHash(y / 5, 2, 43);
  if (row % 6 == 0) {
    const int start = (int)((row >> 8) % 480), len = 20 + (int)((row >> 18) % 90);
    if (x >= start && x < start + len) {
      const float n = 0.1f + 0.75f * side;
      if (row & 0x80) { r += 170 * n; g += 10 * n; b += 130 * n; }
      else { r += 0; g += 130 * n; b += 150 * n; }
    }
  }
}

// Röhre: bernsteinfarbener Schirm mit Zeilen, unten ein Drahtgitter-Gelände.
// Die neun Kämme stehen je Spalte vorberechnet in waves, sonst dauert es 11 s.
inline float *bgRidge(BgWave *waves, int kk) { return kk & 1 ? waves[kk / 2].c : waves[kk / 2].s; }
inline void bgCrtPrepare(BgWave *waves) {
  for (int kk = 0; kk < 9; kk++) {
    float *top = bgRidge(waves, kk);
    for (int x = 0; x < BG_SIZE; x++) {
      const float X = (x - BG_SIZE / 2) / (0.45f + kk * 0.09f);
      const float hill = 15 * sinf(X * 0.021f + kk * 1.7f) + 9 * sinf(X * 0.047f - kk * 2.3f);
      top[x] = 296 + kk * kk * 2.6f + kk * 4 - (hill + 26) * fminf(1, fabsf(X) / 170);
    }
  }
}
inline void bgCrt(int x, int y, float d2, BgWave *waves, float &r, float &g, float &b) {
  float v = 0.10f + 0.17f * fmaxf(0, 1 - d2);
  for (int kk = 8; kk >= 0 && y > 235; kk--) {   // vordere Kämme verdecken die hinteren
    const float top = bgRidge(waves, kk)[x];
    if (y < top - 1) continue;
    const float valley = fminf(1, fabsf((x - BG_SIZE / 2) / (0.45f + kk * 0.09f)) / 170);
    v = 0.07f + 0.11f * fmaxf(0, 1 - d2) + bgLine(y - top, 1.6f) * (0.22f + 0.5f * valley);
    break;
  }
  v *= y % 3 == 2 ? 0.45f : 1;
  r = 6 + 150 * v; g = 3 + 86 * v; b = 8 * v;
}

// Blöcke: gebogene Seitenleisten aus farbigen Feldern
inline void bgBlocks(int x, int y, float d2, float &r, float &g, float &b) {
  static const uint8_t colors[4][3] = {{255, 156, 42}, {201, 154, 224}, {153, 184, 255}, {255, 204, 153}};
  r = g = b = 0;
  const float X = x - (BG_SIZE - 1) / 2.0f, Y = y - (BG_SIZE - 1) / 2.0f;
  const float d = sqrtf(d2) * BG_SIZE / 2;
  if (d < 178 || d > 209) return;
  // Winkel ab der Waagerechten, je Seite für sich
  const float a = atan2f(Y, fabsf(X)) * 57.29578f + 62;
  if (a < 0 || a >= 112) return;  // unten bleibt Platz für die Hinweise
  static const uint8_t ends[2][6] = {{22, 34, 66, 78, 100, 112}, {14, 46, 58, 88, 100, 112}};
  const int s = X < 0 ? 0 : 1;
  int k = 0;
  while (k < 5 && a >= ends[s][k]) k++;
  const float from = k ? ends[s][k - 1] : 0;
  const float gap = fminf(a - from, ends[s][k] - a) * 0.01745f * d;  // Abstand zur Fuge
  // schmaler innerer Streifen neben breiter Leiste
  if (d > 184 && d < 188) return;
  if (gap < 2) return;
  const uint8_t *c = colors[(k + s * 2) % 4];
  const float n = d < 185 ? 0.22f : 0.38f;
  r = c[0] * n; g = c[1] * n; b = c[2] * n;
}

// Abendsonne: gestreifte Sonne über dem Horizont, davor ein Raster
inline void bgSunset(int x, int y, float d2, float &r, float &g, float &b) {
  const int HORIZON = 286;
  const float X = x - (BG_SIZE - 1) / 2.0f;
  if (y < HORIZON) {
    const float t = (float)y / HORIZON;
    r = 10 + 62 * t * t; g = 3 + 8 * t; b = 28 + 48 * t;
    const uint32_t h = bgHash(x, y, 53);
    if (h % 900 == 0 && t < 0.7f) { const float s = 60 + (h >> 16) % 110; r += s; g += s; b += s; }
    const float sy = y - 196.0f, sun = 118 - sqrtf(X * X + sy * sy);
    if (sun > 0) {
      const float down = (sy + 118) / 208;
      // Streifen werden nach unten breiter
      const float phase = y % 17;
      if (y < 176 || phase >= (y - 170) * 0.09f) {
        const float edge = fminf(1, sun), n = 0.33f * edge;
        r = r * (1 - edge) + 255 * n; g = g * (1 - edge) + (170 - 140 * down) * n; b = b * (1 - edge) + (50 + 110 * down) * n;
      }
    } else if (sun > -30) {
      const float n = (1 + sun / 30) * 0.16f;
      r += 255 * n; g += 60 * n; b += 130 * n;
    }
    return;
  }
  const float Y = y - HORIZON + 1, gap = Y * 0.8f + 4, k = X / gap;
  const float along = bgLine(fabsf(k - floorf(k + 0.5f)) * gap, 1.5f) * fminf(1, gap / 16);
  const float z = 900 / (Y + 6), dz = z / (Y + 6);
  const float across = bgLine(fabsf(z / 4 - floorf(z / 4 + 0.5f)) * 4 / dz, 1.5f) * fminf(1, 4 / dz / 9);
  const float t = fmaxf(along, across) * (0.4f + 0.6f * fminf(1, d2 * 1.2f)), glow = 14 / (14 + Y);
  r = 12 + 90 * glow + 150 * t; g = 2 + 14 * glow + 24 * t; b = 26 + 60 * glow + 130 * t;
}

// Technikringe: feine Kreise mit Teilstrichen und unterbrochenen Bögen
inline void bgHud(int x, int y, float d2, float &r, float &g, float &b) {
  const float X = x - (BG_SIZE - 1) / 2.0f, Y = y - (BG_SIZE - 1) / 2.0f;
  const float d = sqrtf(d2) * BG_SIZE / 2, a = atan2f(Y, X) * 57.29578f + 180;
  float t = 0;
  t = fmaxf(t, bgLine(fabsf(d - 212), 1.2f) * 0.7f);
  // Teilstriche alle 3 Grad, jeder fünfte länger
  const float tick = a / 3 - floorf(a / 3 + 0.5f);
  const bool big = (int)floorf(a / 3 + 0.5f) % 5 == 0;
  if (d > (big ? 197 : 204) && d < 212) t = fmaxf(t, bgLine(fabsf(tick) * 0.05236f * d, 1.1f) * (big ? 0.95f : 0.55f));
  // breite, unterbrochene Bögen
  if (d > 184 && d < 191 && fmodf(a + 20, 90) < 52) t = fmaxf(t, 0.42f);
  if (d > 171 && d < 174 && fmodf(a + 75, 120) < 84) t = fmaxf(t, 0.6f);
  // innere Kreise schwach, dort steht Text
  t = fmaxf(t, bgLine(fabsf(d - 150), 1.2f) * (fmodf(a, 12) < 8 ? 0.30f : 0));
  t = fmaxf(t, bgLine(fabsf(d - 96), 1.2f) * 0.2f);
  if (d > 100 && d < 106 && fmodf(a + 40, 180) < 60) t = fmaxf(t, 0.2f);
  // Achsen nur außen
  if (d > 150 && d < 184) t = fmaxf(t, bgLine(fminf(fabsf(X), fabsf(Y)), 1.2f) * 0.5f);
  const float glow = fmaxf(0, 1 - d2);
  r = 2 + 6 * glow + 74 * t; g = 8 + 22 * glow + 150 * t; b = 15 + 36 * glow + 190 * t;
}

// Wüste: Abendhimmel mit zwei Monden, Dünen mit Licht- und Schattenseite,
// in der Ferne taucht ein Sandwurm. Je Düne stehen Kamm und Grat vorberechnet
// in waves: s = Höhe des Kamms je Spalte, c = Lage des Grats je Zeile.
static constexpr int BG_DUNE_LAYERS = 4;
inline void bgDunesPrepare(BgWave *waves) {
  // Gipfel (x, y), Neigung links und rechts, Verlauf des Grats nach unten
  static const float peaks[BG_DUNE_LAYERS][5] = {{318, 270, 0.10f, 0.16f, 0.9f}, {92, 262, 0.42f, 0.20f, 0.75f},
                                                 {404, 306, 0.21f, 0.40f, -0.7f}, {150, 372, 0.22f, 0.15f, 1.3f}};
  for (int k = 0; k < BG_DUNE_LAYERS; k++) {
    const float *p = peaks[k];
    for (int i = 0; i < BG_SIZE; i++) {
      const float d = i - p[0], a = fabsf(d);
      // geschwungen: am Gipfel steil, nach außen flach auslaufend
      waves[k].s[i] = p[1] + a * (d < 0 ? p[2] : p[3]) * (1.35f - 0.35f * fminf(1, a / 260)) + 3 * sinf(i * 0.021f + k * 2) * fminf(1, a / 60);
      const float down = i - p[1];
      waves[k].c[i] = p[0] + p[4] * down + fminf(1, fmaxf(0, down) / 40) * 13 * sinf(down * 0.045f);
    }
  }
}
inline void bgDunes(int x, int y, float d2, BgWave *waves, float &r, float &g, float &b) {
  static const float bright[BG_DUNE_LAYERS] = {0.62f, 0.80f, 0.90f, 1.0f};
  const float m = 0.62f + 0.38f * fminf(1, d2 * 1.2f);  // in der Mitte steht Text
  for (int k = BG_DUNE_LAYERS - 1; k >= 0; k--) {      // vordere Dünen verdecken die hinteren
    const float depth = y - waves[k].s[x];
    if (depth < 0) continue;
    const float side = waves[k].c[y] - x;               // > 0: Lichtseite
    const float lit = fmaxf(0, fminf(1, side / 2 + 0.5f));
    const float fade = 1 / (1 + depth / 110);
    // Windrippen auf der Lichtseite
    const float w = (depth + side * 0.16f) / (4.5f + k * 1.6f), rip = fabsf(w - floorf(w) - 0.5f) * 2;
    const float n = (lit * (0.40f + 0.44f * fade + 0.13f * rip * (k ? 1 : 0)) + (1 - lit) * (0.10f + 0.10f * (1 - fade)) +
                     bgLine(depth, 1.6f) * 0.25f) * bright[k] * m;
    r = 10 + 148 * n; g = 5 + 78 * n; b = 5 + 30 * n;
    return;
  }
  // Himmel: oben dunkel, über dem Horizont glüht der Staub
  const float t = fminf(1, y / 285.0f), t3 = t * t * t;
  r = 11 + 26 * t + 92 * t3 * m; g = 5 + 9 * t + 42 * t3 * m; b = 9 + 9 * t + 8 * t3 * m;
  if (bgHash(x, y, 61) % 1100 == 0 && t < 0.6f) { r += 90; g += 76; b += 60; }
  // zwei Monde, der kleine steht vor dem Licht des großen
  static const float moons[2][4] = {{372, 118, 31, 0.62f}, {425, 168, 11, 0.8f}};
  for (const float (&o)[4] : moons) {
    const float dx = x - o[0], dy = y - o[1], q = dx * dx + dy * dy;
    if (q > (o[2] + 22) * (o[2] + 22)) continue;
    const float rim = o[2] - sqrtf(q);
    if (rim <= 0) { const float n = (1 + rim / 22) * 0.10f; r += 235 * n; g += 150 * n; b += 90 * n; continue; }
    const float cover = fminf(1, rim), shade = 0.45f + 0.55f * fmaxf(0, fminf(1, 0.5f - (dx - dy) / (2 * o[2])));
    // dunkle Flecken mit weichem Rand
    const float s1 = hypotf(dx + 0.30f * o[2], dy + 0.22f * o[2]) / o[2], s2 = hypotf(dx - 0.28f * o[2], dy - 0.38f * o[2]) / o[2];
    const float spot = fminf(1, fmaxf(0, (0.40f - s1) * 6) + fmaxf(0, (0.24f - s2) * 6));
    const float n = o[3] * shade * (1 - 0.16f * spot);
    r += (230 * n - r) * cover; g += (176 * n - g) * cover; b += (124 * n - b) * cover;
  }
  // Sandwurm: ein Bogen aus Ringen, das Ende verschwindet hinter den Dünen
  const float wx = x - 214.0f, wy = y - 284.0f, wq = wx * wx + wy * wy;
  if (wy < 0 && wq > 24 * 24 && wq < 54 * 54) {
    const float wd = sqrtf(wq), across = (wd - 39) / 13;   // -1 innen bis 1 außen
    if (fabsf(across) < 1) {
      const float seg = atan2f(-wy, wx) * 7.5f, ring = seg - floorf(seg);
      const float n = (0.16f + 0.5f * fmaxf(0, across)) * (ring < 0.22f ? 0.45f : 1);
      r = 12 + 120 * n; g = 6 + 66 * n; b = 6 + 32 * n;
    }
  }
}

// Zeichnet nach px (BG_SIZE x BG_SIZE, RGB565). waves = 6 Tabellen als
// Arbeitsspeicher, nur für Höhenlinien, Röhre und Wüste nötig.
// Bricht ab und liefert false, sobald stop(style) zutrifft.
inline bool backgroundDraw(uint16_t *px, int style, BgWave *waves, bool (*stop)(int) = nullptr) {
  if (style == BG_CRT) bgCrtPrepare(waves);
  if (style == BG_DUNES) bgDunesPrepare(waves);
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
    if (stop && stop(style)) return false;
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
      } else if (style == BG_GRID) {
        bgGrid(x, y, d2, r, g, b);
      } else if (style == BG_CODE) {
        bgCode(x, y, d2, r, g, b);
      } else if (style == BG_CITY) {
        bgCity(x, y, d2, r, g, b);
      } else if (style == BG_GLITCH) {
        bgGlitch(x, y, d2, r, g, b);
      } else if (style == BG_CRT) {
        bgCrt(x, y, d2, waves, r, g, b);
      } else if (style == BG_BLOCKS) {
        bgBlocks(x, y, d2, r, g, b);
      } else if (style == BG_SUNSET) {
        bgSunset(x, y, d2, r, g, b);
      } else if (style == BG_HUD) {
        bgHud(x, y, d2, r, g, b);
      } else if (style == BG_DUNES) {
        bgDunes(x, y, d2, waves, r, g, b);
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
      r = fminf(r, 247); g = fminf(g, 251); b = fminf(b, 247);  // kein Überlauf durchs Muster
      const float q = (bayer[(y & 3) * 4 + (x & 3)] + 0.5f) / 16;
      px[y * BG_SIZE + x] = (uint16_t)(((int)(r / 8.226f + q) << 11) | ((int)(g / 4.048f + q) << 5) | (int)(b / 8.226f + q));
    }
  }
  return true;
}
