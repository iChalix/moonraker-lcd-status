#pragma once
// Werkzeuge erkennen: Werkzeugwechsler mit Makros T0, T1, ... oder mehrere
// Extruder. Ohne Arduino, damit es sich am Rechner testen lässt.

#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static constexpr int MAX_TOOLS = 8;
static constexpr int TOOL_NONE = -1;      // Kopf ist leer
static constexpr int TOOL_UNKNOWN = -2;   // der Drucker sagt es nicht

struct ToolCaps {
  int count = 0;            // 0 = keine Werkzeuge gemeldet, sonst 1..MAX_TOOLS
  int extruders = 0;        // [extruder], [extruder1], ...
  uint8_t macros = 0;       // Bit n: es gibt das Makro Tn
  bool lowerCase = false;   // Makros heißen t0, t1, ...
  bool park = false;        // Makro PARK_TOOL
};

// Nummer hinter einem Präfix, -1 wenn dort keine reine Zahl steht
inline int toolNumber(const char *s) {
  if (!*s || strspn(s, "0123456789") != strlen(s) || strlen(s) > 2) return -1;
  return atoi(s);
}

// Einen Eintrag aus printer/objects/list auswerten
inline void toolObject(ToolCaps &t, const char *o) {
  if (!strcmp(o, "extruder")) {
    if (t.extruders < 1) t.extruders = 1;
  } else if (!strncmp(o, "extruder", 8)) {
    const int n = toolNumber(o + 8);
    if (n > 0 && n < MAX_TOOLS && n + 1 > t.extruders) t.extruders = n + 1;
  } else if (!strcasecmp(o, "gcode_macro PARK_TOOL")) {
    t.park = true;
  } else if (!strncasecmp(o, "gcode_macro T", 13)) {
    const int n = toolNumber(o + 13);
    if (n >= 0 && n < MAX_TOOLS) {
      t.macros |= 1 << n;
      if (o[12] == 't') t.lowerCase = true;
    }
  }
}

// Zählt lückenlos ab T0, einzelne Makros wie nur "T5" sind kein Werkzeug
inline void toolFinish(ToolCaps &t) {
  int n = 0;
  while (n < MAX_TOOLS && (t.macros & (1 << n))) n++;
  t.count = n > t.extruders ? n : t.extruders;
}

inline void toolMacroName(const ToolCaps &t, int n, char *out, size_t len) {
  snprintf(out, len, "gcode_macro %c%d", t.lowerCase ? 't' : 'T', n);
}

inline void toolExtruderName(int n, char *out, size_t len) {
  if (n > 0) snprintf(out, len, "extruder%d", n);
  else snprintf(out, len, "extruder");
}

// Aktives Werkzeug: Die Makros merken es sich üblicherweise in "active",
// sonst zählt der aktive Extruder.
inline int toolActive(const ToolCaps &t, JsonObjectConst status) {
  char name[24];
  bool known = false;
  for (int i = 0; i < t.count; i++) {
    if (!(t.macros & (1 << i))) continue;
    toolMacroName(t, i, name, sizeof(name));
    JsonVariantConst v = status[name]["active"];
    if (v.is<bool>() ? v.as<bool>() : v.as<int>() != 0) return i;
    if (!v.isNull()) known = true;
  }
  if (known) return TOOL_NONE;
  if (t.extruders > 1) {
    const char *e = status["toolhead"]["extruder"] | "";
    if (!strcmp(e, "extruder")) return 0;
    if (!strncmp(e, "extruder", 8)) return toolNumber(e + 8) >= 0 ? toolNumber(e + 8) : TOOL_UNKNOWN;
  }
  return TOOL_UNKNOWN;
}

// Befehl, um Werkzeug n zu holen
inline void toolSelectCommand(const ToolCaps &t, int n, char *out, size_t len) {
  if (t.macros & (1 << n)) {
    snprintf(out, len, "T%d", n);
  } else {
    char name[16];
    toolExtruderName(n, name, sizeof(name));
    snprintf(out, len, "ACTIVATE_EXTRUDER EXTRUDER=%s", name);
  }
}
