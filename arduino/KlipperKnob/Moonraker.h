#pragma once
#include <Arduino.h>
#include "config.h"
#include "BedMesh.h"
#include "Tools.h"
#include "CameraView.h"
#include "PiStats.h"
#include "Thumb.h"

// Zustand von Klipper selbst (webhooks.state)
enum class KlippyState : uint8_t { Offline, Startup, Ready, Shutdown, Error };

// Zustand des Druckauftrags (print_stats.state)
enum class PrintState : uint8_t { Unknown, Standby, Printing, Paused, Complete, Cancelled, Error };

// Heizt noch auf. Der Abstand fängt das normale Schwanken der Regelung ab.
inline bool heatingUp(float temp, float target) { return target > 0 && temp < target - 4; }

struct PrinterStatus {
  bool hostSet = false;             // ein Drucker ist ausgewählt
  char host[48] = "";               // Adresse des gewählten Druckers
  uint16_t port = 0;
  bool setupMode = false;           // Einrichtungs-WLAN ist offen
  char apName[32] = "";             // dessen Name
  char ssid[33] = "";               // gespeichertes Heim-WLAN
  bool wifiOk = false;
  bool apiOk = false;               // Moonraker erreichbar
  bool complete = false;            // nach der Auswahl ist alles einmal geladen, auch das Vorschaubild
  KlippyState klippy = KlippyState::Offline;
  PrintState print = PrintState::Unknown;
  bool busy = false;                // Homing, Bewegung oder Makro, auch ohne Druckauftrag

  float hotend = 0, hotendTarget = 0;
  float bed = 0, bedTarget = 0;
  float progress = 0;               // 0..1
  float printDuration = 0;          // Sekunden reine Druckzeit
  float totalDuration = 0;          // Sekunden seit dem Start, mit Aufheizen und Pausen
  float remaining = -1;             // geschätzte Restzeit in Sekunden, -1 = unbekannt
  int layer = 0, layerTotal = 0;    // aktuelle Schicht, 0 insgesamt = unbekannt
  float height = -1;                // gedruckte Höhe in mm, -1 = unbekannt
  float heightTotal = 0;            // Höhe des Modells in mm, 0 = unbekannt
  float speedFactor = 1;            // 1.0 = 100 %
  float extrudeFactor = 1;
  float zOffset = 0;                // gcode_move.homing_origin[2]
  float fanSpeed = 0;               // 0..1

  char homedAxes[4] = "";

  // Was der Drucker kann; wird beim Verbinden aus Klipper gelesen
  bool capsLoaded = false;
  bool hasZTilt = false, hasQgl = false, hasBedMesh = false;
  bool hasLoadMacro = false, hasUnloadMacro = false;
  bool zProbe = false;              // Z-Endstop ist die Sonde
  bool zTiltApplied = false, qglApplied = false;
  char meshProfile[24] = "";        // aktives Bed-Mesh-Profil, leer = keins
  ToolCaps tools;                   // Werkzeugwechsler oder mehrere Extruder
  int toolActive = TOOL_UNKNOWN;    // Werkzeug am Kopf
  int maxHotend = MAX_HOTEND_TEMP, maxBed = MAX_BED_TEMP;
  int minExtrude = 170;             // min_extrude_temp
  float extrudeChunk = 50;          // max_extrude_only_distance
  static constexpr int MAX_FANS = 4;
  int fanCount = 0;                 // [fan_generic]-Lüfter
  char fanNames[MAX_FANS][24] = {};
  float fanSpeeds[MAX_FANS] = {};
  char filename[96] = "";
  uint32_t thumbSeq = 0;            // Vorschaubild der Datei, 0 = keins; zählt bei jedem neuen hoch
  char message[96] = "";            // Klipper-Meldung bei Fehlern
  char note[96] = "";               // Anzeigetext per M117
  CameraConfig camera;              // erste Webcam aus Moonraker
  PiStats pi;                       // Rechner unter dem Drucker
  char ip[16] = "";

  // Letzte Fehlermeldung eines Befehls; errorSeq zählt hoch, wenn eine neue kommt.
  char lastError[96] = "";
  uint32_t errorSeq = 0;
};

static constexpr int MAX_FILES = 25;
struct FileList {
  bool loading = false;
  bool ok = false;
  uint32_t seq = 0;                 // zählt hoch, wenn eine neue Liste geladen wurde
  int count = 0;
  char paths[MAX_FILES][96];        // neueste zuerst, Pfad relativ zu gcodes/
};

// Druckerauswahl: alle gefundenen Drucker mit ihrem Zustand
static constexpr int MAX_FOUND = 8;
enum class FoundState : uint8_t {
  Ready, Printing, Paused, Complete, Starting, KlipperError, KlipperOff, Locked,
  Busy, Heating
};
struct FoundPrinter {
  char name[32];                    // Hostname laut Moonraker, sonst IP
  char host[16];                    // IP-Adresse
  uint16_t port;
  FoundState state;
  uint8_t progress;                 // 0..100 beim Drucken
  int16_t hotend, bed;              // Grad, -1 = unbekannt
  uint32_t seenAt;
};
struct Discovery {
  bool active = false;              // Auswahl offen, der Netzwerk-Task sucht
  bool scanning = false;            // Netzscan läuft
  int scanProgress = 0;             // 0..100
  uint32_t seq = 0;                 // zählt bei jeder Änderung hoch
  int count = 0;
  FoundPrinter items[MAX_FOUND];    // nach Namen sortiert
};

// Startet WLAN und den Netzwerk-Task auf Core 0.
void moonrakerBegin();

// Threadsichere Kopien des letzten Stands.
PrinterStatus moonrakerStatus();
void moonrakerFiles(FileList &out);
void moonrakerMesh(BedMesh &out);
// Vorschaubild als ARGB8888, px braucht THUMB_W * THUMB_H * 4 Bytes. false = keins
bool moonrakerThumb(uint8_t *px, int &w, int &h);
// Vorschaubild einer beliebigen Datei, für die Dateiauswahl oder groß. Bei Ready
// gehört px dem Aufrufer (heap_caps_free), ein zweites Mal gibt es das Bild nicht.
enum class FileThumb : uint8_t { Loading, None, Ready };
bool mrRequestFileThumb(const char *path, bool big);
FileThumb moonrakerFileThumb(const char *path, bool big, uint8_t *&px, int &w, int &h);

// Befehle landen in einer Warteschlange und werden im Hintergrund gesendet.
// Rückgabe false = Warteschlange voll.
bool mrGcode(const char *script);
bool mrPause();
bool mrResume();
bool mrCancel();
bool mrEmergencyStop();
bool mrFirmwareRestart();
bool mrStartPrint(const char *path);
bool mrRequestFiles();
bool mrRequestMesh();   // Ergebnis über moonrakerMesh, seq zählt dann hoch

// Druckerauswahl öffnen: Der Netzwerk-Task sucht dann laufend und
// aktualisiert den Zustand aller Drucker. rescan = Netz neu durchsuchen.
// mrSelectPrinter beendet die Auswahl; die Wahl wird gespeichert.
bool mrChooser(bool rescan);
// POST ohne Inhalt an Moonraker, z. B. "/printer/restart" oder "/machine/reboot"
bool mrPost(const char *path, const char *what);
bool mrSelectPrinter(const char *host, uint16_t port);

// Einrichtungs-WLAN öffnen, um ein anderes Heimnetz einzutragen.
bool mrWifiSetup();
void moonrakerDiscovery(Discovery &out);
