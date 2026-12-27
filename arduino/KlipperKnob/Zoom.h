#pragma once
// Zoomt ein Bild in einem Durchgang direkt in den Bildspeicher: skalieren, drehen und
// den alten Rand löschen. Über LVGL wären es vier Durchgänge, zu langsam für eine Animation.

#include "Rotate.h"

// Ausschnitt der Animation: Mitte ab Bildmitte und Breite in Pixeln
struct ZoomPlace { float x, y, w; };

struct ZoomImage {
  const uint16_t *px;   // RGB565, am besten im internen Speicher
  int w, h;
  uint16_t bg;          // Farbe außerhalb
};

// Welche Pixel jeder Zeile gerade Bild sind
struct ZoomSpans {
  int16_t from[ROT_SIZE], to[ROT_SIZE];
  void all() {
    for (int y = 0; y < ROT_SIZE; y++) { from[y] = 0; to[y] = ROT_SIZE - 1; }
  }
};

inline ZoomPlace zoomBetween(const ZoomPlace &a, const ZoomPlace &b, float t) {
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.w + (b.w - a.w) * t};
}

// Zeichnet das Bild und füllt, was davon im Bild davor übrig ist. rowMin und rowMax
// melden die beschriebenen Zeilen.
__attribute__((optimize("O3")))
inline void zoomDraw(uint16_t *fb, const ZoomImage &img, const Rotation &r, const ZoomPlace &p, ZoomSpans &old,
                     int &rowMin, int &rowMax) {
  constexpr float M = (ROT_SIZE - 1) / 2.0f;
  constexpr float R = ROT_SIZE / 2.0f;
  const float w = p.w, h = p.w * img.h / img.w;
  const float left = R + p.x - w / 2, top = R + p.y - h / 2;
  const float ku = img.w / w, kv = img.h / h;
  const int32_t du = lroundf(r.c * ku * 65536), dv = lroundf(-r.s * kv * 65536);
  const int32_t maxU = std::max(((img.w - 1) << 16) - 1, 0), maxV = std::max(((img.h - 1) << 16) - 1, 0);
  const int right = img.w > 1 ? 1 : 0, below = img.h > 1 ? img.w : 0;
  rowMin = ROT_SIZE;
  rowMax = -1;
  for (int y = 0; y < ROT_SIZE; y++) {
    const float dy = y - M;
    const float half = sqrtf(R * R - dy * dy);
    float lo = M - half, hi = M + half;
    const float u0 = M - r.c * M + r.s * dy, v0 = M + r.s * M + r.c * dy;   // gerades Bild für X = 0
    rotClip(u0, r.c, left - 0.5f, left + w - 0.5f, lo, hi);
    rotClip(v0, -r.s, top - 0.5f, top + h - 0.5f, lo, hi);
    int a = std::max(0, (int)ceilf(lo)), b = std::min(ROT_SIZE - 1, (int)floorf(hi));
    if (hi < lo || a > b) { a = ROT_SIZE; b = -1; }
    const int oa = old.from[y], ob = old.to[y];
    if (a > b && oa > ob) continue;
    rowMin = std::min(rowMin, y);
    rowMax = y;
    uint16_t *row = fb + y * ROT_SIZE;
    for (int x = oa; x <= std::min(ob, a - 1); x++) row[x] = img.bg;
    for (int x = std::max(oa, b + 1); x <= ob; x++) row[x] = img.bg;
    old.from[y] = a;
    old.to[y] = b;
    if (a > b) continue;

    int32_t u = (int32_t)lroundf(((u0 + r.c * a - left + 0.5f) * ku - 0.5f) * 65536);
    int32_t v = (int32_t)lroundf(((v0 - r.s * a - top + 0.5f) * kv - 0.5f) * 65536);
    uint16_t *out = row + a;
    for (int x = a; x <= b; x++, u += du, v += dv) {
      const int32_t cu = std::clamp<int32_t>(u, 0, maxU), cv = std::clamp<int32_t>(v, 0, maxV);
      const uint16_t *s = img.px + (cv >> 16) * img.w + (cu >> 16);
      const uint32_t m = rotMix(rotMix(rotSpread(s[0]), rotSpread(s[right]), (cu >> 11) & 31),
                                rotMix(rotSpread(s[below]), rotSpread(s[below + right]), (cu >> 11) & 31),
                                (cv >> 11) & 31);
      *out++ = (uint16_t)(m | (m >> 16));
    }
  }
}
