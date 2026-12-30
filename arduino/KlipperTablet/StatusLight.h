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
