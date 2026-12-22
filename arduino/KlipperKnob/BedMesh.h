#pragma once
// Bed Mesh: Messwerte aus Moonrakers Antwort lesen und als Farbkarte zeichnen.
// Ohne LVGL und ohne Arduino-Funktionen, damit es sich am Rechner testen lässt.

#include <ArduinoJson.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

static constexpr int MESH_MAX = 50;  // Punkte je Achse, dichtere Meshes werden ausgedünnt

struct BedMesh {
  bool ok = false;                  // Daten vorhanden
  uint32_t seq = 0;                 // zählt hoch, wenn eine Antwort da ist
  char profile[24] = "";
  int cols = 0, rows = 0;
  float minX = 0, minY = 0, maxX = 0, maxY = 0;  // vermessener Bereich in mm
  float lo = 0, hi = 0;             // tiefster und höchster Messwert in mm
  float loX = 0, loY = 0, hiX = 0, hiY = 0;      // deren Lage, 0..1 im Bereich
  float z[MESH_MAX * MESH_MAX];     // zeilenweise, Zeile 0 = kleinstes Y (vorne)
};

// m = Klippers Objekt "bed_mesh". false = kein Mesh aktiv oder unlesbar.
inline bool meshFromJson(JsonObjectConst m, BedMesh &out) {
  JsonArrayConst src = m["probed_matrix"];
  if (src.size() < 2 || src[0].size() < 2) src = m["mesh_matrix"];
  const int srcRows = (int)src.size();
  const int srcCols = srcRows ? (int)src[0].size() : 0;
  if (srcRows < 2 || srcCols < 2) return false;

  out.rows = srcRows < MESH_MAX ? srcRows : MESH_MAX;
  out.cols = srcCols < MESH_MAX ? srcCols : MESH_MAX;
  bool first = true;
  int r = 0;
  for (JsonArrayConst line : src) {
    if ((int)line.size() != srcCols) return false;
    int c = 0;
    for (JsonVariantConst v : line) {
      if (!v.is<float>()) return false;
      const float z = v.as<float>();
      // Tief- und Hochpunkt aus allen Werten, auch aus ausgedünnten
      if (first || z < out.lo) {
        out.lo = z;
        out.loX = (float)c / (srcCols - 1);
        out.loY = (float)r / (srcRows - 1);
      }
      if (first || z > out.hi) {
        out.hi = z;
        out.hiX = (float)c / (srcCols - 1);
        out.hiY = (float)r / (srcRows - 1);
      }
      first = false;
      const int tr = r * (out.rows - 1) / (srcRows - 1);
      const int tc = c * (out.cols - 1) / (srcCols - 1);
      out.z[tr * out.cols + tc] = z;
      c++;
    }
    r++;
  }

  out.minX = m["mesh_min"][0] | 0.0f;
  out.minY = m["mesh_min"][1] | 0.0f;
  out.maxX = m["mesh_max"][0] | 0.0f;
  out.maxY = m["mesh_max"][1] | 0.0f;
  strlcpy(out.profile, m["profile_name"] | "", sizeof(out.profile));
  return true;
}

// Bildgröße im Seitenverhältnis des Betts, längere Seite = size
inline void meshImageSize(const BedMesh &m, int size, int &w, int &h) {
  const float dx = m.maxX - m.minX, dy = m.maxY - m.minY;
  w = h = size;
  if (dx <= 0 || dy <= 0) return;
  if (dx > dy) h = (int)lroundf(size * dy / dx);
  else w = (int)lroundf(size * dx / dy);
  if (w < size / 4) w = size / 4;
  if (h < size / 4) h = size / 4;
}

inline uint16_t meshRgb565(float r, float g, float b) {
  return (uint16_t)(((int)(r * 31 + 0.5f) << 11) | ((int)(g * 63 + 0.5f) << 5) | (int)(b * 31 + 0.5f));
}

// t = 0 (tief, blau) über türkis, grün, gelb bis 1 (hoch, rot)
inline uint16_t meshColor(float t) {
  static const float stops[5][3] = {
    {0.10f, 0.25f, 0.95f}, {0.10f, 0.75f, 0.90f}, {0.20f, 0.78f, 0.35f},
    {1.00f, 0.80f, 0.10f}, {0.95f, 0.20f, 0.15f}};
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  int i = (int)(t * 4);
  if (i > 3) i = 3;
  const float f = t * 4 - i;
  const float *a = stops[i], *b = stops[i + 1];
  return meshRgb565(a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f);
}

// Ring um einen Punkt: weiß mit schwarzem Rand, auf jeder Farbe sichtbar
inline void meshMark(uint16_t *px, int w, int h, float fx, float fy) {
  const int R = 9;
  int cx = (int)lroundf(fx * (w - 1)), cy = (int)lroundf((1 - fy) * (h - 1));
  // am Rand hereinrücken, damit der Ring ganz zu sehen ist
  cx = cx < R ? R : cx > w - 1 - R ? w - 1 - R : cx;
  cy = cy < R ? R : cy > h - 1 - R ? h - 1 - R : cy;
  for (int y = cy - R; y <= cy + R; y++) {
    for (int x = cx - R; x <= cx + R; x++) {
      const float d = sqrtf((float)((x - cx) * (x - cx) + (y - cy) * (y - cy)));
      if (d > 5.0f && d <= 7.5f) px[y * w + x] = 0xFFFF;
      else if (d > 3.8f && d <= 9.0f) px[y * w + x] = 0x0000;
    }
  }
}

// Zeichnet die Karte nach px (w*h, RGB565). Vorne ist unten, wie man vor dem
// Drucker steht. Unterhalb von 0,1 mm Spanne wird nicht weiter gespreizt,
// sonst sähe ein fast ebenes Bett genauso bunt aus wie ein krummes.
inline void meshDraw(const BedMesh &m, uint16_t *px, int w, int h) {
  const float mid = (m.lo + m.hi) / 2;
  float span = m.hi - m.lo;
  if (span < 0.1f) span = 0.1f;
  for (int y = 0; y < h; y++) {
    const float gy = (float)(h - 1 - y) / (h - 1) * (m.rows - 1);
    int r = (int)gy;
    if (r > m.rows - 2) r = m.rows - 2;
    const float fy = gy - r;
    for (int x = 0; x < w; x++) {
      const float gx = (float)x / (w - 1) * (m.cols - 1);
      int c = (int)gx;
      if (c > m.cols - 2) c = m.cols - 2;
      const float fx = gx - c;
      const float *a = m.z + r * m.cols + c, *b = a + m.cols;
      const float z = (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (b[0] * (1 - fx) + b[1] * fx) * fy;
      px[y * w + x] = meshColor(0.5f + (z - mid) / span);
    }
  }
  meshMark(px, w, h, m.loX, m.loY);
  meshMark(px, w, h, m.hiX, m.hiY);
}
