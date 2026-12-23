#pragma once
// Aktuelle Schicht wie im LCD-Projekt: zuerst Klippers eigene Angabe
// (SET_PRINT_STATS_INFO), sonst aus den Dateidaten und der Höhe berechnet.

#include <ArduinoJson.h>
#include <algorithm>
#include <cmath>

struct LayerMeta {
  float height = 0, first = 0, object = 0;   // mm
  int count = 0;
};

inline LayerMeta layerMeta(JsonObjectConst m) {
  LayerMeta r;
  r.height = m["layer_height"] | 0.0f;
  r.first = m["first_layer_height"] | 0.0f;
  if (r.first <= 0) r.first = r.height;
  r.object = m["object_height"] | 0.0f;
  r.count = m["layer_count"] | 0;
  return r;
}

// status = Antwort von objects/query. false = unbekannt.
inline bool layersFrom(JsonObjectConst status, const LayerMeta &m, int &current, int &total) {
  JsonVariantConst info = status["print_stats"]["info"];
  JsonVariantConst cur = info["current_layer"], tot = info["total_layer"];
  JsonVariantConst z = status["gcode_move"]["gcode_position"][2];
  total = tot.is<float>() ? (int)tot.as<float>() : m.count;
  if (total <= 0 && m.height > 0 && m.object > 0) total = (int)lroundf((m.object - m.first) / m.height) + 1;
  if (total <= 0) return false;
  if (cur.is<float>()) current = (int)cur.as<float>();
  else if (m.height > 0 && z.is<float>()) {
    const bool started = (status["print_stats"]["print_duration"] | 0.0f) > 0;
    current = started ? (int)lroundf((z.as<float>() - m.first) / m.height) + 1 : 0;
  } else return false;
  current = std::clamp(current, 0, total);
  return true;
}
