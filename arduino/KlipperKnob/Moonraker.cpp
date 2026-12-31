// Moonraker-Anbindung über die HTTP-API.
// Läuft komplett in einem eigenen FreeRTOS-Task, damit die Oberfläche
// nie auf das Netzwerk warten muss.

#include "Moonraker.h"
#include "Layers.h"
#include "WifiSetup.h"
#include "config.h"
#include "HttpDate.h"

#include <esp_heap_caps.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <lwip/sockets.h>
#include <sys/time.h>
#include <time.h>
#include <algorithm>
#include <vector>

#ifndef MDNS_NAME            // KlipperTablet setzt hier seinen eigenen Namen
#define MDNS_NAME "klipperknob"
#endif

namespace {

enum class CmdType : uint8_t {
  Gcode, Pause, Resume, Cancel, EmergencyStop, FirmwareRestart, StartPrint, ListFiles, LoadFileThumb, LoadMesh,
  Chooser, SelectPrinter, WifiSetup, Post
};

struct Command {
  CmdType type;
  uint16_t port;
  char arg[160];
};

constexpr uint32_t PI_STATS_MS = 5000;

QueueHandle_t queue = nullptr;
SemaphoreHandle_t mutex = nullptr;
PrinterStatus shared;
FileList sharedFiles;
BedMesh sharedMesh;
BedMesh meshBuf;            // nur im Netzwerk-Task, für den Stack zu groß
Discovery sharedDisc;

// Gewählter Drucker. Nur der Netzwerk-Task liest und schreibt diese Werte.
char curHost[48] = "";
uint16_t curPort = MOONRAKER_PORT;
Preferences prefs;
bool mdnsStarted = false;
bool capsWanted = true;     // Fähigkeiten des Druckers neu lesen
String fanQuery;            // "&fan_generic%20name=speed" je Lüfter
uint32_t piAt = 0;          // Werte des Raspberry Pi zuletzt abgefragt, 0 = noch nie
uint32_t cameraAt = 0;      // Webcam zuletzt abgefragt, 0 = noch nie
String toolQuery;           // Makros T0, T1, ... und weitere Extruder
LayerMeta fileMeta;         // Schichtdaten und Druckzeit der Druckdatei
PrintHeight printHeight;
String fileMetaFor;         // zu dieser Datei gehören sie
bool fileMetaWanted = false;
String thumbPath;           // Vorschaubild der Druckdatei
int thumbTries = 0;         // so oft wird es noch versucht
uint8_t *thumbPx = nullptr; // fertig verkleinert, geschützt durch mutex
int thumbW = 0, thumbH = 0;
uint32_t thumbCount = 0;
char filePxFor[96] = "";    // Dateiauswahl: zu dieser Datei gehört filePx, geschützt durch mutex
uint8_t *filePx = nullptr;  // nullptr = sie hat kein Bild
int fileW = 0, fileH = 0;
bool fileBig = false;

// Nur die Felder, die das Display braucht. Das hält die Antwort klein.
const char *STATUS_QUERY =
  "/printer/objects/query"
  "?webhooks=state,state_message"
  "&print_stats=state,filename,print_duration,total_duration,message,info"
  "&idle_timeout=state"
  "&virtual_sdcard=progress"
  "&display_status=progress,message"
  "&extruder=temperature,target"
  "&heater_bed=temperature,target"
  "&gcode_move=speed_factor,extrude_factor,homing_origin,gcode_position"
  "&fan=speed"
  "&toolhead=homed_axes,extruder"
  "&bed_mesh=profile_name"
  "&z_tilt=applied"
  "&quad_gantry_level=applied";

struct Lock {
  Lock() { xSemaphoreTake(mutex, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mutex); }
};

void setError(const char *msg) {
  Lock l;
  strlcpy(shared.lastError, msg, sizeof(shared.lastError));
  shared.errorSeq++;
}

void beginRequestTo(HTTPClient &http, const char *host, uint16_t port,
                    const char *path, uint16_t timeoutMs) {
  String url = String("http://") + host + ":" + String(port) + path;
  http.begin(url);
  http.setConnectTimeout(2000);
  http.setTimeout(timeoutMs);
  if (MOONRAKER_API_KEY[0] != '\0') {
    http.addHeader("X-Api-Key", MOONRAKER_API_KEY);
  }
}

void beginRequest(HTTPClient &http, const char *path, uint16_t timeoutMs) {
  beginRequestTo(http, curHost, curPort, path, timeoutMs);
}

// Holt die Fehlermeldung aus Moonrakers Antwort, z. B. "Must home axis first".
void reportHttpError(HTTPClient &http, int code, const char *what) {
  char msg[96];
  if (code > 0) {
    String body = http.getString();
    JsonDocument doc;
    if (!deserializeJson(doc, body)) {
      const char *m = doc["error"]["message"] | "";
      if (m[0]) {
        setError(m);
        return;
      }
    }
    if (code == 401 || code == 403) {
      snprintf(msg, sizeof(msg), "%s: keine Berechtigung (trusted_clients/API-Key)", what);
    } else {
      snprintf(msg, sizeof(msg), "%s: HTTP %d", what, code);
    }
  } else {
    snprintf(msg, sizeof(msg), "%s: %s", what, HTTPClient::errorToString(code).c_str());
  }
  setError(msg);
}

// POST mit optionalem JSON-Feld. G-Code-Befehle wie G28 antworten erst,
// wenn sie fertig sind. Ein Timeout heißt dann nur "läuft noch", kein Fehler.
bool post(const char *path, const char *key, const char *value,
          uint16_t timeoutMs, const char *what) {
  String body = "{}";
  if (key) {
    JsonDocument d;
    d[key] = value;
    body = "";
    serializeJson(d, body);
  }

  HTTPClient http;
  beginRequest(http, path, timeoutMs);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  bool ok = code == 200 || code == HTTPC_ERROR_READ_TIMEOUT;
  if (!ok) reportHttpError(http, code, what);
  http.end();
  return ok;
}

KlippyState parseKlippy(const char *s) {
  if (!strcmp(s, "ready")) return KlippyState::Ready;
  if (!strcmp(s, "startup")) return KlippyState::Startup;
  if (!strcmp(s, "shutdown")) return KlippyState::Shutdown;
  if (!strcmp(s, "error")) return KlippyState::Error;
  return KlippyState::Offline;
}

PrintState parsePrint(const char *s) {
  if (!strcmp(s, "standby")) return PrintState::Standby;
  if (!strcmp(s, "printing")) return PrintState::Printing;
  if (!strcmp(s, "paused")) return PrintState::Paused;
  if (!strcmp(s, "complete")) return PrintState::Complete;
  if (!strcmp(s, "cancelled")) return PrintState::Cancelled;
  if (!strcmp(s, "error")) return PrintState::Error;
  return PrintState::Unknown;
}

void markOffline() {
  Lock l;
  shared.apiOk = false;
  shared.klippy = KlippyState::Offline;
  shared.print = PrintState::Unknown;
}

// Wenn Klipper nicht bereit ist, liefert objects/query einen Fehler.
// /server/info verrät dann trotzdem, was los ist.
void pollServerInfo() {
  HTTPClient http;
  beginRequest(http, "/server/info", 2500);
  int code = http.GET();
  if (code != 200) {
    http.end();
    markOffline();
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err) {
    markOffline();
    return;
  }
  Lock l;
  shared.apiOk = true;
  shared.klippy = parseKlippy(doc["result"]["klippy_state"] | "disconnected");
  shared.print = PrintState::Unknown;
}

// Liest, was der Drucker kann: Objekte (Z-Tilt, Mesh, Lüfter, Makros) und
// einige Werte aus der printer.cfg. Wie im LCD-Projekt.
void loadCaps() {
  bool zTilt = false, qgl = false, mesh = false, loadM = false, unloadM = false;
  int fans = 0;
  ToolCaps tools;
  char fanNames[PrinterStatus::MAX_FANS][24] = {};
  {
    HTTPClient http;
    beginRequest(http, "/printer/objects/list", 3000);
    if (http.GET() != 200) { http.end(); return; }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    http.end();
    if (err) return;
    for (const char *o : doc["result"]["objects"].as<JsonArray>()) {
      if (!o) continue;
      toolObject(tools, o);
      if (!strcmp(o, "z_tilt")) zTilt = true;
      else if (!strcmp(o, "quad_gantry_level")) qgl = true;
      else if (!strcmp(o, "bed_mesh")) mesh = true;
      else if (!strcasecmp(o, "gcode_macro LOAD_FILAMENT")) loadM = true;
      else if (!strcasecmp(o, "gcode_macro UNLOAD_FILAMENT")) unloadM = true;
      else if (!strncmp(o, "fan_generic ", 12) && fans < PrinterStatus::MAX_FANS) {
        strlcpy(fanNames[fans++], o + 12, sizeof(fanNames[0]));
      }
    }
  }

  // Aus der printer.cfg nur die wenigen Werte filtern, die Antwort ist groß.
  bool probe = false;
  int maxHot = MAX_HOTEND_TEMP, maxBed = MAX_BED_TEMP, minExt = 170;
  float chunk = 50;
  {
    HTTPClient http;
    beginRequest(http, "/printer/objects/query?configfile=settings", 5000);
    http.useHTTP10(true);
    if (http.GET() == 200) {
      JsonDocument filter;
      JsonObject f = filter["result"]["status"]["configfile"]["settings"].to<JsonObject>();
      f["stepper_z"]["endstop_pin"] = true;
      f["extruder"]["max_temp"] = true;
      f["extruder"]["min_extrude_temp"] = true;
      f["extruder"]["max_extrude_only_distance"] = true;
      f["heater_bed"]["max_temp"] = true;
      JsonDocument doc;
      if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
        JsonObject s = doc["result"]["status"]["configfile"]["settings"];
        String pin = s["stepper_z"]["endstop_pin"] | "";
        pin.replace(" ", "");
        pin.toLowerCase();
        probe = pin.startsWith("probe:");
        maxHot = (int)(s["extruder"]["max_temp"] | (float)MAX_HOTEND_TEMP);
        maxBed = (int)(s["heater_bed"]["max_temp"] | (float)MAX_BED_TEMP);
        minExt = (int)(s["extruder"]["min_extrude_temp"] | 170.0f);
        chunk = s["extruder"]["max_extrude_only_distance"] | 50.0f;
        if (chunk <= 0) chunk = 50;
      }
    }
    http.end();
  }

  fanQuery = "";
  for (int i = 0; i < fans; i++) {
    String n = fanNames[i];
    n.replace(" ", "%20");
    fanQuery += "&fan_generic%20" + n + "=speed";
  }

  toolFinish(tools);
  toolQuery = "";
  if (tools.count > 1) {
    char name[24];
    for (int i = 0; i < tools.count; i++) {
      if (tools.macros & (1 << i)) {
        toolMacroName(tools, i, name, sizeof(name));
        String n = name;
        n.replace(" ", "%20");
        toolQuery += "&" + n + "=active";
      }
      if (i > 0 && i < tools.extruders) {
        toolExtruderName(i, name, sizeof(name));
        toolQuery += String("&") + name + "=temperature,target";
      }
    }
  }

  Lock l;
  shared.capsLoaded = true;
  shared.tools = tools;
  shared.hasZTilt = zTilt;
  shared.hasQgl = qgl;
  shared.hasBedMesh = mesh;
  shared.hasLoadMacro = loadM;
  shared.hasUnloadMacro = unloadM;
  shared.zProbe = probe;
  shared.maxHotend = maxHot;
  shared.maxBed = maxBed;
  shared.minExtrude = minExt;
  shared.extrudeChunk = chunk;
  shared.fanCount = fans;
  memcpy(shared.fanNames, fanNames, sizeof(fanNames));
  capsWanted = false;
}

// Uhr nach Moonrakers Antwort stellen, wenn sie merklich abweicht
void syncClock(const String &date) {
  int64_t t = parseHttpDate(date.c_str());
  if (!t || llabs((long long)time(nullptr) - t) < 2) return;
  timeval tv = {};
  tv.tv_sec = (time_t)t;
  settimeofday(&tv, nullptr);
}

void pollStatus() {
  HTTPClient http;
  String query = String(STATUS_QUERY) + fanQuery + toolQuery;
  beginRequest(http, query.c_str(), 2500);
  const char *headers[] = {"Date"};
  http.collectHeaders(headers, 1);
  int code = http.GET();
  if (code > 0) syncClock(http.header("Date"));
  if (code != 200) {
    http.end();
    pollServerInfo();
    return;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err) {
    markOffline();
    return;
  }

  JsonObject s = doc["result"]["status"];
  float progress = s["display_status"]["progress"] | (s["virtual_sdcard"]["progress"] | 0.0f);

  Lock l;
  shared.apiOk = true;
  shared.klippy = parseKlippy(s["webhooks"]["state"] | "ready");
  shared.print = parsePrint(s["print_stats"]["state"] | "standby");
  // "Printing" heißt hier nur: Klipper führt gerade Befehle aus
  shared.busy = !strcmp(s["idle_timeout"]["state"] | "", "Printing");
  // Bei mehreren Extrudern zählt der aktive
  const char *ext = s["toolhead"]["extruder"] | "extruder";
  if (s[ext]["temperature"].isNull()) ext = "extruder";
  shared.hotend = s[ext]["temperature"] | 0.0f;
  shared.hotendTarget = s[ext]["target"] | 0.0f;
  shared.toolActive = toolActive(shared.tools, s);
  shared.bed = s["heater_bed"]["temperature"] | 0.0f;
  shared.bedTarget = s["heater_bed"]["target"] | 0.0f;
  shared.progress = progress;
  shared.printDuration = s["print_stats"]["print_duration"] | 0.0f;
  const char *file = s["print_stats"]["filename"] | "";
  if (fileMetaFor != file) {
    fileMetaFor = file;
    fileMeta = LayerMeta();
    printHeight = PrintHeight();
    fileMetaWanted = file[0] != '\0';
    thumbTries = 0;
    shared.thumbSeq = 0;
  }
  if (!layersFrom(s, fileMeta, shared.layer, shared.layerTotal)) shared.layer = shared.layerTotal = 0;
  printHeight.update(s, fileMeta);
  shared.height = printHeight.now;
  shared.heightTotal = fileMeta.object;
  shared.totalDuration = s["print_stats"]["total_duration"] | 0.0f;
  shared.remaining = remainingTime(progress, shared.printDuration, fileMeta.estimated);
  shared.speedFactor = s["gcode_move"]["speed_factor"] | 1.0f;
  shared.extrudeFactor = s["gcode_move"]["extrude_factor"] | 1.0f;
  shared.zOffset = s["gcode_move"]["homing_origin"][2] | 0.0f;
  shared.fanSpeed = s["fan"]["speed"] | 0.0f;
  strlcpy(shared.homedAxes, s["toolhead"]["homed_axes"] | "", sizeof(shared.homedAxes));
  strlcpy(shared.meshProfile, s["bed_mesh"]["profile_name"] | "", sizeof(shared.meshProfile));
  shared.zTiltApplied = s["z_tilt"]["applied"] | false;
  shared.qglApplied = s["quad_gantry_level"]["applied"] | false;
  for (int i = 0; i < shared.fanCount; i++) {
    String key = String("fan_generic ") + shared.fanNames[i];
    shared.fanSpeeds[i] = s[key]["speed"] | 0.0f;
  }
  strlcpy(shared.filename, s["print_stats"]["filename"] | "", sizeof(shared.filename));
  // Ist Klipper nicht bereit, erklärt webhooks.state_message den Grund.
  const char *msg = shared.klippy == KlippyState::Ready
                      ? (s["print_stats"]["message"] | "")
                      : (s["webhooks"]["state_message"] | "");
  strlcpy(shared.message, msg, sizeof(shared.message));
  strlcpy(shared.note, s["display_status"]["message"] | "", sizeof(shared.note));
}

// Hängt einen Dateipfad URL-kodiert an
void addEncoded(String &url, const char *path) {
  static const char *HEX_DIGITS = "0123456789ABCDEF";
  for (const char *p = path; *p; p++) {
    if (isalnum((unsigned char)*p) || strchr("-_./", *p)) {
      url += *p;
    } else {
      url += '%';
      url += HEX_DIGITS[(uint8_t)*p >> 4];
      url += HEX_DIGITS[(uint8_t)*p & 15];
    }
  }
}

// Pfad des passenden Vorschaubilds, "" = keins. In den Dateidaten gilt er ab dem
// Ordner der Druckdatei.
String chooseThumb(const String &file, JsonArrayConst thumbs, int boxW, int boxH) {
  int bw = 0, bh = 0;
  const char *best = nullptr;
  for (JsonObjectConst t : thumbs) {
    const int w = t["width"] | 0, h = t["height"] | 0;
    const char *path = t["relative_path"] | "";
    if (!path[0] || !thumbBetter(w, h, bw, bh, boxW, boxH)) continue;
    bw = w;
    bh = h;
    best = path;
  }
  return best ? file.substring(0, file.lastIndexOf('/') + 1) + best : String();
}

// Lädt ein Vorschaubild und verkleinert es. Der Aufrufer gibt es mit heap_caps_free
// frei. nullptr = kein Bild, bei retry lohnt ein neuer Versuch. boxW 0 = große Ansicht.
uint8_t *fetchThumb(const String &path, int boxW, int boxH, int &w, int &h, bool &retry) {
  String url = "/server/files/gcodes/";
  addEncoded(url, path.c_str());
  HTTPClient http;
  beginRequest(http, url.c_str(), 2500);
  http.useHTTP10(true);
  const int code = http.GET();
  const int size = code == 200 ? http.getSize() : 0;
  uint8_t *png = nullptr, *raw = nullptr, *px = nullptr;
  size_t got = 0;
  if (size > 0 && size <= (int)THUMB_FILE_MAX) png = (uint8_t *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
  if (png) {
    WiFiClient *s = http.getStreamPtr();
    uint32_t last = millis();
    while (got < (size_t)size && millis() - last < 2500) {
      const int n = s->available();
      const int r = n > 0 ? s->read(png + got, min((size_t)n, size - got)) : 0;
      if (r > 0) {
        got += r;
        last = millis();
      } else if (!s->connected()) {
        break;
      } else {
        vTaskDelay(1);
      }
    }
  }
  http.end();

  PngInfo info;
  const bool complete = png && got == (size_t)size;
  if (complete && pngInfo(png, got, info)) raw = (uint8_t *)heap_caps_malloc(info.rawSize(), MALLOC_CAP_SPIRAM);
  if (raw && pngDecode(png, got, info, raw)) {
    if (boxW) thumbFit(info.w, info.h, boxW, boxH, w, h);
    else thumbFitBig(info.w, info.h, w, h);
    px = (uint8_t *)heap_caps_malloc(w * h * 4, MALLOC_CAP_SPIRAM);
    if (px && w > info.w) thumbEnlarge(raw, info, px, w, h);
    else if (px) thumbScale(raw, info, px, w, h, boxW ? 10 : 16);
  }
  heap_caps_free(raw);
  heap_caps_free(png);
  retry = !complete && code < 400;   // nur bei einem Aussetzer noch einmal
  return px;
}

// Vorschaubild der Druckdatei für die Statusanzeige
void loadThumb() {
  thumbTries--;
  int w = 0, h = 0;
  bool retry;
  uint8_t *px = fetchThumb(thumbPath, THUMB_W, THUMB_H, w, h, retry);
  if (!retry) thumbTries = 0;
  if (!px) return;
  Lock l;
  heap_caps_free(thumbPx);
  thumbPx = px;
  thumbW = w;
  thumbH = h;
  shared.thumbSeq = ++thumbCount;
}

// Vorschaubild für die Dateiauswahl oder die große Ansicht
void loadFileThumb(const char *file, bool big) {
  String url = "/server/files/metadata?filename=", path;
  addEncoded(url, file);
  {
    HTTPClient http;
    beginRequest(http, url.c_str(), 2500);
    http.useHTTP10(true);
    if (http.GET() == 200) {
      JsonDocument filter;
      for (const char *k : {"width", "height", "relative_path"}) filter["result"]["thumbnails"][0][k] = true;
      JsonDocument doc;
      if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
        path = chooseThumb(file, doc["result"]["thumbnails"], big ? BIG_THUMB_D : FILE_THUMB_W, big ? BIG_THUMB_D : FILE_THUMB_H);
      }
    }
    http.end();
  }
  int w = 0, h = 0;
  bool retry = false;
  uint8_t *px = nullptr;
  for (int i = 0; path.length() && !px && (i == 0 || (retry && i < 2)); i++) {
    px = fetchThumb(path, big ? 0 : FILE_THUMB_W, FILE_THUMB_H, w, h, retry);
  }
  Lock l;
  heap_caps_free(filePx);
  filePx = px;
  fileW = w;
  fileH = h;
  fileBig = big;
  strlcpy(filePxFor, file, sizeof(filePxFor));
}

// Schichtdaten, geschätzte Druckzeit und Vorschaubild der Druckdatei
void loadFileMeta() {
  String url = "/server/files/metadata?filename=";
  addEncoded(url, fileMetaFor.c_str());
  HTTPClient http;
  beginRequest(http, url.c_str(), 2500);
  http.useHTTP10(true);
  const int code = http.GET();
  if (code == 200) {
    JsonDocument filter;
    for (const char *k : {"layer_height", "first_layer_height", "object_height", "layer_count", "estimated_time"}) filter["result"][k] = true;
    for (const char *k : {"width", "height", "relative_path"}) filter["result"]["thumbnails"][0][k] = true;
    JsonDocument doc;
    if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
      fileMeta = layerMeta(doc["result"]);
      thumbPath = chooseThumb(fileMetaFor, doc["result"]["thumbnails"], THUMB_W, THUMB_H);
      thumbTries = thumbPath.length() ? 3 : 0;
    }
  }
  http.end();
  if (code > 0) fileMetaWanted = false;   // bei einem Aussetzer später erneut versuchen
}

// Temperatur, Auslastung, Speicher und Spannung des Raspberry Pi. Geht auch ohne Klipper.
void loadPiStats() {
  piAt = millis() | 1;
  HTTPClient http;
  beginRequest(http, "/machine/proc_stats", 2500);
  http.useHTTP10(true);
  const int code = http.GET();
  PiStats pi;
  bool ok = code == 404;   // kennt dieser Moonraker nicht: unbekannt
  if (code == 200) {
    JsonDocument filter;
    for (const char *k : {"cpu_temp", "throttled_state", "system_memory"}) filter["result"][k] = true;
    filter["result"]["system_cpu_usage"]["cpu"] = true;
    JsonDocument doc;
    if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
      pi = piStats(doc["result"]);
      ok = true;
    }
  }
  http.end();
  if (!ok) return;         // Aussetzer: die Werte behalten
  Lock l;
  shared.pi = pi;
}

// Erste eingeschaltete Webcam mit Einzelbild. Geht auch ohne Klipper und wird
// ab und zu wiederholt, falls man die Kamera erst später einrichtet.
void loadCamera() {
  cameraAt = millis() | 1;
  HTTPClient http;
  beginRequest(http, "/server/webcams/list", 2500);
  CameraConfig cam;
  const int code = http.GET();
  if (code == 200) {
    JsonDocument doc;
    if (!deserializeJson(doc, http.getString())) {
      for (JsonObject w : doc["result"]["webcams"].as<JsonArray>()) {
        if (!(w["enabled"] | true)) continue;
        if (!cameraUrl(curHost, w["snapshot_url"] | "", cam.url, sizeof(cam.url))) continue;
        cam.rotation = w["rotation"] | 0;
        cam.flipH = w["flip_horizontal"] | false;
        cam.flipV = w["flip_vertical"] | false;
        break;
      }
    }
  }
  http.end();
  if (code != 200 && code != 404) return;  // Aussetzer: die Kamera behalten
  Lock l;
  shared.camera = cam;
}

// Messwerte des aktiven Bed Mesh. Die gespeicherten Profile bleiben draußen,
// sie würden die Antwort nur vergrößern.
void fetchMesh() {
  meshBuf.ok = false;
  HTTPClient http;
  beginRequest(http, "/printer/objects/query?bed_mesh=profile_name,mesh_min,mesh_max,probed_matrix,mesh_matrix", 6000);
  http.useHTTP10(true);
  int code = http.GET();
  if (code == 200) {
    JsonDocument doc;
    if (!deserializeJson(doc, http.getStream())) {
      meshBuf.ok = meshFromJson(doc["result"]["status"]["bed_mesh"], meshBuf);
    } else {
      setError("Mesh nicht lesbar");
    }
  } else {
    reportHttpError(http, code, "Mesh");
  }
  http.end();

  Lock l;
  meshBuf.seq = sharedMesh.seq + 1;
  sharedMesh = meshBuf;
}

void fetchFiles() {
  {
    Lock l;
    sharedFiles.loading = true;
  }

  // Statt FileList auf den Stack zu legen, wird direkt sortiert und
  // anschließend unter dem Mutex kopiert.
  std::vector<std::pair<double, String>> found;
  bool ok = false;

  HTTPClient http;
  beginRequest(http, "/server/files/list?root=gcodes", 6000);
  http.useHTTP10(true);  // kein Chunked-Encoding, damit getStream() funktioniert
  int code = http.GET();
  if (code == 200) {
    JsonDocument filter;
    filter["result"][0]["path"] = true;
    filter["result"][0]["modified"] = true;

    JsonDocument doc;
    DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
    if (!err) {
      ok = true;
      for (JsonObject f : doc["result"].as<JsonArray>()) {
        const char *p = f["path"] | "";
        // Zu lange Pfade überspringen, ein abgeschnittener Pfad ließe sich nicht drucken.
        if (p[0] && strlen(p) < sizeof(sharedFiles.paths[0])) {
          found.emplace_back(f["modified"] | 0.0, String(p));
        }
      }
      std::sort(found.begin(), found.end(),
                [](const auto &a, const auto &b) { return a.first > b.first; });
    } else {
      setError("Dateiliste nicht lesbar");
    }
  } else {
    reportHttpError(http, code, "Dateiliste");
  }
  http.end();

  Lock l;
  sharedFiles.loading = false;
  sharedFiles.ok = ok;
  sharedFiles.count = 0;
  for (const auto &f : found) {
    if (sharedFiles.count >= MAX_FILES) break;
    strlcpy(sharedFiles.paths[sharedFiles.count++], f.second.c_str(), sizeof(sharedFiles.paths[0]));
  }
  sharedFiles.seq++;
}

// ---------------------------------------------------------------
// Druckerauswahl: Suche im Hintergrund, solange die Auswahl offen ist
// (wie die Auswahl des WLAN-Displays im LCD-Projekt)
// ---------------------------------------------------------------
constexpr int MAX_CANDIDATES = 16;
constexpr uint32_t REFRESH_MS = 2500;        // Zustand aller Drucker abfragen
constexpr uint32_t MDNS_MS = 30000;          // mDNS-Rundfrage
constexpr uint32_t PRINTER_TIMEOUT = 15000;  // so lange ohne Antwort: aus der Liste
constexpr uint32_t SILENT_MS = 15000;        // ausgeschaltete Drucker seltener fragen
constexpr uint32_t SWEEP_MS = 120000;        // Pause zwischen zwei Suchläufen im Hintergrund
constexpr int MAX_KNOWN = 8;                 // so viele Adressen merkt sich das Display

struct Candidate {
  char host[16];
  uint16_t port;
  char name[32];       // Hostname, einmal geholt
  bool known;          // hat schon als Moonraker geantwortet (wird gespeichert)
  bool valid;          // steht gerade in der Liste
  bool dnsTried;       // Router schon nach dem Namen gefragt
  uint32_t failedAt;   // letzte Abfrage ohne Antwort, 0 = gleich fragen
  FoundPrinter info;
};
Candidate cands[MAX_CANDIDATES];
int candCount = 0;
bool chooserActive = false;
bool needScan = false;
bool scannedOnce = false;
uint32_t lastRefresh = 0;
uint32_t lastMdns = 0;
int sweepNext = 0;           // Hintergrundsuche: nächste Adresse, 0 = Pause
uint32_t sweptAt = 0;
String knownSaved;

// Ein Befehl wartet (z. B. Auswahl): lange Abläufe abbrechen
bool commandWaiting() { return uxQueueMessagesWaiting(queue) > 0; }

void addCandidate(const char *host, uint16_t port) {
  if (!host[0] || !strcmp(host, "0.0.0.0")) return;
  if (!port) port = MOONRAKER_PORT;
  for (int i = 0; i < candCount; i++) {
    if (!strcmp(cands[i].host, host) && cands[i].port == port) {
      cands[i].failedAt = 0;   // hat sich gemeldet: gleich wieder fragen
      return;
    }
  }
  int at = candCount;
  if (at >= MAX_CANDIDATES) {  // voll: einen ersetzen, der nie ein Drucker war
    for (at = 0; at < candCount && (cands[at].valid || cands[at].known); at++) {}
    if (at == candCount) return;
  } else {
    candCount++;
  }
  Candidate &c = cands[at];
  memset(&c, 0, sizeof(c));
  strlcpy(c.host, host, sizeof(c.host));
  c.port = port;
}

// Bekannte Drucker als "ip:port;ip:port" speichern, damit sie beim nächsten
// Start sofort in der Auswahl stehen.
void loadKnown() {
  knownSaved = prefs.getString("known", "");
  String list = knownSaved;
  while (list.length()) {
    int sep = list.indexOf(';');
    String item = sep < 0 ? list : list.substring(0, sep);
    list = sep < 0 ? String() : list.substring(sep + 1);
    int colon = item.indexOf(':');
    if (colon <= 0) continue;
    const int before = candCount;
    addCandidate(item.substring(0, colon).c_str(), item.substring(colon + 1).toInt());
    // Bleibt gemerkt, auch wenn der Drucker gerade aus ist
    if (candCount > before) cands[before].known = true;
  }
}

void saveKnown() {
  String list;
  int tooMany = -MAX_KNOWN;
  for (int i = 0; i < candCount; i++) tooMany += cands[i].known;
  for (int i = 0; i < candCount; i++) {
    if (!cands[i].known) continue;
    if (tooMany > 0 && !cands[i].valid) {  // stumme Adressen fallen zuerst weg
      cands[i].known = false;
      tooMany--;
      continue;
    }
    if (list.length()) list += ';';
    list += String(cands[i].host) + ':' + String(cands[i].port);
  }
  if (list != knownSaved) {
    prefs.putString("known", list);
    knownSaved = list;
  }
}

void publishChooser() {
  Lock l;
  sharedDisc.active = chooserActive;
  sharedDisc.count = 0;
  for (int i = 0; i < candCount && sharedDisc.count < MAX_FOUND; i++) {
    if (cands[i].valid) sharedDisc.items[sharedDisc.count++] = cands[i].info;
  }
  // Nach Namen sortieren, damit die Anordnung nicht springt
  std::sort(sharedDisc.items, sharedDisc.items + sharedDisc.count,
            [](const FoundPrinter &a, const FoundPrinter &b) { return strcasecmp(a.name, b.name) < 0; });
  sharedDisc.seq++;
}

void setScan(bool scanning, int progress) {
  Lock l;
  sharedDisc.scanning = scanning;
  sharedDisc.scanProgress = progress;
  sharedDisc.seq++;
}

void fetchName(Candidate &c) {
  HTTPClient http;
  beginRequestTo(http, c.host, c.port, "/printer/info", 1200);
  http.setConnectTimeout(800);
  if (http.GET() == 200) {
    JsonDocument doc;
    if (!deserializeJson(doc, http.getString())) {
      strlcpy(c.name, doc["result"]["hostname"] | "", sizeof(c.name));
    }
  }
  http.end();
}

// Name per Rückwärts-DNS beim Router, z. B. 192.168.1.50 -> "drucker2".
// Hilft, wenn Klipper nicht läuft: Dann nennt Moonraker keinen Hostnamen.
bool reverseDnsName(const char *ip, char *out, size_t len) {
  IPAddress addr;
  IPAddress dns = WiFi.dnsIP();
  if (!addr.fromString(ip) || dns == IPAddress(0, 0, 0, 0)) return false;

  uint8_t q[64];
  size_t n = 0;
  const uint16_t id = (uint16_t)esp_random();
  const uint8_t head[12] = {uint8_t(id >> 8), uint8_t(id), 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0};
  memcpy(q, head, sizeof(head));
  n = sizeof(head);
  char label[4];
  for (int i = 3; i >= 0; i--) {
    int l = snprintf(label, sizeof(label), "%u", addr[i]);
    q[n++] = (uint8_t)l;
    memcpy(q + n, label, l);
    n += l;
  }
  const uint8_t tail[] = {7, 'i', 'n', '-', 'a', 'd', 'd', 'r', 4, 'a', 'r', 'p', 'a', 0, 0, 12, 0, 1};
  memcpy(q + n, tail, sizeof(tail));  // Typ PTR, Klasse IN
  n += sizeof(tail);

  WiFiUDP udp;
  if (!udp.begin(0)) return false;
  bool ok = false;
  if (udp.beginPacket(dns, 53) && udp.write(q, n) == n && udp.endPacket()) {
    uint32_t t0 = millis();
    while (millis() - t0 < 800 && !udp.parsePacket()) delay(10);
    uint8_t r[300];
    int rl = udp.read(r, sizeof(r));
    // Antwort: gleiche ID, keine Fehler, mindestens ein Eintrag
    if (rl > (int)n + 12 && r[0] == q[0] && r[1] == q[1] && (r[3] & 0x0F) == 0 &&
        ((r[6] << 8) | r[7]) > 0) {
      size_t p = n;                                       // Frage überspringen
      if ((r[p] & 0xC0) == 0xC0) p += 2;                  // Name als Verweis
      else { while (p < (size_t)rl && r[p]) p += r[p] + 1; p++; }
      p += 10;                                            // Typ, Klasse, TTL, Länge
      if (p < (size_t)rl && r[p] > 0 && (r[p] & 0xC0) == 0 && p + 1 + r[p] <= (size_t)rl) {
        size_t l = std::min((size_t)r[p], len - 1);       // erstes Namensteil
        memcpy(out, r + p + 1, l);
        out[l] = '\0';
        ok = true;
      }
    }
  }
  udp.stop();
  return ok;
}

// Fragt einen Kandidaten nach seinem Zustand. false = keine Antwort von Moonraker.
bool queryCandidate(Candidate &c) {
  FoundPrinter &f = c.info;
  HTTPClient http;
  beginRequestTo(http, c.host, c.port,
                 "/printer/objects/query?webhooks=state&print_stats=state&idle_timeout=state"
                 "&display_status=progress&extruder=temperature,target&heater_bed=temperature,target",
                 1200);
  http.setConnectTimeout(800);
  int code = http.GET();

  f.progress = 0;
  f.hotend = f.bed = -1;
  if (code == 200) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    http.end();
    if (err) return false;
    JsonObject s = doc["result"]["status"];
    const char *ws = s["webhooks"]["state"] | "ready";
    if (!strcmp(ws, "startup")) f.state = FoundState::Starting;
    else if (strcmp(ws, "ready") != 0) f.state = FoundState::KlipperError;
    else switch (parsePrint(s["print_stats"]["state"] | "standby")) {
      case PrintState::Printing: f.state = FoundState::Printing; break;
      case PrintState::Paused: f.state = FoundState::Paused; break;
      case PrintState::Complete: f.state = FoundState::Complete; break;
      case PrintState::Error: f.state = FoundState::KlipperError; break;
      default: f.state = FoundState::Ready; break;
    }
    if (f.state == FoundState::Ready || f.state == FoundState::Complete) {
      if (heatingUp(s["extruder"]["temperature"] | 0.0f, s["extruder"]["target"] | 0.0f) ||
          heatingUp(s["heater_bed"]["temperature"] | 0.0f, s["heater_bed"]["target"] | 0.0f)) f.state = FoundState::Heating;
      else if (!strcmp(s["idle_timeout"]["state"] | "", "Printing")) f.state = FoundState::Busy;
    }
    f.progress = (uint8_t)lroundf((s["display_status"]["progress"] | 0.0f) * 100);
    f.hotend = (int16_t)lroundf(s["extruder"]["temperature"] | -1.0f);
    f.bed = (int16_t)lroundf(s["heater_bed"]["temperature"] | -1.0f);
    if (!c.name[0]) fetchName(c);
  } else if (code == 401 || code == 403) {
    http.end();
    f.state = FoundState::Locked;   // Moonraker, aber ohne Freigabe
  } else if (code > 0) {
    // Moonraker antwortet, Klipper aber nicht
    String body = http.getString();
    http.end();
    if (body.indexOf("error") < 0) return false;
    f.state = FoundState::KlipperOff;
    if (!c.name[0]) fetchName(c);
  } else {
    http.end();
    return false;
  }

  // Kein Name von Moonraker: einmal den Router fragen
  if (!c.name[0] && !c.dnsTried) {
    c.dnsTried = true;
    reverseDnsName(c.host, c.name, sizeof(c.name));
  }
  strlcpy(f.host, c.host, sizeof(f.host));
  f.port = c.port;
  strlcpy(f.name, c.name[0] ? c.name : c.host, sizeof(f.name));
  return true;
}

void refreshAll() {
  for (int i = 0; i < candCount; i++) {
    if (commandWaiting()) break;  // Bedienung geht vor
    Candidate &c = cands[i];
    if (!c.valid && c.failedAt && millis() - c.failedAt < SILENT_MS) continue;
    if (queryCandidate(c)) {
      c.valid = c.known = true;
      c.failedAt = 0;
      c.info.seenAt = millis();
    } else {
      c.failedAt = millis() | 1;
      if (c.valid && millis() - c.info.seenAt > PRINTER_TIMEOUT) c.valid = false;
    }
  }
  publishChooser();
}

// Moonraker meldet sich als _moonraker._tcp, wenn [zeroconf] aktiv ist.
void discoverMdns() {
  if (!mdnsStarted) mdnsStarted = MDNS.begin(MDNS_NAME);
  if (!mdnsStarted) return;
  int n = MDNS.queryService("moonraker", "tcp");
  for (int i = 0; i < n; i++) {
    addCandidate(MDNS.address(i).toString().c_str(), MDNS.port(i));
  }
}

constexpr int SCAN_BATCH = 10;  // lwIP erlaubt höchstens 16 Sockets

// Sucht ab start in zehn Adressen des eigenen /24-Netzes nach offenem Port
// 7125. Die Verbindungsversuche laufen parallel, das dauert höchstens 0,5 s.
void scanBatch(int start) {
  IPAddress self = WiFi.localIP();
  constexpr uint32_t CONNECT_TIMEOUT_MS = 500;

  int socks[SCAN_BATCH];
  uint8_t hosts[SCAN_BATCH];
  bool done[SCAN_BATCH];
  int cnt = 0;
  for (int h = start; h < start + SCAN_BATCH && h < 255; h++) {
    if (h == self[3]) continue;
    int s = lwip_socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) continue;
    lwip_fcntl(s, F_SETFL, lwip_fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(MOONRAKER_PORT);
    addr.sin_addr.s_addr = (uint32_t)IPAddress(self[0], self[1], self[2], h);
    lwip_connect(s, (sockaddr *)&addr, sizeof(addr));
    socks[cnt] = s;
    hosts[cnt] = h;
    done[cnt] = false;
    cnt++;
  }

  uint32_t t0 = millis();
  while (millis() - t0 < CONNECT_TIMEOUT_MS) {
    fd_set wfds;
    FD_ZERO(&wfds);
    int maxfd = -1;
    for (int i = 0; i < cnt; i++) {
      if (done[i]) continue;
      FD_SET(socks[i], &wfds);
      maxfd = std::max(maxfd, socks[i]);
    }
    if (maxfd < 0) break;

    timeval tv = {0, 50000};
    if (lwip_select(maxfd + 1, nullptr, &wfds, nullptr, &tv) <= 0) continue;
    for (int i = 0; i < cnt; i++) {
      if (done[i] || !FD_ISSET(socks[i], &wfds)) continue;
      done[i] = true;
      int err = 0;
      socklen_t len = sizeof(err);
      lwip_getsockopt(socks[i], SOL_SOCKET, SO_ERROR, &err, &len);
      if (err == 0) {
        addCandidate(IPAddress(self[0], self[1], self[2], hosts[i]).toString().c_str(),
                     MOONRAKER_PORT);
      }
    }
  }
  for (int i = 0; i < cnt; i++) lwip_close(socks[i]);
}

// Das ganze Netz, gut 10 s. Wartet ein Befehl, bricht der Scan ab.
bool scanSubnet() {
  for (int start = 1; start < 255; start += SCAN_BATCH) {
    if (commandWaiting()) return false;
    setScan(true, (start - 1) * 100 / 254);
    scanBatch(start);
  }
  return true;
}

// Dasselbe unauffällig im Hintergrund, je Aufruf ein Stück. So taucht auch ein
// Drucker auf, der erst nach dem Display eingeschaltet wurde.
void sweepStep() {
  if (!sweepNext) {
    if (millis() - sweptAt < SWEEP_MS) return;
    sweepNext = 1;
  }
  scanBatch(sweepNext);
  sweepNext += SCAN_BATCH;
  if (sweepNext >= 255) {
    sweepNext = 0;
    sweptAt = millis();
    lastRefresh = 0;            // Gefundene gleich abfragen
  }
}

// Ein Schritt der Auswahl: bekannte Drucker sofort zeigen, dann suchen,
// danach regelmäßig den Zustand aller Drucker auffrischen.
void chooserStep() {
  if (needScan) {
    needScan = false;
    setScan(true, 0);
    refreshAll();                 // bekannte Drucker gleich anzeigen
    discoverMdns();
    refreshAll();
    if (scanSubnet()) {
      scannedOnce = true;
      sweepNext = 0;
      sweptAt = millis();
    }
    setScan(false, 100);
    lastMdns = millis();
    lastRefresh = 0;
  }
  if (millis() - lastRefresh >= REFRESH_MS) {
    refreshAll();
    saveKnown();
    lastRefresh = millis();
  }
  if (millis() - lastMdns >= MDNS_MS) {
    discoverMdns();
    lastMdns = millis();
  }
  if (!commandWaiting()) sweepStep();
}

void startChooser(bool rescan) {
  chooserActive = true;
  needScan = rescan || !scannedOnce;
  lastRefresh = 0;
  sweepNext = 1;                            // im Hintergrund neu suchen
  for (int i = 0; i < candCount; i++) cands[i].failedAt = 0;
  addCandidate(curHost, curPort);           // zuletzt gewählter Drucker
  addCandidate(MOONRAKER_HOST, MOONRAKER_PORT);
  publishChooser();
}

void publishHost() {
  capsWanted = true;
  fanQuery = "";
  toolQuery = "";
  Lock l;
  shared.capsLoaded = false;
  shared.fanCount = 0;
  shared.tools = ToolCaps();
  shared.toolActive = TOOL_UNKNOWN;
  shared.note[0] = '\0';
  shared.camera = CameraConfig();
  cameraAt = 0;
  shared.pi = PiStats();
  piAt = 0;
  fileMetaFor = "";
  fileMeta = LayerMeta();
  printHeight = PrintHeight();
  fileMetaWanted = false;
  thumbTries = 0;
  shared.thumbSeq = 0;
  filePxFor[0] = '\0';
  shared.complete = false;
  shared.hostSet = curHost[0] != '\0';
  strlcpy(shared.host, curHost, sizeof(shared.host));
  shared.port = curPort;
  shared.apiOk = false;
  shared.klippy = KlippyState::Offline;
  shared.print = PrintState::Unknown;
}

void selectPrinter(const char *host, uint16_t port) {
  chooserActive = false;
  needScan = false;
  publishChooser();
  strlcpy(curHost, host, sizeof(curHost));
  curPort = port ? port : MOONRAKER_PORT;
  prefs.putString("host", curHost);
  prefs.putUShort("port", curPort);
  publishHost();
}

void execute(const Command &c) {
  switch (c.type) {
    case CmdType::Gcode:
      post("/printer/gcode/script", "script", c.arg, 1500, "G-Code");
      break;
    case CmdType::Pause:
      post("/printer/print/pause", nullptr, nullptr, 3000, "Pause");
      break;
    case CmdType::Resume:
      post("/printer/print/resume", nullptr, nullptr, 3000, "Fortsetzen");
      break;
    case CmdType::Cancel:
      post("/printer/print/cancel", nullptr, nullptr, 3000, "Abbrechen");
      break;
    case CmdType::EmergencyStop:
      post("/printer/emergency_stop", nullptr, nullptr, 3000, "Not-Aus");
      break;
    case CmdType::FirmwareRestart:
      post("/printer/firmware_restart", nullptr, nullptr, 3000, "Firmware-Neustart");
      break;
    case CmdType::StartPrint:
      post("/printer/print/start", "filename", c.arg, 3000, "Druckstart");
      break;
    case CmdType::ListFiles:
      fetchFiles();
      break;
    case CmdType::LoadFileThumb:
      loadFileThumb(c.arg, c.port != 0);
      break;
    case CmdType::LoadMesh:
      fetchMesh();
      break;
    case CmdType::Chooser:
      startChooser(c.port != 0);
      break;
    case CmdType::SelectPrinter:
      selectPrinter(c.arg, c.port);
      break;
    case CmdType::WifiSetup:
      portalStart(false);
      break;
    case CmdType::Post: {
      // arg = "pfad|Bezeichnung"
      char path[96];
      strlcpy(path, c.arg, sizeof(path));
      char *what = strchr(path, '|');
      if (what) *what++ = '\0';
      if (post(path, nullptr, nullptr, 3000, what ? what : path)) capsWanted = true;
      break;
    }
  }
}

void netTask(void *) {
  // Gespeicherte Auswahl hat Vorrang vor MOONRAKER_HOST aus config.h.
  prefs.begin("moonraker", false);
  strlcpy(curHost, prefs.getString("host", MOONRAKER_HOST).c_str(), sizeof(curHost));
  curPort = prefs.getUShort("port", MOONRAKER_PORT);
  publishHost();
  loadKnown();

  String ssid, pass;
  bool haveCreds = wifiLoadCredentials(ssid, pass);
  {
    Lock l;
    strlcpy(shared.ssid, ssid.c_str(), sizeof(shared.ssid));
  }

  WiFi.setSleep(false);          // schnellere Antworten
  if (haveCreds) {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid.c_str(), pass.c_str());
  } else {
    portalStart(false);          // noch nie eingerichtet
  }

  uint32_t lastPoll = 0;
  uint32_t lastWifiTry = millis();
  uint32_t disconnectedSince = millis();
  bool pollSoon = false;

  for (;;) {
    // ---- Einrichtungsmodus: nur die Webseite bedienen ----
    if (portalActive()) {
      {
        Lock l;
        shared.setupMode = true;
        shared.wifiOk = false;
        shared.apiOk = false;
        strlcpy(shared.apName, portalApName(), sizeof(shared.apName));
      }
      portalLoop();
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }

    if (WiFi.status() != WL_CONNECTED) {
      {
        Lock l;
        shared.wifiOk = false;
        shared.apiOk = false;
      }
      // Gespeichertes WLAN seit 60 s nicht erreichbar: Einrichtung anbieten.
      // Wird sie nicht benutzt, startet das Display nach 3 min neu und versucht es wieder.
      if (millis() - disconnectedSince > 60000) {
        portalStart(true);
        continue;
      }
      if (millis() - lastWifiTry > 15000) {
        WiFi.disconnect();
        WiFi.begin(ssid.c_str(), pass.c_str());
        lastWifiTry = millis();
      }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    disconnectedSince = millis();

    if (!shared.wifiOk) {  // nur dieser Task schreibt wifiOk
      Lock l;
      shared.wifiOk = true;
      strlcpy(shared.ip, WiFi.localIP().toString().c_str(), sizeof(shared.ip));
      lastPoll = 0;
    }

    // ---- Druckerauswahl offen: suchen statt den gewählten Drucker abfragen ----
    if (chooserActive) {
      chooserStep();
      Command cmd;
      if (xQueueReceive(queue, &cmd, pdMS_TO_TICKS(100)) == pdTRUE) {
        execute(cmd);
        if (cmd.type == CmdType::SelectPrinter) lastPoll = 0;
      }
      continue;
    }

    // Nach einem Befehl kurz darauf abfragen, damit die Anzeige schnell nachzieht.
    // Ohne gewählten Drucker wird nur auf Befehle (z. B. Suche) gewartet.
    bool haveHost = curHost[0] != '\0';
    uint32_t interval = pollSoon ? 300 : POLL_INTERVAL_MS;
    uint32_t since = millis() - lastPoll;
    if (haveHost && (lastPoll == 0 || since >= interval)) {
      pollStatus();
      bool ready, online;
      {
        Lock l;
        online = shared.apiOk;
        ready = shared.apiOk && shared.klippy == KlippyState::Ready;
      }
      if (!ready) capsWanted = true;        // nach einem Neustart von Klipper neu lesen
      else {
        // Alles in einem Durchgang, damit die Anzeige nicht stückweise entsteht
        if (capsWanted) loadCaps();
        if (fileMetaWanted) loadFileMeta();
        if (thumbTries > 0) loadThumb();
      }
      if (online && (!piAt || millis() - piAt > PI_STATS_MS)) loadPiStats();
      if (online && (!cameraAt || millis() - cameraAt > 30000)) loadCamera();
      if (online && !shared.complete) {   // nur dieser Task setzt complete auf true
        if (ready) pollStatus();          // Werkzeuge und Schichten gibt es erst mit den Daten von eben
        Lock l;
        shared.complete = shared.apiOk;
      }
      lastPoll = millis();
      pollSoon = false;
      continue;
    }

    Command cmd;
    uint32_t wait = haveHost ? interval - since : 1000;
    if (xQueueReceive(queue, &cmd, pdMS_TO_TICKS(wait)) == pdTRUE) {
      execute(cmd);
      pollSoon = true;
      if (cmd.type == CmdType::SelectPrinter) lastPoll = 0;  // sofort abfragen
    }
  }
}

bool enqueue(CmdType type, const char *arg = "", uint16_t port = 0) {
  if (!queue) return false;
  Command c;
  c.type = type;
  c.port = port;
  strlcpy(c.arg, arg ? arg : "", sizeof(c.arg));
  // Not-Aus überholt alles, was noch wartet.
  if (type == CmdType::EmergencyStop) {
    return xQueueSendToFront(queue, &c, pdMS_TO_TICKS(50)) == pdTRUE;
  }
  return xQueueSend(queue, &c, 0) == pdTRUE;
}

}  // namespace

void moonrakerBegin() {
  setenv("TZ", TIMEZONE, 1);
  tzset();
  mutex = xSemaphoreCreateMutex();
  queue = xQueueCreate(16, sizeof(Command));
  // Core 0 ist der WLAN-Core, die Oberfläche läuft auf Core 1.
  xTaskCreatePinnedToCore(netTask, "moonraker", 12288, nullptr, 1, nullptr, 0);
}

PrinterStatus moonrakerStatus() {
  Lock l;
  return shared;
}

void moonrakerMesh(BedMesh &out) {
  Lock l;
  out = sharedMesh;
}

bool moonrakerThumb(uint8_t *px, int &w, int &h) {
  Lock l;
  if (!shared.thumbSeq) return false;
  w = thumbW;
  h = thumbH;
  memcpy(px, thumbPx, w * h * 4);
  return true;
}

bool mrRequestFileThumb(const char *path, bool big) {
  {
    Lock l;
    filePxFor[0] = '\0';   // auch bei derselben Datei neu laden, sie kann ersetzt worden sein
  }
  return enqueue(CmdType::LoadFileThumb, path, big ? 1 : 0);
}

FileThumb moonrakerFileThumb(const char *path, bool big, uint8_t *&px, int &w, int &h) {
  Lock l;
  if (strcmp(filePxFor, path) || fileBig != big) return FileThumb::Loading;
  if (!filePx) return FileThumb::None;
  w = fileW;
  h = fileH;
  px = filePx;
  filePx = nullptr;
  filePxFor[0] = '\0';
  return FileThumb::Ready;
}

void moonrakerFiles(FileList &out) {
  Lock l;
  out = sharedFiles;
}

bool mrGcode(const char *script) { return enqueue(CmdType::Gcode, script); }
bool mrPause() { return enqueue(CmdType::Pause); }
bool mrResume() { return enqueue(CmdType::Resume); }
bool mrCancel() { return enqueue(CmdType::Cancel); }
bool mrEmergencyStop() { return enqueue(CmdType::EmergencyStop); }
bool mrFirmwareRestart() { return enqueue(CmdType::FirmwareRestart); }
bool mrStartPrint(const char *path) { return enqueue(CmdType::StartPrint, path); }
bool mrRequestFiles() { return enqueue(CmdType::ListFiles); }
bool mrRequestMesh() { return enqueue(CmdType::LoadMesh); }

bool mrChooser(bool rescan) {
  {
    Lock l;
    sharedDisc.active = true;   // gleich anzeigen, nicht erst, wenn der Task den Befehl holt
    if (rescan) sharedDisc.scanning = true;
    sharedDisc.seq++;
  }
  return enqueue(CmdType::Chooser, "", rescan ? 1 : 0);
}

bool mrPost(const char *path, const char *what) {
  char arg[160];
  snprintf(arg, sizeof(arg), "%s|%s", path, what);
  return enqueue(CmdType::Post, arg);
}

bool mrWifiSetup() { return enqueue(CmdType::WifiSetup); }

bool mrSelectPrinter(const char *host, uint16_t port) {
  {
    Lock l;
    shared.complete = false;   // auch beim selben Drucker auf frische Daten warten
  }
  return enqueue(CmdType::SelectPrinter, host, port);
}

void moonrakerDiscovery(Discovery &out) {
  Lock l;
  out = sharedDisc;
}
