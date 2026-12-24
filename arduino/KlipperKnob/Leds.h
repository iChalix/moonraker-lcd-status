#pragma once
// Gehäuselicht: WS2812B-Streifen in der Farbe des Themas.
// Hier steht nur das Rechnen, die Ausgabe an den Pin liegt in KlipperKnob.ino.

#include <math.h>
#include <stdint.h>

struct LedColor {
  uint8_t r = 0, g = 0, b = 0;
  bool operator==(const LedColor &o) const { return r == o.r && g == o.g && b == o.b; }
};

// Strom des ganzen Streifens in mA: etwa 20 mA je Farbe bei voller Helligkeit,
// dazu 1 mA je LED für den eingebauten Chip.
inline float ledCurrent(LedColor c, int count) {
  return count * (1.0f + (c.r + c.g + c.b) * 20.0f / 255.0f);
}

// Bildschirmfarbe (0xRRGGBB) und Helligkeit in Prozent in LED-Werte umrechnen.
// LEDs leuchten linear, darum die Gammakorrektur: Sonst wirken alle Farben blass.
// 100 % ist die hellste Farbe, die mit maxMa möglich ist. So bringt jede Stufe etwas,
// und der Farbton bleibt gleich.
inline LedColor ledColor(uint32_t rgb, int percent, int count, float maxMa) {
  LedColor out;
  if (percent <= 0 || count <= 0) return out;
  if (percent > 100) percent = 100;
  float v[3], sum = 0;
  for (int i = 0; i < 3; i++) {
    v[i] = powf(((rgb >> (16 - 8 * i)) & 0xFF) / 255.0f, 2.2f);
    sum += v[i];
  }
  const float room = maxMa / count - 1.0f;      // mA je LED für die Farben
  float k = 255.0f;
  if (room <= 0) k = 0;
  else if (sum * 20.0f > room) k = 255.0f * room / (sum * 20.0f);
  k *= percent / 100.0f;
  out.r = (uint8_t)(v[0] * k);
  out.g = (uint8_t)(v[1] * k);
  out.b = (uint8_t)(v[2] * k);
  return out;
}

// Farbe der LED Nummer i. Hinter dem Ende bleibt alles dunkel, damit nach dem
// Verkleinern der Anzahl keine LED weiterleuchtet.
inline LedColor ledAt(int i, int count, bool mark, LedColor c) {
  if (i >= count) return {};
  if (mark && i == count - 1) return {40, 40, 40};
  return c;
}

// Weicher Übergang zwischen zwei Farben
class LedFade {
 public:
  static constexpr uint32_t FADE_MS = 500;
  void to(LedColor c, uint32_t now) {
    if (c == target_) return;
    from_ = at(now);
    target_ = c;
    start_ = now;
  }
  LedColor at(uint32_t now) const {
    const uint32_t t = now - start_;
    if (t >= FADE_MS) return target_;
    auto mix = [t](uint8_t a, uint8_t b) { return (uint8_t)(a + ((int)b - a) * (int)t / (int)FADE_MS); };
    return {mix(from_.r, target_.r), mix(from_.g, target_.g), mix(from_.b, target_.b)};
  }

 private:
  LedColor from_, target_;
  uint32_t start_ = 0;
};
