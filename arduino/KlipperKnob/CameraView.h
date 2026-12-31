#pragma once
// Kamerabild auf das runde Display bringen: Adresse auflösen, zuschneiden,
// zoomen, drehen und spiegeln. Ohne Arduino, damit es sich am Rechner testen
// lässt.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static constexpr int CAM_SIZE = 480;
static constexpr int CAM_ZOOMS = 5;
static constexpr int CAM_ZOOM_DEFAULT = 1;
static const char *const CAM_ZOOM_NAMES[CAM_ZOOMS] = {"Ganzes Bild", "Bildfuellend", "1,5x", "2x", "3x"};

struct CameraConfig {
  char url[160] = "";       // Einzelbild (JPEG), leer = keine Kamera
  int rotation = 0;         // Grad im Uhrzeigersinn: 0, 90, 180, 270
  bool flipH = false, flipV = false;
};

// Moonraker liefert die Adresse oft ohne Rechner ("/webcam/?action=snapshot")
// oder mit "localhost". Beides meint den Pi. false = nicht nutzbar.
inline bool cameraUrl(const char *host, const char *snapshot, char *out, size_t len) {
  out[0] = '\0';
  if (!snapshot || !snapshot[0] || !host[0]) return false;
  int n;
  if (strstr(snapshot, "://")) {
    if (strncasecmp(snapshot, "http://", 7)) return false;  // https, rtsp: geht nicht
    const char *rest = snapshot + 7;
    const size_t h = strcspn(rest, ":/?");
    const bool local = (h == 9 && !strncasecmp(rest, "localhost", 9)) || (h == 9 && !strncmp(rest, "127.0.0.1", 9));
    if (local) n = snprintf(out, len, "http://%s%s", host, rest + h);
    else n = snprintf(out, len, "%s", snapshot);
  } else {
    n = snprintf(out, len, "http://%s%s%s", host, snapshot[0] == '/' ? "" : "/", snapshot);
  }
  if (n > 0 && (size_t)n < len) return true;
  out[0] = '\0';
  return false;
}

// Richtung im Kamerabild für einen Schritt nach rechts (rx, ry) und nach unten (dx, dy).
// Wie in Mainsail: erst drehen, dann das Ergebnis spiegeln.
inline void cameraSteps(const CameraConfig &c, int &rx, int &ry, int &dx, int &dy) {
  rx = 1, ry = 0, dx = 0, dy = 1;
  switch (((c.rotation % 360) + 360) % 360) {
    case 90: rx = 0; ry = -1; dx = 1; dy = 0; break;
    case 180: rx = -1; ry = 0; dx = 0; dy = -1; break;
    case 270: rx = 0; ry = 1; dx = -1; dy = 0; break;
    default: break;
  }
  if (c.flipH) { rx = -rx; ry = -ry; }
  if (c.flipV) { dx = -dx; dy = -dy; }
}

// Für rechteckige Displays: das ganze Bild, so groß es in dw x dh passt, sonst schwarz.
inline void cameraFit(const uint16_t *src, int w, int h, uint16_t *dst, int dw, int dh, const CameraConfig &c) {
  int rx, ry, dx, dy;
  cameraSteps(c, rx, ry, dx, dy);
  const int seenW = rx ? w : h, seenH = rx ? h : w;       // nach dem Drehen
  const float scale = fmaxf((float)seenW / dw, (float)seenH / dh);
  const int32_t step = (int32_t)lroundf(scale * 65536);
  for (int y = 0; y < dh; y++) {
    uint16_t *row = dst + y * dw;
    const float u = -(dw - 1) / 2.0f, v = y - (dh - 1) / 2.0f;
    int32_t sx = (int32_t)floorf(((w - 1) / 2.0f + (rx * u + dx * v) * scale + 0.5f) * 65536);
    int32_t sy = (int32_t)floorf(((h - 1) / 2.0f + (ry * u + dy * v) * scale + 0.5f) * 65536);
    for (int x = 0; x < dw; x++, sx += rx * step, sy += ry * step) {
      const int px = sx >> 16, py = sy >> 16;
      row[x] = (unsigned)px < (unsigned)w && (unsigned)py < (unsigned)h ? src[py * w + px] : 0;
    }
  }
}

// Zeichnet src (RGB565) nach dst (CAM_SIZE x CAM_SIZE). Zoom 0 zeigt das ganze
// Bild samt Ecken im Kreis, 1 füllt den Kreis, darüber wird vergrößert.
inline void cameraDraw(const uint16_t *src, int w, int h, uint16_t *dst, const CameraConfig &c, int zoom) {
  static const float factor[CAM_ZOOMS] = {0, 1, 1.5f, 2, 3};
  float scale;  // Bildpunkte der Kamera je Displaypunkt
  if (zoom <= 0 || zoom >= CAM_ZOOMS) scale = sqrtf((float)w * w + (float)h * h) / CAM_SIZE;
  else scale = (float)(w < h ? w : h) / CAM_SIZE / factor[zoom];

  int rx, ry, dx, dy;
  cameraSteps(c, rx, ry, dx, dy);
  const int32_t step = (int32_t)lroundf(scale * 65536);
  const float mid = (CAM_SIZE - 1) / 2.0f;
  for (int y = 0; y < CAM_SIZE; y++) {
    uint16_t *row = dst + y * CAM_SIZE;
    memset(row, 0, CAM_SIZE * 2);
    const float v = y - mid;
    const int half = (int)sqrtf(fmaxf(0, CAM_SIZE * CAM_SIZE / 4.0f - v * v));  // nur im Kreis
    const int x0 = CAM_SIZE / 2 - half, x1 = CAM_SIZE / 2 + half;
    const float u = x0 - mid;
    int32_t sx = (int32_t)(((w - 1) / 2.0f + (rx * u + dx * v) * scale + 0.5f) * 65536);
    int32_t sy = (int32_t)(((h - 1) / 2.0f + (ry * u + dy * v) * scale + 0.5f) * 65536);
    for (int x = x0; x < x1; x++, sx += rx * step, sy += ry * step) {
      const int px = sx >> 16, py = sy >> 16;
      if ((unsigned)px < (unsigned)w && (unsigned)py < (unsigned)h) row[x] = src[py * w + px];
    }
  }
}
