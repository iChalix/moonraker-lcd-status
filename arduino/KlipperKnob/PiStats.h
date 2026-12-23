#pragma once
#include <ArduinoJson.h>

// Zustand des Raspberry Pi, auf dem Moonraker läuft (/machine/proc_stats).
// -1 = unbekannt, z. B. bei älterem Moonraker oder einem anderen Rechner.
struct PiStats {
  float temp = -1;            // CPU in Grad
  float load = -1;            // Auslastung aller Kerne zusammen, 0..100
  float memory = -1;          // belegter Arbeitsspeicher, 0..100
  int8_t undervoltage = -1;   // 1 = Spannung ist gerade zu niedrig
  bool known() const { return temp >= 0 || load >= 0; }
};

constexpr int PI_WARM = 70;   // ab hier gelb
constexpr int PI_HOT = 80;    // ab hier drosselt sich der Pi

inline PiStats piStats(JsonVariantConst r) {
  PiStats p;
  p.temp = r["cpu_temp"] | -1.0f;
  p.load = r["system_cpu_usage"]["cpu"] | -1.0f;
  const float total = r["system_memory"]["total"] | 0.0f;
  if (total > 0) p.memory = 100 * (r["system_memory"]["used"] | 0.0f) / total;
  // "?" heißt: vcgencmd ist nicht nutzbar, der Wert sagt dann nichts aus
  JsonVariantConst t = r["throttled_state"];
  if (t["bits"].is<int>() && strcmp(t["flags"][0] | "", "?")) p.undervoltage = t["bits"].as<int>() & 1;
  return p;
}
