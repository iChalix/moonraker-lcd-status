#pragma once
// Vorschaubild der Druckdatei: PNG entpacken und auf die Statusanzeige verkleinern.
// Slicer betten PNG mit 8 Bit je Kanal ein, RGB oder RGBA ohne Interlacing.
// Alles andere wird abgelehnt, dann bleibt die Anzeige ohne Bild.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "Rotate.h"

#ifndef THUMB_BOXES   // KlipperTablet legt eigene Größen in seiner config.h fest
static constexpr int THUMB_W = 128, THUMB_H = 72;      // Platz neben der Prozentzahl
static constexpr int FILE_THUMB_W = 184, FILE_THUMB_H = 104;   // und in der Dateiauswahl
static constexpr int BIG_THUMB_D = 432;                // Diagonale der großen Ansicht im runden Display
#endif
static constexpr int THUMB_MIN = 64;                   // kleinere Bilder sind nur Symbole
static constexpr int THUMB_MAX = 640;                  // größere kosten zu viel Speicher
static constexpr size_t THUMB_FILE_MAX = 512 * 1024;

inline uint32_t be32(const uint8_t *p) {
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// Entpackt einen Deflate-Strom (RFC 1951). Liest und schreibt nie über die Puffer hinaus.
class Inflate {
 public:
  Inflate(const uint8_t *in, size_t inLen, uint8_t *out, size_t outLen)
      : in(in), inLen(inLen), out(out), outLen(outLen) {}

  // true = out ist genau voll geworden
  bool run() {
    int last;
    do {
      last = bits(1);
      switch (bits(2)) {
        case 0: stored(); break;
        case 1: fixedCodes(); break;
        case 2: dynamicCodes(); break;
        default: bad = true;
      }
    } while (!last && !bad);
    return !bad && outPos == outLen;
  }

 private:
  struct Huffman {
    uint16_t count[16], symbol[288];
    void build(const uint8_t *lengths, int n) {
      memset(count, 0, sizeof(count));
      for (int i = 0; i < n; i++) count[lengths[i]]++;
      count[0] = 0;
      uint16_t at[16] = {};
      for (int i = 1; i < 15; i++) at[i + 1] = at[i] + count[i];
      for (int i = 0; i < n; i++) if (lengths[i]) symbol[at[lengths[i]]++] = i;
    }
  };

  const uint8_t *in; size_t inLen, inPos = 0;
  uint8_t *out; size_t outLen, outPos = 0;
  uint32_t hold = 0;
  int held = 0;
  bool bad = false;
  Huffman lit, dist;

  int bits(int n) {
    while (held < n) {
      if (inPos >= inLen) { bad = true; return 0; }
      hold |= (uint32_t)in[inPos++] << held;
      held += 8;
    }
    const int v = hold & ((1u << n) - 1);
    hold >>= n;
    held -= n;
    return v;
  }

  int decode(const Huffman &h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16 && !bad; len++) {
      code |= bits(1);
      const int c = h.count[len];
      if (code - c < first) return h.symbol[index + code - first];
      index += c;
      first = (first + c) << 1;
      code <<= 1;
    }
    bad = true;
    return 0;
  }

  void stored() {
    hold = 0;
    held = 0;
    if (inLen - inPos < 4) { bad = true; return; }
    const size_t n = in[inPos] | in[inPos + 1] << 8, inv = in[inPos + 2] | in[inPos + 3] << 8;
    inPos += 4;
    if ((n ^ inv) != 0xFFFF || inLen - inPos < n || outLen - outPos < n) { bad = true; return; }
    memcpy(out + outPos, in + inPos, n);
    inPos += n;
    outPos += n;
  }

  void fixedCodes() {
    uint8_t l[288];
    for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
    lit.build(l, 288);
    memset(l, 5, 30);
    dist.build(l, 30);
    data();
  }

  void dynamicCodes() {
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const int nLit = bits(5) + 257, nDist = bits(5) + 1, nLen = bits(4) + 4;
    if (nLit > 286 || nDist > 30) { bad = true; return; }
    uint8_t l[320] = {};
    for (int i = 0; i < nLen; i++) l[order[i]] = bits(3);
    lit.build(l, 19);
    memset(l, 0, sizeof(l));
    for (int i = 0; i < nLit + nDist && !bad;) {
      const int s = decode(lit);
      if (s < 16) { l[i++] = s; continue; }
      if (s == 16 && !i) { bad = true; return; }
      const uint8_t v = s == 16 ? l[i - 1] : 0;
      int n = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7);
      if (i + n > nLit + nDist) { bad = true; return; }
      while (n--) l[i++] = v;
    }
    if (bad) return;
    dist.build(l + nLit, nDist);
    lit.build(l, nLit);
    data();
  }

  void data() {
    static const uint16_t lenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t lenBits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t distBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    while (!bad) {
      int s = decode(lit);
      if (bad || s == 256) return;
      if (s < 256) {
        if (outPos >= outLen) { bad = true; return; }
        out[outPos++] = s;
        continue;
      }
      s -= 257;
      if (s >= 29) { bad = true; return; }
      size_t n = lenBase[s] + bits(lenBits[s]);
      const int d = decode(dist);
      if (bad || d >= 30) { bad = true; return; }
      const size_t back = distBase[d] + bits(d < 4 ? 0 : d / 2 - 1);
      if (bad || back > outPos || n > outLen - outPos) { bad = true; return; }
      for (; n; n--, outPos++) out[outPos] = out[outPos - back];
    }
  }
};

struct PngInfo {
  int w = 0, h = 0, channels = 0;
  size_t rawSize() const { return (size_t)h * (w * channels + 1); }   // je Zeile ein Filterbyte
};

inline bool pngInfo(const uint8_t *png, size_t len, PngInfo &i) {
  static const uint8_t magic[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
  if (len < 33 || memcmp(png, magic, 8) || memcmp(png + 12, "IHDR", 4)) return false;
  const uint32_t w = be32(png + 16), h = be32(png + 20);
  if (!w || !h || w > THUMB_MAX || h > THUMB_MAX) return false;
  if (png[24] != 8 || (png[25] != 2 && png[25] != 6) || png[28]) return false;
  i.w = w;
  i.h = h;
  i.channels = png[25] == 6 ? 4 : 3;
  return true;
}

// Die Bilddaten stehen in einem oder mehreren IDAT-Blöcken; sie werden in png
// selbst zusammengeschoben. raw braucht rawSize() Bytes.
inline bool pngDecode(uint8_t *png, size_t len, const PngInfo &i, uint8_t *raw) {
  size_t idat = 0;
  for (size_t p = 8; p + 12 <= len;) {
    const size_t n = be32(png + p);
    if (n > len - p - 12) return false;
    const bool data = !memcmp(png + p + 4, "IDAT", 4), end = !memcmp(png + p + 4, "IEND", 4);
    if (data) {
      memmove(png + idat, png + p + 8, n);
      idat += n;
    }
    if (end) break;
    p += n + 12;
  }
  if (idat < 6 || (png[0] & 15) != 8 || (png[1] & 32)) return false;   // zlib-Kopf
  if (!Inflate(png + 2, idat - 2, raw, i.rawSize()).run()) return false;

  // Zeilenfilter rückgängig machen
  const int bpp = i.channels, stride = i.w * bpp;
  for (int y = 0; y < i.h; y++) {
    uint8_t *row = raw + (size_t)y * (stride + 1) + 1;
    const uint8_t *up = y ? row - stride - 1 : nullptr;
    const uint8_t filter = row[-1];
    if (filter > 4) return false;
    for (int x = 0; x < stride; x++) {
      const int a = x >= bpp ? row[x - bpp] : 0, b = up ? up[x] : 0, c = up && x >= bpp ? up[x - bpp] : 0;
      int add = 0;
      if (filter == 1) add = a;
      else if (filter == 2) add = b;
      else if (filter == 3) add = (a + b) / 2;
      else if (filter == 4) {
        const int pa = abs(b - c), pb = abs(a - c), pc = abs(a + b - 2 * c);
        add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      }
      row[x] += add;
    }
  }
  return true;
}

// Größe, in der ein Bild in das Feld passt, ohne es zu verzerren oder zu vergrößern
inline void thumbFit(int w, int h, int boxW, int boxH, int &tw, int &th) {
  const float k = std::min({(float)boxW / w, (float)boxH / h, 1.0f});
  tw = std::max(1, (int)lroundf(w * k));
  th = std::max(1, (int)lroundf(h * k));
}

// Größe der großen Ansicht: Die Ecken liegen auf dem Kreis, höchstens doppelt vergrößert
inline void thumbFitBig(int w, int h, int &tw, int &th) {
  const float k = std::min(BIG_THUMB_D / sqrtf((float)(w * w + h * h)), 2.0f);
  tw = std::max(1, (int)(w * k));
  th = std::max(1, (int)(h * k));
}

// Deckkraft an den abgerundeten Ecken, 0..1
inline float thumbEdge(int x, int y, int tw, int th, float radius) {
  const float dx = std::max({radius - x - 0.5f, x + 0.5f - (tw - radius), 0.0f});
  const float dy = std::max({radius - y - 0.5f, y + 0.5f - (th - radius), 0.0f});
  return std::clamp(radius + 0.5f - sqrtf(dx * dx + dy * dy), 0.0f, 1.0f);
}

// Vergrößert weich (bilinear) nach B, G, R, A und rundet die Ecken ab
inline void thumbEnlarge(const uint8_t *raw, const PngInfo &i, uint8_t *out, int tw, int th, float radius = 16) {
  const int stride = i.w * i.channels + 1;
  for (int y = 0; y < th; y++) {
    const float v = std::clamp((y + 0.5f) * i.h / th - 0.5f, 0.0f, (float)(i.h - 1));
    const int y0 = (int)v, y1 = std::min(y0 + 1, i.h - 1);
    for (int x = 0; x < tw; x++, out += 4) {
      const float u = std::clamp((x + 0.5f) * i.w / tw - 0.5f, 0.0f, (float)(i.w - 1));
      const int x0 = (int)u, x1 = std::min(x0 + 1, i.w - 1);
      const float fx = u - x0, fy = v - y0;
      const struct { int x, y; float f; } from[4] = {
        {x0, y0, (1 - fx) * (1 - fy)}, {x1, y0, fx * (1 - fy)}, {x0, y1, (1 - fx) * fy}, {x1, y1, fx * fy}};
      float r = 0, g = 0, b = 0, a = 0;
      for (const auto &c : from) {
        const uint8_t *p = raw + (size_t)c.y * stride + 1 + c.x * i.channels;
        const float pa = c.f * (i.channels == 4 ? p[3] : 255);
        r += p[0] * pa; g += p[1] * pa; b += p[2] * pa; a += pa;
      }
      const auto byte = [](float value) { return (uint8_t)std::clamp(value + 0.5f, 0.0f, 255.0f); };
      out[0] = a > 0 ? byte(b / a) : 0;
      out[1] = a > 0 ? byte(g / a) : 0;
      out[2] = a > 0 ? byte(r / a) : 0;
      out[3] = byte(a * thumbEdge(x, y, tw, th, radius));
    }
  }
}

// Verkleinert mit Flächenmittel nach B, G, R, A (LVGL ARGB8888) und rundet die Ecken ab
inline void thumbScale(const uint8_t *raw, const PngInfo &i, uint8_t *out, int tw, int th, float radius = 10) {
  const int stride = i.w * i.channels + 1;
  for (int y = 0; y < th; y++) {
    const int y0 = y * i.h / th, y1 = std::max(y0 + 1, (y + 1) * i.h / th);
    for (int x = 0; x < tw; x++, out += 4) {
      const int x0 = x * i.w / tw, x1 = std::max(x0 + 1, (x + 1) * i.w / tw);
      uint32_t r = 0, g = 0, b = 0, a = 0;
      for (int v = y0; v < y1; v++) {
        const uint8_t *p = raw + (size_t)v * stride + 1 + x0 * i.channels;
        for (int u = x0; u < x1; u++, p += i.channels) {
          const uint32_t pa = i.channels == 4 ? p[3] : 255;
          r += p[0] * pa; g += p[1] * pa; b += p[2] * pa; a += pa;
        }
      }
      const float edge = thumbEdge(x, y, tw, th, radius);
      out[0] = a ? b / a : 0;
      out[1] = a ? g / a : 0;
      out[2] = a ? r / a : 0;
      out[3] = (uint8_t)lroundf(edge * a / ((y1 - y0) * (x1 - x0)));
    }
  }
}

// Für den Zoom: B, G, R, A auf einfarbigen Grund (0xRRGGBB) legen, Ergebnis RGB565
inline void thumbFlatten(const uint8_t *px, int count, uint32_t bg, uint16_t *out) {
  const int br = bg >> 16 & 255, bgr = bg >> 8 & 255, bb = bg & 255;
  for (; count--; px += 4) {
    const int a = px[3], n = 255 - a;
    const int b = (px[0] * a + bb * n) / 255, g = (px[1] * a + bgr * n) / 255, r = (px[2] * a + br * n) / 255;
    *out++ = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
  }
}

// Ein Zoomschritt: skaliert src weich auf w x h, nur mit ganzen Zahlen
inline void thumbFrame(const uint16_t *src, int sw, int sh, uint16_t *out, int w, int h) {
  if (w == sw && h == sh) {
    memcpy(out, src, (size_t)w * h * 2);
    return;
  }
  const int32_t du = (sw << 16) / w, dv = (sh << 16) / h;
  const int32_t maxU = ((sw - 1) << 16) - 1, maxV = ((sh - 1) << 16) - 1;
  int32_t v = dv / 2 - 32768;
  for (int y = 0; y < h; y++, v += dv) {
    const int32_t cv = std::clamp<int32_t>(v, 0, std::max<int32_t>(maxV, 0));
    const uint16_t *row = src + (cv >> 16) * sw;
    const int below = sh > 1 ? sw : 0, right = sw > 1 ? 1 : 0;
    const uint32_t wv = (cv >> 11) & 31;
    int32_t u = du / 2 - 32768;
    for (int x = 0; x < w; x++, u += du) {
      const int32_t cu = std::clamp<int32_t>(u, 0, std::max<int32_t>(maxU, 0));
      const uint16_t *p = row + (cu >> 16);
      const uint32_t wu = (cu >> 11) & 31;
      const uint32_t m = rotMix(rotMix(rotSpread(p[0]), rotSpread(p[right]), wu),
                                rotMix(rotSpread(p[below]), rotSpread(p[below + right]), wu), wv);
      *out++ = (uint16_t)(m | (m >> 16));
    }
  }
}

// Welches Bild der Datei passt am besten? Das kleinste, das das Feld füllt, sonst
// das größte. Rückgabe: besser als das bisher beste (bw x bh, 0 = noch keins)?
inline bool thumbBetter(int w, int h, int bw, int bh, int boxW, int boxH) {
  if (std::max(w, h) < THUMB_MIN || w > THUMB_MAX || h > THUMB_MAX) return false;
  if (!bw) return true;
  const bool fills = w >= boxW || h >= boxH, bestFills = bw >= boxW || bh >= boxH;
  if (fills != bestFills) return fills;
  return fills ? w * h < bw * bh : w * h > bw * bh;
}
