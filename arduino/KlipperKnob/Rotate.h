#pragma once
// Bild um einen beliebigen Winkel drehen, für das runde 480x480-Display.
// Ohne Hardware-Abhängigkeit, damit es sich am Rechner prüfen lässt.

#include <algorithm>
#include <cmath>
#include <cstdint>

constexpr int ROT_SIZE = 480;

struct Rotation {
  float c = 1, s = 0;
  void set(int degrees) {   // im Uhrzeigersinn
    const float a = degrees * 3.14159265f / 180.0f;
    c = cosf(a);
    s = sinf(a);
  }
};

// Rechnet einen Punkt auf dem Glas in das gedrehte Bild zurück, z. B. eine Berührung
static inline void rotatePoint(const Rotation &r, int &x, int &y) {
  constexpr float M = (ROT_SIZE - 1) / 2.0f;
  const float dx = x - M, dy = y - M;
  x = std::clamp((int)lroundf(M + r.c * dx + r.s * dy), 0, ROT_SIZE - 1);
  y = std::clamp((int)lroundf(M - r.s * dx + r.c * dy), 0, ROT_SIZE - 1);
}

// Mischt zwei Farben (RGB565), w = Anteil von b in 1/32. Alle drei Kanäle auf einmal.
static inline uint32_t rotSpread(uint16_t p) { return (p | ((uint32_t)p << 16)) & 0x07E0F81F; }
static inline uint32_t rotMix(uint32_t a, uint32_t b, uint32_t w) {
  return ((a * (32 - w) + b * w + 0x02008010) >> 5) & 0x07E0F81F;
}

// Schränkt lo..hi auf die X ein, für die from <= base + k * X <= to gilt.
static inline void rotClip(float base, float k, float from, float to, float &lo, float &hi) {
  if (fabsf(k) < 1e-6f) {
    if (base < from || base > to) hi = lo - 1;
    return;
  }
  float a = (from - base) / k, b = (to - base) / k;
  if (a > b) std::swap(a, b);
  lo = std::max(lo, a);
  hi = std::min(hi, b);
}

// Zeichnet den geänderten Bereich x1..x2, y1..y2 von src (gerades Bild) gedreht nach
// dst. Ein Pixel Rand kommt dazu, weil benachbarte Pixel gemischt werden. rowMin und
// rowMax melden die beschriebenen Zeilen.
static inline void rotateArea(const uint16_t *src, uint16_t *dst, const Rotation &r,
                              int x1, int y1, int x2, int y2, int &rowMin, int &rowMax) {
  constexpr float M = (ROT_SIZE - 1) / 2.0f;
  constexpr float R = ROT_SIZE / 2.0f;
  const int32_t du = lroundf(r.c * 65536), dv = lroundf(-r.s * 65536);
  // Zeilen, in denen der Bereich liegen kann
  const float my = M + r.s * ((x1 + x2) / 2.0f - M) + r.c * ((y1 + y2) / 2.0f - M);
  const float hy = fabsf(r.s) * ((x2 - x1) / 2.0f + 1) + fabsf(r.c) * ((y2 - y1) / 2.0f + 1);
  const int top = std::max(0, (int)floorf(my - hy)), bottom = std::min(ROT_SIZE - 1, (int)ceilf(my + hy));

  for (int y = top; y <= bottom; y++) {
    const float dy = y - M;
    const float half = sqrtf(R * R - dy * dy);   // nur der sichtbare Kreis
    float lo = M - half, hi = M + half;
    const float u0 = M - r.c * M + r.s * dy, v0 = M + r.s * M + r.c * dy;   // Quelle für X = 0
    rotClip(u0, r.c, x1 - 1, x2 + 1, lo, hi);
    rotClip(v0, -r.s, y1 - 1, y2 + 1, lo, hi);
    const int a = std::max(0, (int)floorf(lo)), b = std::min(ROT_SIZE - 1, (int)ceilf(hi));
    if (hi < lo || a > b) continue;
    rowMin = std::min(rowMin, y);
    rowMax = std::max(rowMax, y);

    // Immer von X = 0 aus rechnen: So liefert jeder Teilbereich dieselben Pixel.
    // 1024 = halbe Mischstufe, rundet statt abzuschneiden.
    int32_t u = (int32_t)lroundf(u0 * 65536) + 1024 + du * a;
    int32_t v = (int32_t)lroundf(v0 * 65536) + 1024 + dv * a;
    uint16_t *out = dst + y * ROT_SIZE + a;
    for (int x = a; x <= b; x++, u += du, v += dv) {
      const int32_t cu = std::clamp<int32_t>(u, 0, ((ROT_SIZE - 1) << 16) - 1);
      const int32_t cv = std::clamp<int32_t>(v, 0, ((ROT_SIZE - 1) << 16) - 1);
      const uint16_t *p = src + (cv >> 16) * ROT_SIZE + (cu >> 16);
      const uint16_t p0 = p[0], p1 = p[1], p2 = p[ROT_SIZE], p3 = p[ROT_SIZE + 1];
      if (p0 == p1 && p0 == p2 && p0 == p3) {   // einfarbige Fläche, der häufigste Fall
        *out++ = p0;
        continue;
      }
      const uint32_t wu = (cu >> 11) & 31, wv = (cv >> 11) & 31;
      const uint32_t m = rotMix(rotMix(rotSpread(p0), rotSpread(p1), wu),
                                rotMix(rotSpread(p2), rotSpread(p3), wu), wv);
      *out++ = (uint16_t)(m | (m >> 16));
    }
  }
}

// LVGL liefert große Flächen in Streifen. Würde jeder Streifen einzeln gedreht, liefe
// der Bildaufbau sichtbar durch, mit Resten des alten Bilds an den Kanten. Darum werden
// sie gesammelt und zusammen gedreht. Getrennte Flächen bleiben getrennt.
struct RotateBatch {
  int x1 = 0, y1 = 0, x2 = -1, y2 = -1;   // gesammelte Fläche, leer bei x2 < x1
  int rowMin = ROT_SIZE, rowMax = -1;     // schon beschriebene Zeilen

  // src muss den Streifen schon enthalten
  void add(const uint16_t *src, uint16_t *dst, const Rotation &r, int ax1, int ay1, int ax2, int ay2) {
    if (ax1 == x1 && ax2 == x2 && ay1 == y2 + 1) {
      y2 = ay2;
      return;
    }
    draw(src, dst, r);
    x1 = ax1;
    y1 = ay1;
    x2 = ax2;
    y2 = ay2;
  }
  void draw(const uint16_t *src, uint16_t *dst, const Rotation &r) {
    if (x2 >= x1) rotateArea(src, dst, r, x1, y1, x2, y2, rowMin, rowMax);
    x2 = x1 - 1;
  }
};
