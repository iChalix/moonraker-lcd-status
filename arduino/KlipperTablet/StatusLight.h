#pragma once
// Statuslicht: Zustand des Druckers auf 8 Segmente rechnen.
// Ohne Arduino-Funktionen, damit es sich am Rechner testen lässt.

#include <math.h>
#include <stdint.h>
#include "Leds.h"
#include "Moonraker.h"
#include "Themes.h"

static constexpr int LIGHT_SEGMENTS = 8;

enum class Light : uint8_t { Off, Idle, Heating, Printing, Paused, Done, Fault };

inline Light lightFor(const PrinterStatus &s) {
  if (!s.wifiOk || !s.hostSet || !s.apiOk) return Light::Off;
  if (s.klippy == KlippyState::Shutdown || s.klippy == KlippyState::Error) return Light::Fault;
  if (s.klippy != KlippyState::Ready) return Light::Off;
  switch (s.print) {
    case PrintState::Paused: return Light::Paused;   // auch bei fehlendem Filament
    case PrintState::Error: return Light::Fault;
    default: break;
  }
  // Ein Auftrag meldet schon beim Aufheizen "printing". Erst mit dem ersten Filament
  // zählt print_duration, danach heizt höchstens noch ein Werkzeugwechsel nach.
  const bool heating = heatingUp(s.hotend, s.hotendTarget) || heatingUp(s.bed, s.bedTarget);
  if (s.print == PrintState::Printing) return heating && s.printDuration <= 0 ? Light::Heating : Light::Printing;
  if (heating) return Light::Heating;
  return s.print == PrintState::Complete ? Light::Done : Light::Idle;
}

// Farben aller Segmente zum Zeitpunkt now (ms)
inline void lightSegments(const PrinterStatus &s, const Theme &t, int percent, float maxMa, int leds,
                          uint32_t now, LedColor out[LIGHT_SEGMENTS]) {
  const Light l = lightFor(s);
  uint32_t rgb = 0;
  float level = 1;
  switch (l) {
    case Light::Off: break;
    case Light::Idle: rgb = t.accent; break;
    case Light::Heating:
      rgb = 0xFF6A13;
      level = 0.55f - 0.45f * cosf(now % 3000 / 3000.0f * 2 * (float)M_PI);   // 0,1 bis 1
      break;
    case Light::Printing: rgb = t.accent; break;
    case Light::Paused: rgb = 0xFFB400; level = now % 1200 < 600 ? 1 : 0; break;
    case Light::Done: rgb = 0x20E050; break;
    case Light::Fault: rgb = 0xFF1010; break;
  }
  const LedColor c = ledColor(rgb, l == Light::Off ? 0 : percent, leds, maxMa);
  for (int i = 0; i < LIGHT_SEGMENTS; i++) {
    float k = level;
    if (l == Light::Printing) {   // das laufende Segment wird allmählich heller
      k = s.progress * LIGHT_SEGMENTS - i;
      k = k < 0 ? 0 : k > 1 ? 1 : k;
      if (i == 0 && k < 0.15f) k = 0.15f;   // am Anfang nicht ganz dunkel
    }
    out[i] = {(uint8_t)(c.r * k), (uint8_t)(c.g * k), (uint8_t)(c.b * k)};
  }
}

// LED-Test: erst alle Segmente rot, grün, blau und weiß (je 2 s), dann jedes einzeln (je 1 s),
// zuletzt alles aus. ms = Zeit seit dem Start, beginnt danach von vorn.
// Rückgabe: Schritt 0 bis 3 = Farben, 4 bis 11 = Segmente, 12 = aus
static constexpr uint32_t LIGHT_TEST_MS = 4 * 2000 + LIGHT_SEGMENTS * 1000 + 1000;
inline uint32_t lightTestColor(int step) {
  static constexpr uint32_t colors[] = {0xFF0000, 0x00FF00, 0x0000FF};
  return step < 3 ? colors[step] : step < 4 + LIGHT_SEGMENTS ? 0xFFFFFF : 0;
}
inline bool lightTestOn(int step, int segment) { return step < 4 || step - 4 == segment; }
inline int lightTest(uint32_t ms, float maxMa, int leds, LedColor out[LIGHT_SEGMENTS]) {
  ms %= LIGHT_TEST_MS;
  const int step = ms < 8000 ? ms / 2000 : 4 + (ms - 8000) / 1000;
  const LedColor c = ledColor(lightTestColor(step), 100, leds, maxMa);
  for (int i = 0; i < LIGHT_SEGMENTS; i++) out[i] = lightTestOn(step, i) ? c : LedColor();
  return step;
}
