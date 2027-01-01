// Oberfläche für das runde 480x480-Display.
// Hinweis: Die LVGL-Standardschrift Montserrat kennt keine Umlaute und kein
// Gradzeichen. Darum steht auf dem Display "ue" statt "ü" und "C" statt "°C".

#include "Ui.h"
#include "config.h"
#include "Icons.h"
#include "Background.h"
#include "Themes.h"
#include "Camera.h"
#include "WifiUpdate.h"

#include <lvgl.h>
#include <Preferences.h>
#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <time.h>

namespace {

// ---------------------------------------------------------------
// Farben des gewählten Themas
// ---------------------------------------------------------------
const Theme *theme = &THEMES[0];
#define COL_BG (theme->bg)
#define COL_TEXT (theme->text)
#define COL_DIM (theme->dim)
#define COL_RING (theme->ring)
#define COL_ACCENT (theme->accent)
#define COL_OK (theme->ok)
#define COL_WARN (theme->warn)
#define COL_ERR (theme->err)
#define COL_HOT (theme->hot)
#define COL_BED (theme->bed)

lv_color_t col(uint32_t hex) { return lv_color_hex(hex); }

// ---------------------------------------------------------------
// Zustand
// ---------------------------------------------------------------
enum class View : uint8_t { Status, Menu, Edit, Confirm, Files, Chooser, Setup, Mesh, Camera, Pi, Thumb, Update };

enum class Act : uint8_t {
  Back, Sub, Files, StartPrint, Pause, Resume, Cancel, EmergencyStop, FirmwareRestart,
  KlipperRestart, HostReboot, HostShutdown, ChangePrinter, WifiSetup, Brightness, LedLight, LedCount, Rotation, Background, ThemeSel, Speed, Flow,
  Home, ZTilt, Qgl, JogX, JogY, JogZ, MoveStep, MotorsOff,
  Preheat, HotendTemp, BedTemp, Cooldown,
  ZOffset, ZStep, ZReset, ZSave,
  MeshShow, MeshCalibrate, MeshLoad, MeshClear, MeshSave,
  Fan, FilLoad, FilUnload, FilTemp,
  ToolSelect, ToolPark, Camera, PiInfo, Update
};

// Untermenüs wie im LCD-Projekt
enum class MenuId : uint8_t { Main, Home, Move, Heat, ZOffset, Mesh, Fans, Filament, Tools, System, Light,
                               Device };  // Device = System im Startbildschirm, ohne Drucker

struct MenuItem {
  Act act;
  int arg;            // z. B. Untermenü, Achse, Lüfter-Nummer
  char label[40];
};

View view = View::Status;
PrinterStatus st;
bool haveStatus = false;
uint32_t lastInputAt = 0;
uint32_t lastErrorSeq = 0;
int brightness = DISPLAY_BRIGHTNESS;
int ledLevel = LED_BRIGHTNESS;   // Gehäuselicht in Prozent, 0 = aus
int ledCount = LED_COUNT;        // LEDs am Streifen, 0 = keiner
int rotation = 0;                // Bilddrehung in Grad, 0 bis 359
bool editFine = false;           // Bild drehen: erst 90-Grad-Schritte, dann 1 Grad
Preferences prefs;

// Menü
constexpr int MAX_MENU = 20;
constexpr int NODE_RADIUS_MENU = 182;  // Abstand der Menü-Kreise von der Mitte
MenuItem menu[MAX_MENU];
int menuCount = 0;
int menuSel = 0;
MenuId menuId = MenuId::Main;
MenuId lightParent = MenuId::System;  // Helligkeit gibt es in beiden Systemmenüs
int mainSel = 0;              // Auswahl im Hauptmenü, wenn ein Untermenü offen ist

// Einstellungen, die im Menü gewählt werden (wie im LCD-Projekt)
const float MOVE_STEPS[] = {0.1f, 1.0f, 10.0f};
const float Z_STEPS[] = {0.005f, 0.01f, 0.025f, 0.05f, 0.1f};
int moveStepIdx = 1;          // 1 mm
int zStepIdx = 1;             // 0,01 mm
int filamentTemp = PREHEAT_PLA_HOTEND;
int editArg = 0;

// Wert einstellen
Act editAct = Act::Back;
bool editFromStatus = false;  // von der Statusanzeige angetippt, danach dorthin zurück
bool editTurned = false;      // seit dem Öffnen gedreht
bool editLive = false;      // true: jede Rastung wird direkt gesendet
int editValue = 0, editMin = 0, editMax = 100, editStep = 1;
int livePending = 0;        // Rastungen, die noch nicht gesendet sind
int liveSent = 0;           // bereits gesendete Rastungen
float liveBase = 0;
uint32_t lastLiveSend = 0;

// Thema und Hintergrund, für jeden Drucker und den Startbildschirm eigens gespeichert
int themeSel = DEFAULT_THEME;
int background = DEFAULT_BACKGROUND;
char lookId[10] = "start";            // Prüfsumme der Druckeradresse oder "start"

// Laufender Werkzeugwechsel. Moonraker antwortet erst danach, darum
// verfolgt das Display ihn am aktiven Werkzeug.
constexpr uint32_t TOOL_CHANGE_MS = 180000;  // mit Homing dauert es am längsten
bool toolBusy = false;
int toolWanted = TOOL_UNKNOWN;
uint32_t toolSince = 0;

// Rückfrage
Act confirmAct = Act::Back;
bool confirmYes = false;
uint32_t confirmAt = 0;       // seit wann die Rückfrage offen ist
View confirmReturn = View::Status;
char confirmArg[96] = "";
int confirmNum = 0;

// Dateien
FileList files;
bool filesWaiting = false;
uint32_t filesSeqAtRequest = 0;
int fileSel = 0;

// Druckersuche
// Druckerauswahl
Discovery disc;
uint32_t discSeqShown = UINT32_MAX;
int chooserSel = 0;
char chooserKey[20] = "";    // Host des gewählten Eintrags, "#system" = Systemmenü
bool chooserDimmed = false;
bool chooserWifiShown = false;
bool bootChooserDone = false;

// Gewählter Drucker, während die Auswahl noch zu sehen ist: Erst wenn seine Daten
// da sind, erscheint die Statusanzeige, dann gleich vollständig.
bool opening = false;
char openHost[48] = "";
uint16_t openPort = 0;
uint32_t openAt = 0;
constexpr uint32_t OPEN_MAX_MS = 3000;
lv_obj_t *bootCover = nullptr;   // bleibt nach dem Start schwarz, bis der Hintergrund fertig ist
constexpr uint32_t BOOT_COVER_MS = 4000;

// Verbindung zum gewählten Drucker (wie eine Sitzung im LCD-Projekt)
bool sessionActive = false;
char sessionName[32] = "";
uint32_t lostSince = 0;

// Widgets
lv_obj_t *scrStatus, *scrMenu, *scrEdit, *scrConfirm, *scrFiles, *scrMesh, *scrChooser, *scrCamera, *scrPi, *scrUpdate;
lv_obj_t *sRing, *sNet, *sPi, *sState, *sBig, *sFile, *sLayer, *sTime, *sHot, *sBed, *sHint, *sEnd, *sEndDate;
lv_obj_t *sThumb;            // Vorschaubild der Druckdatei neben der Prozentzahl
lv_image_dsc_t thumbImg = {};
uint8_t *thumbPx = nullptr;
uint32_t thumbSeq = 0;       // dieses Bild liegt in thumbPx
lv_obj_t *sHotArc, *sBedArc, *sName, *sClock, *sDate, *sInfo;  // Leerlauf
lv_obj_t *sCapHot, *sTool[MAX_TOOLS];
int sToolCount = -1;                 // zuletzt angeordnete Werkzeuge
lv_obj_t *mTitle, *mCenter, *mName, *mValue, *mHint;
int zoomFromX = 0, zoomFromY = 0;   // Startpunkt der Animation: der gewählte Kreis
int zoomSel = -1;                    // zuletzt animierter Eintrag
MenuId zoomMenu = MenuId::Main;
constexpr int MENU_NODES = 20;
lv_obj_t *mNode[MENU_NODES], *mNodeLbl[MENU_NODES], *mNodeImg[MENU_NODES];
// Statt Schriftzeichen eine Grafik aus Icons.h
const char *const ICON_SUN = "#sun";
const char *const ICON_FAN = "#fan";
const char *const ICON_THERMO = "#thermo";

const lv_image_dsc_t *iconImage(const char *icon) {
  if (icon == ICON_SUN) return &SUN_ICON;
  if (icon == ICON_FAN) return &FAN_ICON;
  if (icon == ICON_THERMO) return &THERMO_ICON;
  return nullptr;
}
int mLaidOut = -1;
int mSizeShown = 0;
lv_obj_t *eRing, *eTitle, *eValue, *eUnit, *eInfo, *eHint;
lv_obj_t *cTitle, *cText, *cNo, *cYes, *cHint;
lv_obj_t *fRing, *fTitle, *fIcon, *fImg, *fPrev, *fName, *fNext, *fNext2, *fHint;
constexpr int FILE_IMG_Y = -126, FILE_NAME_Y = 14;
lv_image_dsc_t fileImg = {};
uint8_t *filePx = nullptr;
enum class ThumbStep : uint8_t { Wanted, Asked, Done };
ThumbStep fileThumbStep = ThumbStep::Done;
uint32_t fileThumbAt = 0;
lv_obj_t *scrSetup, *wTitle, *wQr, *wName, *wInfo, *wHint;
lv_obj_t *toastLbl;
uint32_t toastUntil = 0;

// ---------------------------------------------------------------
// Hilfsfunktionen
// ---------------------------------------------------------------
lv_obj_t *makeScreen() {
  lv_obj_t *s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, col(COL_BG), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(s, col(COL_TEXT), 0);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  return s;
}

lv_obj_t *makeLabel(lv_obj_t *parent, const lv_font_t *font, int x, int y, int w,
                    uint32_t color = COL_TEXT) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, col(color), 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(l, w);
  lv_obj_align(l, LV_ALIGN_CENTER, x, y);
  lv_label_set_text(l, "");
  return l;
}

lv_obj_t *makeRing(lv_obj_t *parent, int size, int width, uint32_t color) {
  lv_obj_t *a = lv_arc_create(parent);
  lv_obj_set_size(a, size, size);
  lv_obj_center(a);
  lv_arc_set_rotation(a, 270);
  lv_arc_set_bg_angles(a, 0, 360);
  lv_arc_set_range(a, 0, 1000);
  lv_arc_set_value(a, 0);
  lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, width, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, col(COL_RING), LV_PART_MAIN);
  lv_obj_set_style_arc_color(a, col(color), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(a, theme->ringRound, LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(a, theme->ringRound, LV_PART_INDICATOR);
  return a;
}

// Teilt einen Ring in Blöcke: kurze Striche in Hintergrundfarbe darüber
void splitRing(lv_obj_t *parent, int inner, int outer) {
  constexpr int GAPS = 16;
  if (!theme->blocks) return;
  static lv_point_precise_t points[2][GAPS][2];   // LVGL merkt sich nur den Zeiger
  lv_point_precise_t(*p)[2] = points[parent == scrStatus ? 0 : 1];
  for (int i = 0; i < GAPS; i++) {
    const float a = 2 * (float)M_PI * i / GAPS;
    p[i][0] = {(lv_value_precise_t)lroundf(240 + inner * cosf(a)), (lv_value_precise_t)lroundf(240 + inner * sinf(a))};
    p[i][1] = {(lv_value_precise_t)lroundf(240 + outer * cosf(a)), (lv_value_precise_t)lroundf(240 + outer * sinf(a))};
    lv_obj_t *l = lv_line_create(parent);
    lv_line_set_points(l, p[i], 2);
    lv_obj_set_style_line_width(l, 5, 0);
    lv_obj_set_style_line_color(l, col(COL_BG), 0);
  }
}

// Nur neu zeichnen, wenn sich etwas ändert.
void setText(lv_obj_t *l, const char *t) {
  if (strcmp(lv_label_get_text(l), t) != 0) lv_label_set_text(l, t);
}

void setTextColor(lv_obj_t *l, uint32_t hex) {
  lv_color_t now = lv_obj_get_style_text_color(l, 0);
  lv_color_t want = col(hex);
  if (now.red != want.red || now.green != want.green || now.blue != want.blue) {
    lv_obj_set_style_text_color(l, want, 0);
  }
}

void setRing(lv_obj_t *ring, int value, uint32_t hex) {
  if (lv_arc_get_value(ring) != value) lv_arc_set_value(ring, value);
  lv_color_t now = lv_obj_get_style_arc_color(ring, LV_PART_INDICATOR);
  lv_color_t want = col(hex);
  if (now.red != want.red || now.green != want.green || now.blue != want.blue) {
    lv_obj_set_style_arc_color(ring, want, LV_PART_INDICATOR);
  }
}

// LVGL zeichnet bei jedem Setzen neu, auch wenn sich nichts ändert. Darum
// vergleichen diese Funktionen vorher.
void setHidden(lv_obj_t *o, bool hidden) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) == hidden) return;
  if (hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}

void setNodeStyle(lv_obj_t *n, int borderWidth, uint32_t border, uint32_t bg) {
  if (lv_obj_get_style_border_width(n, 0) != borderWidth) lv_obj_set_style_border_width(n, borderWidth, 0);
  if (!lv_color_eq(lv_obj_get_style_border_color(n, 0), col(border))) lv_obj_set_style_border_color(n, col(border), 0);
  if (!lv_color_eq(lv_obj_get_style_bg_color(n, 0), col(bg))) lv_obj_set_style_bg_color(n, col(bg), 0);
  const int glow = borderWidth > 2 ? theme->glow : 0;  // nur der gewählte leuchtet
  if (lv_obj_get_style_shadow_width(n, 0) != glow) lv_obj_set_style_shadow_width(n, glow, 0);
  if (glow && !lv_color_eq(lv_obj_get_style_shadow_color(n, 0), col(border))) lv_obj_set_style_shadow_color(n, col(border), 0);
}

void toast(const char *msg, uint32_t color = COL_ACCENT, uint32_t ms = 2500) {
  lv_label_set_text(toastLbl, msg);
  lv_obj_set_style_bg_color(toastLbl, col(color), 0);
  setHidden(toastLbl, false);
  toastUntil = millis() + ms;
}

void queueFullToast() { toast("Befehl nicht gesendet:\nWarteschlange voll", COL_ERR); }

const char *baseName(const char *path) {
  const char *slash = strrchr(path, '/');
  return slash ? slash + 1 : path;
}

// Listen laufen nicht im Kreis: am Anfang und Ende bleibt die Auswahl stehen.
// Im Kreis gibt es kein Ende: hinter dem letzten Eintrag kommt wieder der erste.
int wrapSel(int v, int count) {
  if (count <= 0) return 0;
  return ((v % count) + count) % count;
}

int clampSel(int v, int count) {
  if (count <= 0) return 0;
  return v < 0 ? 0 : (v >= count ? count - 1 : v);
}

void formatDuration(char *buf, size_t len, const char *prefix, float seconds) {
  int s = (int)seconds;
  if (s >= 3600) snprintf(buf, len, "%s %d:%02d h", prefix, s / 3600, (s % 3600) / 60);
  else snprintf(buf, len, "%s %d min", prefix, (s + 59) / 60);
}

bool isReady() { return st.apiOk && st.klippy == KlippyState::Ready; }

bool axisHomed(char axis) { return strchr(st.homedAxes, axis) != nullptr; }

void loadScreen(lv_obj_t *scr, View v) {
  view = v;
  if (lv_screen_active() != scr) lv_screen_load(scr);
}

// ---------------------------------------------------------------
// Hintergrund
// ---------------------------------------------------------------
// Die Motive berechnet ein eigener Task (je 1 bis 3 s), sie liegen im PSRAM.
// Alle zugleich ließen der Kamera zu wenig Platz (bis 3,9 MB). Bereit liegen
// darum nur die eingestellten und die, die beim Drehen als Nächste kommen.
constexpr int BG_KEEP = 6;
lv_image_dsc_t bgImage[BG_COUNT] = {};
volatile bool bgReady[BG_COUNT] = {};
volatile int bgWanted = BG_BLACK;
volatile int bgHome[2] = {BG_BLACK, BG_BLACK};  // Startbildschirm, Drucker
int bgShown = BG_BLACK;

// 0 = am wichtigsten. Jeder Wert kommt nur einmal vor.
int backgroundRank(int style) {
  const int want = bgWanted;
  int rank = 0;
  auto score = [&](int i) {
    if (i == want) return 0;
    if (i == bgHome[0] || i == bgHome[1]) return 1;
    return 1 + abs(i - want);
  };
  const int mine = score(style);
  for (int i = BG_BLACK + 1; i < BG_COUNT; i++) {
    const int other = score(i);
    if (other < mine || (other == mine && i < style)) rank++;
  }
  return rank;
}

// Ein Bild auf Vorrat zurückstellen, wenn ein anderes sofort gebraucht wird
bool backgroundUrgent(int style) {
  const int want = bgWanted;
  return want != style && want != BG_BLACK && !bgReady[want];
}

void computeBackground(int style) {
  if (style <= BG_BLACK || style >= BG_COUNT || bgReady[style]) return;
  const size_t size = BG_SIZE * BG_SIZE * 2;
  uint16_t *px = (uint16_t *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
  BgWave *waves = (BgWave *)heap_caps_malloc(6 * sizeof(BgWave), MALLOC_CAP_SPIRAM);
  if (px && waves && backgroundDraw(px, style, waves, backgroundUrgent)) {
    lv_image_dsc_t &d = bgImage[style];
    d.header.magic = LV_IMAGE_HEADER_MAGIC;
    d.header.cf = LV_COLOR_FORMAT_RGB565;
    d.header.w = BG_SIZE;
    d.header.h = BG_SIZE;
    d.header.stride = BG_SIZE * 2;
    d.data_size = size;
    d.data = (const uint8_t *)px;
    __sync_synchronize();
    bgReady[style] = true;
  } else {
    heap_caps_free(px);
  }
  heap_caps_free(waves);
}

void backgroundTask(void *) {
  for (;;) {
    int best = BG_BLACK, bestRank = BG_KEEP, ready = 0;
    for (int i = BG_BLACK + 1; i < BG_COUNT; i++) {
      if (bgReady[i]) { ready++; continue; }
      const int rank = backgroundRank(i);
      if (rank < bestRank) { best = i; bestRank = rank; }
    }
    // Das gewünschte sofort, die übrigen erst, wenn Platz frei ist
    if (best != BG_BLACK && (best == bgWanted || ready < BG_KEEP)) computeBackground(best);
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

// Nicht mehr gebrauchte Bilder freigeben. Nur hier, im Task der Oberfläche,
// weil LVGL sie sonst gerade zeichnen könnte.
void trimBackgrounds() {
  for (int i = BG_BLACK + 1; i < BG_COUNT; i++) {
    if (!bgReady[i] || i == bgShown || backgroundRank(i) < BG_KEEP) continue;
    uint8_t *px = (uint8_t *)bgImage[i].data;
    lv_image_cache_drop(&bgImage[i]);
    bgImage[i].data = nullptr;
    __sync_synchronize();
    bgReady[i] = false;
    heap_caps_free(px);
  }
}

// Setzt das gewünschte Bild, sobald es fertig ist. Gilt für alle Bildschirme
// außer der WLAN-Einrichtung, die bleibt für den QR-Code ohne Bild.
void updateBackground() {
  trimBackgrounds();
  if (bgShown == bgWanted || (bgWanted != BG_BLACK && !bgReady[bgWanted])) return;
  bgShown = bgWanted;
  const lv_image_dsc_t *img = bgShown == BG_BLACK ? nullptr : &bgImage[bgShown];
  for (lv_obj_t *s : {scrStatus, scrMenu, scrEdit, scrConfirm, scrFiles, scrMesh, scrPi, scrChooser}) {
    lv_obj_set_style_bg_image_src(s, img, 0);
  }
}

void applyBackground(int style) {
  bgWanted = style;
  updateBackground();
}

// ---------------------------------------------------------------
// Thema und Hintergrund je Drucker und für den Startbildschirm
// ---------------------------------------------------------------
void rebuildUi();

// NVS-Schlüssel sind höchstens 15 Zeichen lang. Jedes Thema merkt sich
// seinen eigenen Hintergrund.
void backgroundKey(int t, char *key, size_t len) {
  if (t == 0) snprintf(key, len, "bg%s", lookId);
  else snprintf(key, len, "b%d%s", t, lookId);
}

int savedBackground(int t) {
  char key[16];
  backgroundKey(t, key, sizeof(key));
  return constrain(prefs.getInt(key, t == 0 ? DEFAULT_BACKGROUND : THEMES[t].background), 0, BG_COUNT - 1);
}

void applyTheme(int t) {
  if (theme != &THEMES[t]) {
    theme = &THEMES[t];
    rebuildUi();
  }
  background = savedBackground(t);
  applyBackground(background);
  boardSetLeds(theme->accent, ledLevel);
}

void rememberBackground() { bgHome[strcmp(lookId, "start") ? 1 : 0] = background; }

void loadLook() {
  char key[16];
  snprintf(key, sizeof(key), "th%s", lookId);
  themeSel = constrain(prefs.getInt(key, DEFAULT_THEME), 0, THEME_COUNT - 1);
  applyTheme(themeSel);
  rememberBackground();
}

// Statt der Adresse steht im Schlüssel ihre Prüfsumme, sie wäre zu lang.
void printerLookId(const char *host, uint16_t port) {
  uint32_t h = 2166136261u;
  for (const char *p = host; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
  h = (h ^ port) * 16777619u;
  snprintf(lookId, sizeof(lookId), "%08lx", (unsigned long)h);
}

void loadPrinterLook(const char *host, uint16_t port) {
  printerLookId(host, port);
  loadLook();
}

// In der Auswahl schon den Hintergrund des markierten Druckers berechnen lassen,
// damit er beim Öffnen gleich mit der Schrift erscheint
void preparePrinterLook(const char *host, uint16_t port) {
  char keep[sizeof(lookId)], key[16];
  strlcpy(keep, lookId, sizeof(keep));
  printerLookId(host, port);
  snprintf(key, sizeof(key), "th%s", lookId);
  const int t = constrain(prefs.getInt(key, DEFAULT_THEME), 0, THEME_COUNT - 1);
  bgHome[1] = savedBackground(t);
  strlcpy(lookId, keep, sizeof(lookId));
}

void loadStartLook() {
  strlcpy(lookId, "start", sizeof(lookId));
  loadLook();
}

// Bild drehen und alles neu zeichnen
void applyRotation(int degrees) {
  boardSetRotation(degrees);
  if (lv_screen_active()) lv_obj_invalidate(lv_screen_active());
}

// Vorschau beim Einstellen verwerfen
// Beim Einstellen der Anzahl leuchtet der Streifen immer, die letzte LED weiß
void previewLedCount(int count) {
  boardSetLedCount(count, true);
  boardSetLeds(theme->accent, std::max(ledLevel, 30));
}

void applyLedCount() {
  boardSetLedCount(ledCount, false);
  boardSetLeds(theme->accent, ledLevel);
}

void revertEdit() {
  if (editAct == Act::Brightness) boardSetBrightness(brightness);
  if (editAct == Act::LedLight) boardSetLeds(theme->accent, ledLevel);
  if (editAct == Act::LedCount) applyLedCount();
  if (editAct == Act::Rotation) applyRotation(rotation);
  if (editAct == Act::Background) applyBackground(background);
  if (editAct == Act::ThemeSel) applyTheme(themeSel);
}

// ---------------------------------------------------------------
// Statusanzeige
// ---------------------------------------------------------------
// Temperaturbogen am Rand, füllt sich von unten nach oben
lv_obj_t *makeGauge(lv_obj_t *parent, int from, bool reverse, uint32_t color) {
  lv_obj_t *a = makeRing(parent, 464, theme->ringWidth, color);
  lv_arc_set_rotation(a, from);
  lv_arc_set_bg_angles(a, 0, 130);
  if (reverse) lv_arc_set_mode(a, LV_ARC_MODE_REVERSE);
  return a;
}

constexpr int LAYER_W = 410;   // breiter passt es nicht in den Ring

void buildStatus() {
  scrStatus = makeScreen();
  sRing = makeRing(scrStatus, 464, theme->ringWidth, COL_ACCENT);
  sNet = makeLabel(scrStatus, &lv_font_montserrat_20, 0, -186, 40);
  sPi = makeLabel(scrStatus, &lv_font_montserrat_16, 14, -186, 124, COL_DIM);
  sState = makeLabel(scrStatus, &lv_font_montserrat_26, 0, -148, 340);
  sBig = makeLabel(scrStatus, &lv_font_montserrat_48, 0, -88, 300);
  sThumb = lv_image_create(scrStatus);
  setHidden(sThumb, true);
  sFile = makeLabel(scrStatus, &lv_font_montserrat_20, 0, -32, 330, COL_DIM);
  lv_label_set_long_mode(sFile, LV_LABEL_LONG_SCROLL_CIRCULAR);
  sLayer = makeLabel(scrStatus, &lv_font_montserrat_20, 0, -20, LAYER_W);
  setHidden(sLayer, true);
  sTime = makeLabel(scrStatus, &lv_font_montserrat_22, 0, 8, 330);

  sHot = makeLabel(scrStatus, &lv_font_montserrat_28, -88, 78, 170);
  sBed = makeLabel(scrStatus, &lv_font_montserrat_28, 88, 78, 170);
  sCapHot = makeLabel(scrStatus, &lv_font_montserrat_16, -88, 112, 170, COL_DIM);
  lv_obj_t *capBed = makeLabel(scrStatus, &lv_font_montserrat_16, 88, 112, 170, COL_DIM);
  lv_label_set_text(sCapHot, "Hotend C");
  lv_label_set_text(capBed, "Bett C");

  for (lv_obj_t *&t : sTool) {
    t = makeLabel(scrStatus, &lv_font_montserrat_16, 0, 40, 40);
    lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(t, col(COL_RING), 0);
    lv_obj_set_style_radius(t, std::min(theme->radius, 12), 0);
    lv_obj_set_style_pad_ver(t, 3, 0);
    setHidden(t, true);
  }

  sHint = makeLabel(scrStatus, &lv_font_montserrat_16, 0, 164, 240, COL_DIM);
  sEnd = makeLabel(scrStatus, &lv_font_montserrat_22, 0, 150, 280);
  sEndDate = makeLabel(scrStatus, &lv_font_montserrat_18, 0, 177, 240, COL_DIM);
  setHidden(sEnd, true);
  setHidden(sEndDate, true);

  // Leerlauf: Name, Uhr und Temperaturbögen statt des leeren Fortschritts
  sHotArc = makeGauge(scrStatus, 115, false, COL_HOT);
  sBedArc = makeGauge(scrStatus, 295, true, COL_BED);
  splitRing(scrStatus, 232 - theme->ringWidth - 1, 234);
  sName = makeLabel(scrStatus, &lv_font_montserrat_28, 0, -148, 260);
  lv_label_set_long_mode(sName, LV_LABEL_LONG_DOT);
  lv_obj_set_height(sName, 34);
  sClock = makeLabel(scrStatus, &lv_font_montserrat_48, 0, -58, 300);
  sDate = makeLabel(scrStatus, &lv_font_montserrat_20, 0, -18, 300, COL_DIM);
  sInfo = makeLabel(scrStatus, &lv_font_montserrat_18, 0, 24, 330, COL_DIM);
  lv_label_set_long_mode(sInfo, LV_LABEL_LONG_SCROLL_CIRCULAR);
}

// Hat der Drucker mehrere Werkzeuge, stehen sie als Reihe über den
// Temperaturen. Grün ist das Werkzeug am Kopf, orange das gerade gewünschte.
void renderTools() {
  const int n = isReady() && sessionActive && st.tools.count > 1 ? st.tools.count : 0;
  char buf[24];
  if (n != sToolCount) {
    sToolCount = n;
    for (int i = 0; i < MAX_TOOLS; i++) {
      setHidden(sTool[i], i >= n);
      if (i >= n) continue;
      snprintf(buf, sizeof(buf), "T%d", i);
      setText(sTool[i], buf);
      lv_obj_set_x(sTool[i], (2 * i - n + 1) * 23);
    }
  }
  for (int i = 0; i < n; i++) {
    const bool on = i == st.toolActive, wanted = toolBusy && i == toolWanted;
    const lv_color_t bg = col(on ? COL_OK : wanted ? COL_WARN : COL_RING);
    if (!lv_color_eq(lv_obj_get_style_bg_color(sTool[i], 0), bg)) lv_obj_set_style_bg_color(sTool[i], bg, 0);
    setTextColor(sTool[i], on || wanted ? COL_BG : COL_DIM);
  }
  if (!n || st.toolActive == TOOL_UNKNOWN) strlcpy(buf, "Hotend C", sizeof(buf));
  else if (st.toolActive == TOOL_NONE) strlcpy(buf, "kein Werkzeug", sizeof(buf));
  else snprintf(buf, sizeof(buf), "Hotend T%d C", st.toolActive);
  setText(sCapHot, buf);

  // Mit der Werkzeugreihe rückt der Leerlauf etwas nach oben
  const int up = n ? 10 : 0;
  if (lv_obj_get_style_y(sClock, LV_PART_MAIN) != -58 - up) {
    lv_obj_set_y(sClock, -58 - up);
    lv_obj_set_y(sDate, -18 - up - up / 4);
    lv_obj_set_y(sInfo, 24 - 2 * up - up / 2);
  }
}

// Bereit und kein Druck: Uhr, Datum, Homing und Mesh, Temperaturen als Bögen
// Uhrzeit und Datum; false = Moonraker hat die Uhr noch nicht gestellt
bool formatTime(time_t when, char *clock, size_t clockLen, char *date, size_t dateLen) {
  static const char *const days[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
  tm t;
  localtime_r(&when, &t);
  if (t.tm_year + 1900 < 2024) return false;
  snprintf(clock, clockLen, "%02d:%02d", t.tm_hour, t.tm_min);
  snprintf(date, dateLen, "%s %d.%d.%d", days[t.tm_wday], t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
  return true;
}

void renderIdle() {
  char buf[128], date[40];
  setText(sName, sessionName);

  if (!formatTime(time(nullptr), buf, sizeof(buf), date, sizeof(date))) {
    strlcpy(buf, "--:--", sizeof(buf));
    date[0] = '\0';
  }
  setText(sClock, buf);
  setText(sDate, date);

  // Eine Meldung vom Drucker (M117) geht vor
  if (st.note[0] || st.message[0]) {
    strlcpy(buf, st.note[0] ? st.note : st.message, sizeof(buf));
  } else {
    char axes[4] = "";
    for (const char *p = st.homedAxes; *p && strlen(axes) < 3; p++) {
      const char up[2] = {(char)toupper((unsigned char)*p), '\0'};
      strlcat(axes, up, sizeof(axes));
    }
    snprintf(buf, sizeof(buf), LV_SYMBOL_HOME " %s", axes[0] ? axes : "kein Homing");
    if (st.hasBedMesh) {
      strlcat(buf, "     " LV_SYMBOL_BARS " ", sizeof(buf));
      strlcat(buf, st.meshProfile[0] ? st.meshProfile : "kein Mesh", sizeof(buf));
    }
  }
  setText(sInfo, buf);

  setRing(sHotArc, constrain((int)lroundf(st.hotend * 1000 / max(st.maxHotend, 1)), 0, 1000), COL_HOT);
  setRing(sBedArc, constrain((int)lroundf(st.bed * 1000 / max(st.maxBed, 1)), 0, 1000), COL_BED);
}

uint32_t piTempColor(uint32_t normal) {
  return st.pi.temp >= PI_HOT ? COL_ERR : st.pi.temp >= PI_WARM ? COL_WARN : normal;
}

// "Pi 50°  8 %", fehlende Werte bleiben weg
void piText(char *buf, size_t len) {
  strlcpy(buf, "Pi", len);
  size_t used = strlen(buf);
  if (st.pi.temp >= 0) used += snprintf(buf + used, len - used, " %.0f\u00b0", st.pi.temp);
  if (st.pi.load >= 0) snprintf(buf + used, len - used, "  %.0f %%", st.pi.load);
}

void showThumb(lv_obj_t *obj, lv_image_dsc_t &d, const uint8_t *px, int w, int h) {
  d.header.magic = LV_IMAGE_HEADER_MAGIC;
  d.header.cf = LV_COLOR_FORMAT_ARGB8888;
  d.header.w = w;
  d.header.h = h;
  d.header.stride = w * 4;
  d.data_size = w * h * 4;
  d.data = px;
  lv_image_set_src(obj, &d);
  lv_obj_invalidate(obj);
}

// Das Vorschaubild steht links neben der Prozentzahl, beide zusammen mittig.
// Ohne Bild bleibt die Zahl in der Mitte.
void renderThumb(bool job, int y) {
  if (job && st.thumbSeq && st.thumbSeq != thumbSeq) {
    if (!thumbPx) thumbPx = (uint8_t *)heap_caps_malloc(THUMB_W * THUMB_H * 4, MALLOC_CAP_SPIRAM);
    int w, h;
    if (thumbPx && moonrakerThumb(thumbPx, w, h)) {
      thumbSeq = st.thumbSeq;
      showThumb(sThumb, thumbImg, thumbPx, w, h);
    }
  }
  const bool show = job && st.thumbSeq && st.thumbSeq == thumbSeq;
  int x = 0;
  if (show) {
    if (!lv_image_get_src(sThumb)) lv_image_set_src(sThumb, &thumbImg);   // nach einem Themenwechsel
    constexpr int NUMBER_W = 118, GAP = 12;
    const int w = thumbImg.header.w, left = -(w + GAP + NUMBER_W) / 2;
    lv_obj_align(sThumb, LV_ALIGN_CENTER, left + w / 2, y);
    x = left + w + GAP + NUMBER_W / 2;
  }
  setHidden(sThumb, !show);
  if (lv_obj_get_style_x(sBig, LV_PART_MAIN) != x) lv_obj_set_x(sBig, x);
  if (lv_obj_get_style_y(sBig, LV_PART_MAIN) != y) lv_obj_set_y(sBig, y);
}

void renderStatus() {
  const char *state = "Bereit";
  uint32_t color = COL_OK;

  if (st.setupMode) { state = "WLAN einrichten"; color = COL_WARN; }
  else if (!st.wifiOk) { state = "WLAN getrennt"; color = COL_ERR; }
  else if (!sessionActive) { state = "Kein Drucker"; color = COL_WARN; }
  else if (!st.apiOk) { state = "Verbinde ..."; color = COL_WARN; }
  else switch (st.klippy) {
    case KlippyState::Startup: state = "Klipper startet"; color = COL_WARN; break;
    case KlippyState::Shutdown: state = "Klipper gestoppt"; color = COL_ERR; break;
    case KlippyState::Error: state = "Klipper Fehler"; color = COL_ERR; break;
    case KlippyState::Offline: state = "Klipper getrennt"; color = COL_ERR; break;
    case KlippyState::Ready:
      switch (st.print) {
        case PrintState::Printing: state = "Druckt"; color = COL_ACCENT; break;
        case PrintState::Paused: state = "Pausiert"; color = COL_WARN; break;
        case PrintState::Complete: state = "Fertig"; color = COL_OK; break;
        case PrintState::Cancelled: state = "Abgebrochen"; color = COL_WARN; break;
        case PrintState::Error: state = "Druckfehler"; color = COL_ERR; break;
        default: break;
      }
      break;
  }
  // Ohne laufenden Auftrag zählt, was der Drucker gerade tut
  if (isReady() && sessionActive && st.print != PrintState::Printing && st.print != PrintState::Paused &&
      st.print != PrintState::Error) {
    if (heatingUp(st.hotend, st.hotendTarget) || heatingUp(st.bed, st.bedTarget)) { state = "Heizt auf"; color = COL_HOT; }
    else if (st.busy) { state = "Arbeitet"; color = COL_ACCENT; }
  }
  char change[24];
  if (toolBusy && isReady()) {
    if (toolWanted == TOOL_NONE) strlcpy(change, "Parkt ...", sizeof(change));
    else snprintf(change, sizeof(change), "Holt T%d ...", toolWanted);
    state = change;
    color = COL_WARN;
  }
  setText(sState, state);
  setTextColor(sState, color);
  renderTools();

  bool ready = isReady();
  bool job = ready && (st.print == PrintState::Printing || st.print == PrintState::Paused ||
                       st.print == PrintState::Complete);
  float progress = st.print == PrintState::Complete ? 1.0f : st.progress;

  // Leerlauf hat eine eigene Aufteilung, alles andere bleibt wie beim Druck
  bool idleView = ready && sessionActive && !job && st.print != PrintState::Error;
  for (lv_obj_t *o : {sHotArc, sBedArc, sName, sClock, sDate, sInfo}) setHidden(o, !idleView);
  for (lv_obj_t *o : {sRing, sBig, sFile, sTime}) setHidden(o, idleView);
  int stateY = idleView ? -112 : -148;
  if (lv_obj_get_style_y(sState, LV_PART_MAIN) != stateY) lv_obj_set_y(sState, stateY);
  if (idleView) renderIdle();

  setRing(sRing, job ? (int)lroundf(progress * 1000) : 0, color);

  char buf[128];
  if (job) snprintf(buf, sizeof(buf), "%d%%", (int)lroundf(progress * 100));
  else strlcpy(buf, "--", sizeof(buf));
  setText(sBig, buf);
  setTextColor(sBig, job ? COL_TEXT : COL_DIM);

  // Zeile unter der Prozentzahl: Datei, Fehlermeldung oder Verbindungshinweis
  if (!st.wifiOk && st.ssid[0]) snprintf(buf, sizeof(buf), "Verbinde mit %s ...", st.ssid);
  else if (!st.wifiOk) strlcpy(buf, "Kein WLAN eingerichtet", sizeof(buf));
  else if (!sessionActive) strlcpy(buf, "Druecken = Drucker waehlen", sizeof(buf));
  else if (!st.apiOk) snprintf(buf, sizeof(buf), "%s antwortet nicht", sessionName);
  else if (st.message[0] && (st.print == PrintState::Error || !ready)) strlcpy(buf, st.message, sizeof(buf));
  else if (st.filename[0] && st.print != PrintState::Standby) strlcpy(buf, baseName(st.filename), sizeof(buf));
  else buf[0] = '\0';
  setText(sFile, buf);

  buf[0] = '\0';
  if (ready && (st.print == PrintState::Printing || st.print == PrintState::Paused)) {
    formatDuration(buf, sizeof(buf), "Laeuft", st.totalDuration);
    if (st.remaining >= 0) {
      strlcat(buf, "    ", sizeof(buf));
      const size_t used = strlen(buf);
      formatDuration(buf + used, sizeof(buf) - used, "Rest", st.remaining);
    }
  } else if (ready && st.print == PrintState::Complete) {
    formatDuration(buf, sizeof(buf), "Dauer", st.totalDuration);
  }
  setText(sTime, buf);

  // Schicht und gedruckte Höhe. Ist etwas davon bekannt, rücken die Zeilen darüber zusammen
  const bool running = ready && (st.print == PrintState::Printing || st.print == PrintState::Paused);
  buf[0] = '\0';
  if (running && st.layerTotal > 0) snprintf(buf, sizeof(buf), "Schicht %d / %d", st.layer, st.layerTotal);
  char height[32] = "";
  if (running && st.height >= 0) {
    if (st.heightTotal > 0) snprintf(height, sizeof(height), "%.1f / %.1f mm", st.height, st.heightTotal);
    else snprintf(height, sizeof(height), "%.1f mm", st.height);
  } else if (ready && st.print == PrintState::Complete && st.heightTotal > 0) {
    snprintf(height, sizeof(height), "%.1f mm", st.heightTotal);
  }
  if (height[0]) {
    strlcat(buf, buf[0] ? "    " : "Hoehe ", sizeof(buf));
    strlcat(buf, height, sizeof(buf));
  }
  const bool layers = buf[0] != '\0';
  if (layers) {
    lv_point_t size;
    lv_text_get_size(&size, buf, &lv_font_montserrat_20, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const lv_font_t *font = size.x <= LAYER_W ? &lv_font_montserrat_20 : &lv_font_montserrat_18;
    if (lv_obj_get_style_text_font(sLayer, LV_PART_MAIN) != font) lv_obj_set_style_text_font(sLayer, font, 0);
    setText(sLayer, buf);
  }
  setHidden(sLayer, !layers);
  const int fileY = layers ? -48 : -32;
  if (lv_obj_get_style_y(sFile, LV_PART_MAIN) != fileY) lv_obj_set_y(sFile, fileY);
  renderThumb(job, layers ? -96 : -88);

  if (ready) {
    if (idleView && st.hotendTarget <= 0) snprintf(buf, sizeof(buf), "%.0f", st.hotend);
    else snprintf(buf, sizeof(buf), "%.0f / %.0f", st.hotend, st.hotendTarget);
    setText(sHot, buf);
    if (idleView && st.bedTarget <= 0) snprintf(buf, sizeof(buf), "%.0f", st.bed);
    else snprintf(buf, sizeof(buf), "%.0f / %.0f", st.bed, st.bedTarget);
    setText(sBed, buf);
  } else {
    setText(sHot, "-");
    setText(sBed, "-");
  }
  setTextColor(sHot, st.hotendTarget > 0 ? COL_HOT : COL_TEXT);
  setTextColor(sBed, st.bedTarget > 0 ? COL_BED : COL_TEXT);

  // Temperatur und Auslastung des Raspberry Pi neben dem WLAN-Symbol
  const bool pi = sessionActive && st.apiOk && st.pi.known();
  if (pi) {
    piText(buf, sizeof(buf));
    setText(sPi, buf);
    setTextColor(sPi, piTempColor(COL_DIM));
  }
  setHidden(sPi, !pi);
  const int netX = pi ? -62 : 0;
  if (lv_obj_get_style_x(sNet, LV_PART_MAIN) != netX) lv_obj_set_x(sNet, netX);

  setText(sNet, LV_SYMBOL_WIFI);
  setTextColor(sNet, !st.wifiOk ? COL_ERR : (st.apiOk ? COL_OK : COL_WARN));
  if (!st.wifiOk && !st.setupMode) setText(sHint, "Druecken = WLAN einrichten");
  else if (!sessionActive || !st.apiOk) setText(sHint, "Druecken = Drucker waehlen");
  else setText(sHint, "Druecken = Menu\nLang = Drucker wechseln");

  // Beim Druck steht dort stattdessen, wann er fertig ist. In der Pause ist das offen.
  char date[40];
  char clock[16];
  const bool end = ready && sessionActive && st.print == PrintState::Printing && st.remaining >= 0 &&
                   formatTime(time(nullptr) + (time_t)st.remaining, clock, sizeof(clock), date, sizeof(date));
  if (end) {
    snprintf(buf, sizeof(buf), "Ende %s Uhr", clock);
    setText(sEnd, buf);
    setText(sEndDate, date);
  }
  setHidden(sEnd, !end);
  setHidden(sEndDate, !end);
  setHidden(sHint, end);
}

// ---------------------------------------------------------------
// Große Ansicht des Vorschaubilds, sie zoomt aus der Statusanzeige heraus
// ---------------------------------------------------------------
// Den Zoom zeichnet boardZoom direkt in den Bildspeicher. LVGL übernimmt erst
// wieder, wenn das Bild steht.
lv_obj_t *zBack = nullptr, *zImg;   // Bildschirm der großen Ansicht, nullptr = zu
lv_image_dsc_t zoomImg = {};
uint16_t *zoomSmall = nullptr;      // kleines Bild als Vorlage für den Zoom
int zoomSmallW = 0, zoomSmallH = 0;
uint16_t *zoomBig = nullptr;        // Inhalt der großen Ansicht
uint32_t zoomSeq = 0, zoomAt = 0;
char zoomPath[96] = "";
ThumbStep zoomLoad = ThumbStep::Done;   // Nachladen des scharfen Bilds
constexpr int THUMB_ZOOM_MS = 320;

void zoomContent(uint16_t *px, int w, int h) {
  zoomImg.header.magic = LV_IMAGE_HEADER_MAGIC;
  zoomImg.header.cf = LV_COLOR_FORMAT_RGB565;
  zoomImg.header.w = w;
  zoomImg.header.h = h;
  zoomImg.header.stride = w * 2;
  zoomImg.data_size = w * h * 2;
  zoomImg.data = (const uint8_t *)px;
  lv_image_set_src(zImg, &zoomImg);
  lv_obj_invalidate(zImg);
  heap_caps_free(zoomBig);
  zoomBig = px;
}

void zoomThumb(bool open) {
  const ZoomImage image = {zoomSmall, zoomSmallW, zoomSmallH, lv_color_to_u16(col(COL_BG))};
  const ZoomPlace small = {(float)lv_obj_get_style_x(sThumb, LV_PART_MAIN), (float)lv_obj_get_style_y(sThumb, LV_PART_MAIN),
                           (float)zoomSmallW};
  const ZoomPlace big = {0, 0, (float)zoomImg.header.w};
  if (open) boardZoom(image, small, big, THUMB_ZOOM_MS);
  else boardZoom(image, big, small, THUMB_ZOOM_MS);
}

void removeThumb() {
  if (!zBack) return;
  if (lv_screen_active() == zBack) lv_screen_load(scrStatus);
  lv_obj_delete(zBack);
  zBack = nullptr;
  heap_caps_free(zoomSmall);
  heap_caps_free(zoomBig);
  zoomSmall = zoomBig = nullptr;
  zoomLoad = ThumbStep::Done;
}

void openThumb() {
  removeThumb();
  zoomSmallW = thumbImg.header.w;
  zoomSmallH = thumbImg.header.h;
  int w, h;
  thumbFitBig(zoomSmallW * 8, zoomSmallH * 8, w, h);
  const size_t bytes = zoomSmallW * zoomSmallH * 2;
  zoomSmall = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!zoomSmall) zoomSmall = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  uint16_t *px = (uint16_t *)heap_caps_malloc(w * h * 2, MALLOC_CAP_SPIRAM);
  if (!zoomSmall || !px) {
    heap_caps_free(zoomSmall);
    heap_caps_free(px);
    zoomSmall = nullptr;
    return;
  }
  thumbFlatten(thumbPx, zoomSmallW * zoomSmallH, COL_BG, zoomSmall);
  thumbFrame(zoomSmall, zoomSmallW, zoomSmallH, px, w, h);   // steht nach dem Zoom, bis das scharfe da ist

  zBack = makeScreen();
  zImg = lv_image_create(zBack);
  lv_obj_center(zImg);
  zoomContent(px, w, h);
  lv_label_set_text(makeLabel(zBack, &lv_font_montserrat_18, 0, 160, 290, COL_DIM), baseName(st.filename));
  strlcpy(zoomPath, st.filename, sizeof(zoomPath));
  zoomSeq = thumbSeq;
  zoomThumb(true);
  loadScreen(zBack, View::Thumb);
  // Erst nach dem Zoom laden, das Entpacken würde ihn bremsen
  zoomLoad = ThumbStep::Wanted;
}

void closeThumb() {
  view = View::Status;
  if (!zBack) return;
  zoomThumb(false);
  removeThumb();
}

void thumbLoop() {
  if (!zBack) return;
  // Anzeige gewechselt, Druck zu Ende, neue Datei oder Verbindung weg
  if (view != View::Thumb || thumbSeq != zoomSeq || lv_obj_has_flag(sThumb, LV_OBJ_FLAG_HIDDEN)) {
    if (view == View::Thumb) view = View::Status;
    removeThumb();
    return;
  }
  if (zoomLoad == ThumbStep::Done || millis() - zoomAt < 50) return;
  zoomAt = millis();
  if (zoomLoad == ThumbStep::Wanted) {
    if (mrRequestFileThumb(zoomPath, true)) zoomLoad = ThumbStep::Asked;
    return;
  }
  int w, h;
  uint8_t *argb = nullptr;
  const FileThumb state = moonrakerFileThumb(zoomPath, true, argb, w, h);
  if (state == FileThumb::Loading) return;
  zoomLoad = ThumbStep::Done;
  if (state == FileThumb::None) return;     // dann bleibt das vergrößerte kleine
  uint16_t *px = (uint16_t *)heap_caps_malloc(w * h * 2, MALLOC_CAP_SPIRAM);
  if (px) {
    thumbFlatten(argb, w * h, COL_BG, px);
    zoomContent(px, w, h);
  }
  heap_caps_free(argb);
}

void showStatus() {
  renderStatus();
  loadScreen(scrStatus, View::Status);
}

// ---------------------------------------------------------------
// Menü
// ---------------------------------------------------------------
// Kreis für Menü und Druckerauswahl
lv_obj_t *makeNode(lv_obj_t *parent, int size, lv_obj_t **label) {
  lv_obj_t *n = lv_obj_create(parent);
  lv_obj_remove_flag(n, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(n, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(n, size, size);
  lv_obj_set_style_radius(n, theme->radius >= 100 ? LV_RADIUS_CIRCLE : theme->radius, 0);
  lv_obj_set_style_bg_color(n, col(theme->node), 0);
  lv_obj_set_style_bg_opa(n, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(n, 2, 0);
  lv_obj_set_style_pad_all(n, 0, 0);
  *label = lv_label_create(n);
  lv_obj_set_style_text_font(*label, &lv_font_montserrat_20, 0);
  lv_obj_center(*label);
  setHidden(n, true);
  return n;
}

void buildMenuScreen() {
  scrMenu = makeScreen();
  for (int i = 0; i < MENU_NODES; i++) {
    mNode[i] = makeNode(scrMenu, 64, &mNodeLbl[i]);
    mNodeImg[i] = lv_image_create(mNode[i]);
    lv_image_set_src(mNodeImg[i], &SUN_ICON);
    lv_obj_set_style_image_recolor_opa(mNodeImg[i], LV_OPA_COVER, 0);
    lv_obj_center(mNodeImg[i]);
    setHidden(mNodeImg[i], true);
  }
  mTitle = makeLabel(scrMenu, &lv_font_montserrat_18, 0, -78, 220, COL_DIM);
  // Name und Wert liegen in einem Behälter, der als Ganzes aus dem Kreis zoomt
  mCenter = lv_obj_create(scrMenu);
  lv_obj_remove_style_all(mCenter);
  lv_obj_remove_flag(mCenter, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(mCenter, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(mCenter, 250, 130);
  lv_obj_align(mCenter, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_transform_pivot_x(mCenter, 125, 0);
  lv_obj_set_style_transform_pivot_y(mCenter, 65, 0);
  mName = makeLabel(mCenter, &lv_font_montserrat_26, 0, -26, 240);
  lv_label_set_long_mode(mName, LV_LABEL_LONG_WRAP);
  mValue = makeLabel(mCenter, &lv_font_montserrat_24, 0, 26, 240, COL_ACCENT);
  mHint = makeLabel(scrMenu, &lv_font_montserrat_14, 0, 78, 200, COL_DIM);
}

void addItem(Act a, const char *label, int arg = 0) {
  if (menuCount >= MAX_MENU) return;
  MenuItem &m = menu[menuCount++];
  m.act = a;
  m.arg = arg;
  strlcpy(m.label, label, sizeof(m.label));
}

void addSub(MenuId id, const char *label) {
  char buf[40];
  snprintf(buf, sizeof(buf), "%s " LV_SYMBOL_RIGHT, label);
  addItem(Act::Sub, buf, (int)id);
}

// Zustände wie "when" im LCD-Projekt
bool online() { return st.apiOk; }
bool ready() { return st.apiOk && st.klippy == KlippyState::Ready; }
bool active() { return ready() && (st.print == PrintState::Printing || st.print == PrintState::Paused); }
bool idle() { return ready() && !active(); }
bool fault() { return st.apiOk && (st.klippy == KlippyState::Shutdown || st.klippy == KlippyState::Error); }
bool hostFree() { return online() && !active(); }  // Neustarts nie während eines Drucks
bool allHomed() { return axisHomed('x') && axisHomed('y') && axisHomed('z'); }

void buildMain() {
  addItem(Act::Back, LV_SYMBOL_LEFT " Zurueck");
  if (ready()) addItem(Act::EmergencyStop, LV_SYMBOL_WARNING " Not-Aus");
  if (ready() && st.print == PrintState::Printing) addItem(Act::Pause, LV_SYMBOL_PAUSE " Pause");
  if (ready() && st.print == PrintState::Paused) addItem(Act::Resume, LV_SYMBOL_PLAY " Fortsetzen");
  if (active()) addItem(Act::Cancel, LV_SYMBOL_STOP " Abbrechen");
  if (fault()) addItem(Act::FirmwareRestart, LV_SYMBOL_REFRESH " Firmware-Neustart");
  if (online() && st.camera.url[0]) addItem(Act::Camera, "Kamera " LV_SYMBOL_RIGHT);
  if (idle()) {
    addItem(Act::Files, "Drucken " LV_SYMBOL_RIGHT);
    addSub(MenuId::Home, "Homing");
    addSub(MenuId::Move, "Achsen bewegen");
  }
  if (ready()) {
    addSub(MenuId::Heat, "Heizen");
    addSub(MenuId::ZOffset, "Z-Offset");
  }
  if (idle() && st.hasBedMesh) addSub(MenuId::Mesh, "Bed Mesh");
  if (ready()) addSub(MenuId::Fans, "Luefter");
  if (active()) {
    addItem(Act::Speed, "Tempo");
    addItem(Act::Flow, "Flussrate");
  }
  if (idle() && st.tools.count > 1) addSub(MenuId::Tools, "Werkzeuge");
  if (idle()) addSub(MenuId::Filament, "Filament");
  addSub(MenuId::System, "System");
  // "Drucker wechseln" gibt es nicht mehr im Menü: langes Drücken auf der Statusanzeige
}

void buildHome() {
  if (!idle()) return;
  addItem(Act::Home, "Alle Achsen", 0);
  addItem(Act::Home, "X und Y", 1);
  addItem(Act::Home, "X", 2);
  addItem(Act::Home, "Y", 3);
  addItem(Act::Home, "Z", 4);
  if (st.hasZTilt) addItem(Act::ZTilt, st.zTiltApplied ? "Z-Tilt ausrichten (ok)" : "Z-Tilt ausrichten");
  if (st.hasQgl) addItem(Act::Qgl, st.qglApplied ? "Gantry ausrichten (ok)" : "Gantry ausrichten");
}

void buildMove() {
  if (!idle()) return;
  char buf[40];
  addItem(Act::JogX, "X bewegen");
  addItem(Act::JogY, "Y bewegen");
  addItem(Act::JogZ, "Z bewegen");
  snprintf(buf, sizeof(buf), "Schritt: %g mm", MOVE_STEPS[moveStepIdx]);
  addItem(Act::MoveStep, buf);
  addItem(Act::MotorsOff, "Motoren aus");
}

void buildHeat() {
  if (!ready()) return;
  char buf[40];
  if (idle()) {
    snprintf(buf, sizeof(buf), "PLA %d/%d C", PREHEAT_PLA_HOTEND, PREHEAT_PLA_BED);
    addItem(Act::Preheat, buf, 0);
    snprintf(buf, sizeof(buf), "PETG %d/%d C", PREHEAT_PETG_HOTEND, PREHEAT_PETG_BED);
    addItem(Act::Preheat, buf, 1);
  }
  snprintf(buf, sizeof(buf), "Hotend: %.0f C", st.hotendTarget);
  addItem(Act::HotendTemp, buf);
  snprintf(buf, sizeof(buf), "Bett: %.0f C", st.bedTarget);
  addItem(Act::BedTemp, buf);
  if (idle()) addItem(Act::Cooldown, "Abkuehlen");
}

void buildZOffset() {
  if (!ready()) return;
  char buf[40];
  snprintf(buf, sizeof(buf), "Z-Offset: %+.3f", st.zOffset);
  addItem(Act::ZOffset, buf);
  snprintf(buf, sizeof(buf), "Schritt: %g mm", Z_STEPS[zStepIdx]);
  addItem(Act::ZStep, buf);
  addItem(Act::ZReset, "Zuruecksetzen");
  if (idle()) addItem(Act::ZSave, "Speichern");
}

void buildMesh() {
  if (!idle()) return;
  char buf[40];
  if (st.meshProfile[0]) addItem(Act::MeshShow, "Anzeigen");
  addItem(Act::MeshCalibrate, "Kalibrieren");
  snprintf(buf, sizeof(buf), "Profil laden: default%s", strcmp(st.meshProfile, "default") ? "" : " *");
  addItem(Act::MeshLoad, buf);
  if (st.meshProfile[0]) {
    addItem(Act::MeshClear, "Mesh loeschen");
    addItem(Act::MeshSave, "Speichern");
  }
}

void buildFans() {
  if (!ready()) return;
  char buf[40];
  snprintf(buf, sizeof(buf), "Bauteil: %d %%", (int)lroundf(st.fanSpeed * 100));
  addItem(Act::Fan, buf, -1);
  for (int i = 0; i < st.fanCount; i++) {
    snprintf(buf, sizeof(buf), "%s: %d %%", st.fanNames[i], (int)lroundf(st.fanSpeeds[i] * 100));
    addItem(Act::Fan, buf, i);
  }
}

void buildFilament() {
  if (!idle()) return;
  char buf[40];
  addItem(Act::FilLoad, "Laden");
  addItem(Act::FilUnload, "Entladen");
  snprintf(buf, sizeof(buf), "Temperatur: %d C", filamentTemp);
  addItem(Act::FilTemp, buf);
}

void buildTools() {
  if (!idle()) return;
  char buf[40];
  for (int i = 0; i < st.tools.count; i++) {
    snprintf(buf, sizeof(buf), i == st.toolActive ? "Werkzeug T%d: am Kopf" : "Werkzeug T%d", i);
    addItem(Act::ToolSelect, buf, i);
  }
  if (st.tools.park && st.toolActive != TOOL_NONE) addItem(Act::ToolPark, "Parken");
}

void addDisplayItems() {
  char buf[40];
  addSub(MenuId::Light, "Helligkeit");
  if (ledCount) snprintf(buf, sizeof(buf), "LED-Anzahl: %d", ledCount);
  else strlcpy(buf, "LED-Anzahl: keine", sizeof(buf));
  addItem(Act::LedCount, buf);
  snprintf(buf, sizeof(buf), "Thema: %s", THEMES[themeSel].name);
  addItem(Act::ThemeSel, buf);
  snprintf(buf, sizeof(buf), "Hintergrund: %s", BG_NAMES[background]);
  addItem(Act::Background, buf);
  snprintf(buf, sizeof(buf), "Bild drehen: %d Grad", rotation);
  addItem(Act::Rotation, buf);
  if (st.wifiOk) addItem(Act::Update, "Update");
}

void buildLight() {
  char buf[40];
  snprintf(buf, sizeof(buf), "Display: %d %%", brightness);
  addItem(Act::Brightness, buf);
  if (ledCount == 0) return;
  if (ledLevel) snprintf(buf, sizeof(buf), "LEDs: %d %%", ledLevel);
  else strlcpy(buf, "LEDs: aus", sizeof(buf));
  addItem(Act::LedLight, buf);
}

void buildSystem() {
  if (online() && st.pi.known()) addItem(Act::PiInfo, "Raspberry Pi");
  if (hostFree() && st.klippy != KlippyState::Offline) {
    addItem(Act::KlipperRestart, "Klipper neu starten");
    addItem(Act::FirmwareRestart, "Firmware-Neustart");
  }
  if (hostFree()) {
    addItem(Act::HostReboot, "Drucker neu starten");
    addItem(Act::HostShutdown, "Drucker herunterfahren");
  }
  addDisplayItems();
}

// System im Startbildschirm: alles, was zum Display selbst gehört
void buildDevice() {
  addDisplayItems();
  addItem(Act::WifiSetup, "WLAN einrichten");
}

const char *menuTitle() {
  static char title[20];
  switch (menuId) {
    case MenuId::Home: return "Homing";
    case MenuId::Move: return "Achsen bewegen";
    case MenuId::Heat: return "Heizen";
    case MenuId::ZOffset: return "Z-Offset";
    case MenuId::Mesh: return "Bed Mesh";
    case MenuId::Fans: return "Luefter";
    case MenuId::Filament:
      if (st.tools.count < 2 || st.toolActive < 0) return "Filament";
      snprintf(title, sizeof(title), "Filament T%d", st.toolActive);
      return title;
    case MenuId::Tools: return st.toolActive == TOOL_NONE ? "Kopf ist leer" : "Werkzeuge";
    case MenuId::Light: return "Helligkeit";
    case MenuId::System:
    case MenuId::Device: return "System";
    default: break;
  }
  if (st.print == PrintState::Printing && ready()) return "Druck";
  if (st.print == PrintState::Paused && ready()) return "Pausiert";
  return ready() ? "Drucker" : "Menu";
}

void buildMenuItems() {
  menuCount = 0;
  if (menuId != MenuId::Main) addItem(Act::Back, LV_SYMBOL_LEFT " Zurueck");
  switch (menuId) {
    case MenuId::Main: buildMain(); break;
    case MenuId::Home: buildHome(); break;
    case MenuId::Move: buildMove(); break;
    case MenuId::Heat: buildHeat(); break;
    case MenuId::ZOffset: buildZOffset(); break;
    case MenuId::Mesh: buildMesh(); break;
    case MenuId::Fans: buildFans(); break;
    case MenuId::Filament: buildFilament(); break;
    case MenuId::Tools: buildTools(); break;
    case MenuId::System: buildSystem(); break;
    case MenuId::Light: buildLight(); break;
    case MenuId::Device: buildDevice(); break;
  }
}

bool dangerous(Act a) {
  return a == Act::EmergencyStop || a == Act::Cancel || a == Act::HostShutdown;
}

// Symbol oder Kürzel im Kreis
const char *menuIcon(const MenuItem &m) {
  static char buf[8];
  switch (m.act) {
    case Act::Back: return LV_SYMBOL_LEFT;
    case Act::EmergencyStop: return LV_SYMBOL_WARNING;
    case Act::Pause: return LV_SYMBOL_PAUSE;
    case Act::Resume: return LV_SYMBOL_PLAY;
    case Act::Cancel: return LV_SYMBOL_STOP;
    case Act::FirmwareRestart: return "FW";
    case Act::KlipperRestart: return "KL";
    case Act::HostReboot: return LV_SYMBOL_REFRESH;
    case Act::HostShutdown: return LV_SYMBOL_POWER;
    case Act::Files: return LV_SYMBOL_FILE;
    case Act::ChangePrinter: return LV_SYMBOL_SHUFFLE;
    case Act::WifiSetup: return LV_SYMBOL_WIFI;
    case Act::Brightness: return ICON_SUN;
    case Act::LedLight: return LV_SYMBOL_CHARGE;
    case Act::LedCount: return "LED";
    case Act::Background: return LV_SYMBOL_IMAGE;
    case Act::Rotation: return LV_SYMBOL_LOOP;
    case Act::ThemeSel: return LV_SYMBOL_TINT;
    case Act::Speed: return LV_SYMBOL_NEXT;
    case Act::Flow: return LV_SYMBOL_TINT;
    case Act::Sub:
      switch ((MenuId)m.arg) {
        case MenuId::Home: return LV_SYMBOL_HOME;
        case MenuId::Move: return "XYZ";
        case MenuId::Heat: return ICON_THERMO;
        case MenuId::ZOffset: return "Z";
        case MenuId::Mesh: return LV_SYMBOL_BARS;
        case MenuId::Fans: return ICON_FAN;
        case MenuId::Filament: return LV_SYMBOL_DOWNLOAD;
        case MenuId::Tools:
          if (st.toolActive < 0) return "T";
          snprintf(buf, sizeof(buf), "T%d", st.toolActive);
          return buf;
        case MenuId::System: return LV_SYMBOL_SETTINGS;
        case MenuId::Light: return ICON_SUN;
        default: return "?";
      }
    case Act::Home: {
      static const char *const h[] = {"XYZ", "XY", "X", "Y", "Z"};
      return h[constrain(m.arg, 0, 4)];
    }
    case Act::ZTilt: return "ZT";
    case Act::Qgl: return "QGL";
    case Act::JogX: return "X";
    case Act::JogY: return "Y";
    case Act::JogZ: return "Z";
    case Act::MoveStep:
    case Act::ZStep: return "mm";
    case Act::MotorsOff: return LV_SYMBOL_POWER;
    case Act::Preheat: return m.arg ? "PETG" : "PLA";
    case Act::HotendTemp: return "Hot";
    case Act::BedTemp: return "Bett";
    case Act::Cooldown: return "Aus";
    case Act::ZOffset: return "Z";
    case Act::ZReset: return "0";
    case Act::ZSave:
    case Act::MeshSave: return LV_SYMBOL_SAVE;
    case Act::MeshShow: return LV_SYMBOL_IMAGE;
    case Act::MeshCalibrate: return LV_SYMBOL_BARS;
    case Act::MeshLoad: return LV_SYMBOL_UPLOAD;
    case Act::MeshClear: return LV_SYMBOL_TRASH;
    case Act::Fan:
      if (m.arg < 0) return ICON_FAN;
      buf[0] = (char)toupper((unsigned char)st.fanNames[m.arg][0]);
      buf[1] = '\0';
      return buf;
    case Act::FilLoad: return LV_SYMBOL_DOWNLOAD;
    case Act::FilUnload: return LV_SYMBOL_UPLOAD;
    case Act::FilTemp: return ICON_THERMO;
    case Act::ToolSelect:
      snprintf(buf, sizeof(buf), "T%d", m.arg);
      return buf;
    case Act::ToolPark: return "P";
    case Act::Camera: return LV_SYMBOL_VIDEO;
    case Act::PiInfo: return "Pi";
    case Act::Update: return LV_SYMBOL_UPLOAD;
    default: return "?";
  }
}

uint32_t menuColor(const MenuItem &m) {
  if (dangerous(m.act)) return COL_ERR;
  if (m.act == Act::Back) return COL_DIM;
  if (m.act == Act::Sub || m.act == Act::Files || m.act == Act::Camera || m.act == Act::PiInfo || m.act == Act::Update) return COL_ACCENT;
  if (m.act == Act::Resume || (m.act == Act::ToolSelect && m.arg == st.toolActive)) return COL_OK;
  if (m.act == Act::Pause || m.act == Act::FirmwareRestart || m.act == Act::KlipperRestart ||
      m.act == Act::HostReboot) return COL_WARN;
  return COL_TEXT;
}

// Animation: vom gewählten Kreis in die Mitte, dabei von klein auf groß
void zoomStep(void *obj, int32_t v) {  // v = 0..256
  lv_obj_t *o = (lv_obj_t *)obj;
  lv_obj_set_style_translate_x(o, zoomFromX * (256 - v) / 256, 0);
  lv_obj_set_style_translate_y(o, zoomFromY * (256 - v) / 256, 0);
  lv_obj_set_style_transform_scale(o, 40 + (256 - 40) * v / 256, 0);
  lv_obj_set_style_opa(o, (lv_opa_t)(60 + 195 * v / 256), 0);
}

void startZoom() {
  lv_anim_delete(mCenter, zoomStep);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, mCenter);
  lv_anim_set_exec_cb(&a, zoomStep);
  lv_anim_set_values(&a, 0, 256);
  lv_anim_set_duration(&a, 260);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  zoomStep(mCenter, 0);
  lv_anim_start(&a);
}

// Kreisgröße: so groß wie möglich, ohne dass sich die Kreise berühren
int menuNodeSize(int n) {
  int fit = (int)(2 * M_PI * NODE_RADIUS_MENU / std::max(n, 1)) - 10;
  return constrain(fit, 40, 70);
}

void applyMenuSelection(bool) {
  int n = menuCount;
  int size = menuNodeSize(n);
  if (n != mLaidOut || size != mSizeShown) {
    mLaidOut = n;
    mSizeShown = size;
    for (int i = 0; i < MENU_NODES; i++) {
      setHidden(mNode[i], i >= n);
      if (i >= n) continue;
      float a = (-90.0f + 360.0f * i / n) * (float)M_PI / 180.0f;
      lv_obj_align(mNode[i], LV_ALIGN_CENTER, (int)lroundf(NODE_RADIUS_MENU * cosf(a)),
                   (int)lroundf(NODE_RADIUS_MENU * sinf(a)));
      lv_obj_set_style_text_font(mNodeLbl[i], size < 52 ? &lv_font_montserrat_16 : &lv_font_montserrat_20, 0);
    }
  }
  for (int i = 0; i < n; i++) {
    bool sel = i == menuSel;
    uint32_t c = menuColor(menu[i]);
    int sz = sel ? size + 16 : size;
    if (lv_obj_get_width(mNode[i]) != sz) lv_obj_set_size(mNode[i], sz, sz);
    bool danger = dangerous(menu[i].act);
    // Gefährliche Punkte (Not-Aus) immer rot, nie blau
    const bool block = theme->blocks && !danger;
    const uint32_t fill = BLOCK_COLORS[i % (sizeof(BLOCK_COLORS) / sizeof(BLOCK_COLORS[0]))];
    if (block) setNodeStyle(mNode[i], sel ? 4 : 2, sel ? 0xFFFFFF : fill, fill);
    else setNodeStyle(mNode[i], sel ? 4 : 2,
                 danger ? COL_ERR : sel ? (c == COL_TEXT ? COL_ACCENT : c) : COL_RING,
                 danger ? (sel ? 0xB3261E : 0x3A1412) : sel ? theme->nodeSel : theme->node);
    const uint32_t iconCol = block ? theme->onColor : sel ? COL_TEXT : c;
    const char *icon = menuIcon(menu[i]);
    const lv_image_dsc_t *img = iconImage(icon);
    bool image = img != nullptr;
    setHidden(mNodeImg[i], !image);
    setHidden(mNodeLbl[i], image);
    if (image) {
      if (lv_image_get_src(mNodeImg[i]) != img) lv_image_set_src(mNodeImg[i], img);
      const lv_color_t want = col(iconCol);
      if (!lv_color_eq(lv_obj_get_style_image_recolor(mNodeImg[i], 0), want)) {
        lv_obj_set_style_image_recolor(mNodeImg[i], want, 0);
      }
    } else {
      setText(mNodeLbl[i], icon);
      setTextColor(mNodeLbl[i], iconCol);
    }
  }

  // Mitte: Name groß, Wert darunter ("Hotend: 200 C" -> "Hotend" / "200 C")
  const MenuItem &m = menu[menuSel];
  char name[40];
  strlcpy(name, m.label, sizeof(name));
  const char *value = "";
  char *colon = strstr(name, ": ");
  if (colon) {
    *colon = '\0';
    value = colon + 2;
  }
  char *arrow = strstr(name, " " LV_SYMBOL_RIGHT);
  if (arrow) *arrow = '\0';
  setText(mName, name);
  setTextColor(mName, dangerous(m.act) ? COL_ERR : COL_TEXT);
  setText(mValue, value);
  setText(mHint, m.act == Act::Sub ? "Klick = oeffnen\nLang = zurueck" : "Klick = waehlen\nLang = zurueck");

  // Nur bei neuer Auswahl animieren, nicht bei jeder Aktualisierung der Werte
  if (menuSel != zoomSel || menuId != zoomMenu) {
    zoomSel = menuSel;
    zoomMenu = menuId;
    float a = (-90.0f + 360.0f * menuSel / n) * (float)M_PI / 180.0f;
    zoomFromX = (int)lroundf(NODE_RADIUS_MENU * cosf(a));
    zoomFromY = (int)lroundf(NODE_RADIUS_MENU * sinf(a));
    startZoom();
  }
}

// Menü neu aufbauen. Die Auswahl bleibt auf demselben Eintrag, auch wenn
// Einträge dazukommen oder wegfallen (z. B. Druck startet).
void renderMenu(bool keepSelection) {
  Act selAct = Act::Back;
  int selArg = 0;
  if (keepSelection && menuSel < menuCount) {
    selAct = menu[menuSel].act;
    selArg = menu[menuSel].arg;
  }
  buildMenuItems();

  setText(mTitle, menuTitle());

  if (keepSelection) {
    int found = -1;
    for (int i = 0; i < menuCount && found < 0; i++) {
      if (menu[i].act == selAct && menu[i].arg == selArg) found = i;
    }
    if (found >= 0) menuSel = found;
  } else {
    menuSel = 0;
  }
  menuSel = constrain(menuSel, 0, menuCount - 1);
  applyMenuSelection(false);
}

void showMenu(bool keepSelection) {
  if (!keepSelection) menuId = MenuId::Main;
  zoomSel = -1;  // beim Öffnen immer aus dem Kreis heraus zoomen
  renderMenu(keepSelection);
  loadScreen(scrMenu, View::Menu);
}

void showChooser(bool rescan);

// Aus Menüs heraus: zum Startbildschirm oder zur Statusanzeige des Druckers
// Systemmenü des Startbildschirms, auch in dessen Untermenü
bool inDeviceMenu() {
  return menuId == MenuId::Device || (menuId == MenuId::Light && lightParent == MenuId::Device);
}

void goHome() {
  if (inDeviceMenu()) showChooser(false);
  else showStatus();
}

void showDeviceMenu() {
  menuId = MenuId::Device;
  zoomSel = -1;
  renderMenu(false);
  loadScreen(scrMenu, View::Menu);
}

void enterSub(MenuId id) {
  if (id == MenuId::Light) lightParent = menuId;
  else mainSel = menuSel;
  menuId = id;
  menuSel = 0;
  renderMenu(false);
}

// Eine Ebene zurück: Helligkeit -> System -> Hauptmenü -> Statusanzeige,
// vom System des Startbildschirms direkt dorthin
void menuUp() {
  if (menuId == MenuId::Light) {
    menuId = lightParent;
    renderMenu(false);
    for (int i = 0; i < menuCount; i++) {
      if (menu[i].act == Act::Sub && menu[i].arg == (int)MenuId::Light) menuSel = i;
    }
    applyMenuSelection(false);
    return;
  }
  if (menuId == MenuId::Main || menuId == MenuId::Device) {
    goHome();
    return;
  }
  menuId = MenuId::Main;
  buildMenuItems();
  menuSel = 0;
  renderMenu(false);
  menuSel = constrain(mainSel, 0, menuCount - 1);
  applyMenuSelection(false);
}

// ---------------------------------------------------------------
// Wert einstellen
// ---------------------------------------------------------------
void buildEditScreen() {
  scrEdit = makeScreen();
  eRing = makeRing(scrEdit, 440, 22, COL_ACCENT);
  splitRing(scrEdit, 197, 222);
  eTitle = makeLabel(scrEdit, &lv_font_montserrat_26, 0, -112, 320);
  eValue = makeLabel(scrEdit, &lv_font_montserrat_48, 0, -28, 370);
  eUnit = makeLabel(scrEdit, &lv_font_montserrat_20, 0, 26, 320, COL_DIM);
  eInfo = makeLabel(scrEdit, &lv_font_montserrat_22, 0, 82, 320);
  eHint = makeLabel(scrEdit, &lv_font_montserrat_16, 0, 150, 280, COL_DIM);
}

float jogStep() { return MOVE_STEPS[moveStepIdx]; }

void renderEdit() {
  char buf[64];
  if (!editLive) {
    bool percent = editAct == Act::Fan || editAct == Act::Speed ||
                   editAct == Act::Flow || editAct == Act::Brightness || editAct == Act::LedLight;
    if (editAct == Act::MoveStep) snprintf(buf, sizeof(buf), "%g", MOVE_STEPS[editValue]);
    else if (editAct == Act::ZStep) snprintf(buf, sizeof(buf), "%g", Z_STEPS[editValue]);
    else if (editAct == Act::Background) strlcpy(buf, BG_NAMES[editValue], sizeof(buf));
    else if (editAct == Act::ThemeSel) strlcpy(buf, THEMES[editValue].name, sizeof(buf));
    else if (editAct == Act::LedLight && editValue == 0) strlcpy(buf, "aus", sizeof(buf));
    else if (editAct == Act::LedCount && editValue == 0) strlcpy(buf, "keine", sizeof(buf));
    else snprintf(buf, sizeof(buf), percent ? "%d %%" : "%d", editValue);
    setText(eValue, buf);

    int span = editMax - editMin;
    bool hot = editAct == Act::HotendTemp || editAct == Act::FilTemp;
    if (editAct == Act::ThemeSel) setRing(eRing, 1000 * (editValue + 1) / THEME_COUNT, COL_ACCENT);  // nie leer, zeigt die Farbe
    else setRing(eRing, span > 0 ? (editValue - editMin) * 1000 / span : 0,
            hot ? COL_HOT : editAct == Act::BedTemp ? COL_BED : COL_ACCENT);

    buf[0] = '\0';
    if (hot) snprintf(buf, sizeof(buf), "Ist: %.0f C", st.hotend);
    else if (editAct == Act::BedTemp) snprintf(buf, sizeof(buf), "Ist: %.0f C", st.bed);
    setText(eInfo, buf);
    return;
  }

  int total = liveSent + livePending;
  if (editAct == Act::ZOffset) {
    snprintf(buf, sizeof(buf), "%+.3f", liveBase + total * Z_STEPS[zStepIdx]);
    setText(eValue, buf);
    snprintf(buf, sizeof(buf), "Klipper: %+.3f mm", st.zOffset);
    setText(eInfo, buf);
  } else {
    snprintf(buf, sizeof(buf), jogStep() < 1 ? "%+.1f" : "%+.0f", total * jogStep());
    setText(eValue, buf);
    setText(eInfo, livePending ? "sendet ..." : "");
  }
}

void showEdit(Act a, int arg = 0) {
  if (view != View::Edit) {
    editFromStatus = view == View::Status;
    editTurned = false;
  }
  editAct = a;
  editArg = arg;
  editLive = false;
  livePending = 0;
  liveSent = 0;
  const char *title = "";
  const char *unit = "";
  char fanTitle[32];

  switch (a) {
    case Act::HotendTemp:
      title = "Hotend"; unit = "Zieltemperatur C";
      editMin = 0; editMax = st.maxHotend; editStep = 5;
      editValue = st.hotendTarget > 0 ? (int)lroundf(st.hotendTarget) : PREHEAT_PLA_HOTEND;
      break;
    case Act::BedTemp:
      title = "Bett"; unit = "Zieltemperatur C";
      editMin = 0; editMax = st.maxBed; editStep = 5;
      editValue = st.bedTarget > 0 ? (int)lroundf(st.bedTarget) : PREHEAT_PLA_BED;
      break;
    case Act::FilTemp:
      title = "Filament"; unit = "Temperatur zum Laden C";
      editMin = st.minExtrude; editMax = st.maxHotend; editStep = 5;
      editValue = filamentTemp;
      break;
    case Act::Fan:
      if (arg < 0) {
        title = "Bauteilluefter";
        editValue = (int)lroundf(st.fanSpeed * 10) * 10;
      } else {
        strlcpy(fanTitle, st.fanNames[arg], sizeof(fanTitle));
        title = fanTitle;
        editValue = (int)lroundf(st.fanSpeeds[arg] * 10) * 10;
      }
      unit = "Drehzahl";
      editMin = 0; editMax = 100; editStep = 10;
      break;
    case Act::Speed:
      title = "Tempo"; unit = "Geschwindigkeit (M220)";
      editMin = 10; editMax = 300; editStep = 5;
      editValue = (int)lroundf(st.speedFactor * 100);
      break;
    case Act::Flow:
      title = "Flussrate"; unit = "Extrusion (M221)";
      editMin = 50; editMax = 150; editStep = 1;
      editValue = (int)lroundf(st.extrudeFactor * 100);
      break;
    case Act::Brightness:
      title = "Display"; unit = "Helligkeit";
      editMin = 10; editMax = 100; editStep = 5;
      editValue = brightness;
      break;
    case Act::LedLight:
      title = "LEDs"; unit = "Helligkeit";
      editMin = 0; editMax = 100; editStep = 10;
      editValue = ledLevel;
      break;
    case Act::LedCount:
      title = "LED-Anzahl"; unit = "Letzte LED ist weiss";
      editMin = 0; editMax = LED_COUNT_MAX; editStep = 1;
      editValue = ledCount;
      previewLedCount(editValue);
      break;
    case Act::Rotation:
      title = "Bild drehen"; unit = "Grad, 90er-Schritte";
      editMin = 0; editMax = 359; editStep = 90;
      editFine = false;
      editValue = rotation;
      break;
    case Act::Background:
      title = "Hintergrund"; unit = menuId == MenuId::Device ? "Startbildschirm" : sessionName;
      editMin = 0; editMax = BG_COUNT - 1; editStep = 1; editValue = background;
      break;
    case Act::ThemeSel:
      title = "Thema"; unit = menuId == MenuId::Device ? "Startbildschirm" : sessionName;
      editMin = 0; editMax = THEME_COUNT - 1; editStep = 1; editValue = themeSel;
      break;
    case Act::MoveStep:
      title = "Schritt"; unit = "mm je Rastung";
      editMin = 0; editMax = 2; editStep = 1; editValue = moveStepIdx;
      break;
    case Act::ZStep:
      title = "Schritt"; unit = "mm je Rastung";
      editMin = 0; editMax = 4; editStep = 1; editValue = zStepIdx;
      break;
    case Act::ZOffset:
      editLive = true; title = "Z-Offset"; unit = "mm, wird sofort gesendet";
      liveBase = st.zOffset;
      break;
    case Act::JogX: editLive = true; title = "X bewegen"; unit = "mm relativ"; break;
    case Act::JogY: editLive = true; title = "Y bewegen"; unit = "mm relativ"; break;
    case Act::JogZ: editLive = true; title = "Z bewegen"; unit = "mm relativ"; break;
    default: return;
  }

  if (!editLive) editValue = constrain(editValue, editMin, editMax);
  setHidden(eRing, editLive || a == Act::Background);  // sonst verdeckt der Ring die Vorschau
  setText(eTitle, title);
  setText(eUnit, unit);
  setText(eHint, editLive ? "Drehen = bewegen\nDruecken = fertig"
                : a == Act::Rotation ? "Druecken = weiter, fein\nLang = abbrechen"
                                     : "Druecken = setzen\nLang = abbrechen");
  renderEdit();
  loadScreen(scrEdit, View::Edit);
}

void flushLive() {
  if (!editLive || livePending == 0) return;
  char g[128];
  float d = livePending * jogStep();
  switch (editAct) {
    case Act::ZOffset:
      snprintf(g, sizeof(g), "SET_GCODE_OFFSET Z_ADJUST=%.3f%s", livePending * Z_STEPS[zStepIdx],
               axisHomed('z') ? " MOVE=1" : "");
      break;
    case Act::JogX: snprintf(g, sizeof(g), "G91\nG1 X%.2f F%d\nG90", d, JOG_FEED_XY); break;
    case Act::JogY: snprintf(g, sizeof(g), "G91\nG1 Y%.2f F%d\nG90", d, JOG_FEED_XY); break;
    case Act::JogZ: snprintf(g, sizeof(g), "G91\nG1 Z%.2f F%d\nG90", d, JOG_FEED_Z); break;
    default: return;
  }
  if (mrGcode(g)) {
    liveSent += livePending;
    livePending = 0;
  }
  lastLiveSend = millis();
}

void leaveEdit() {
  if (editFromStatus) showStatus();
  else showMenu(true);
}

void sendEdit() {
  char g[96];
  bool ok = true;
  switch (editAct) {
    case Act::HotendTemp:
      snprintf(g, sizeof(g), "M104 S%d", editValue);  // gilt für das aktive Werkzeug
      ok = mrGcode(g);
      break;
    case Act::BedTemp:
      snprintf(g, sizeof(g), "SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=%d", editValue);
      ok = mrGcode(g);
      break;
    case Act::Fan:
      if (editArg >= 0) snprintf(g, sizeof(g), "SET_FAN_SPEED FAN=%s SPEED=%.1f", st.fanNames[editArg], editValue / 100.0f);
      else if (editValue == 0) strlcpy(g, "M107", sizeof(g));
      else snprintf(g, sizeof(g), "M106 S%d", (editValue * 255 + 50) / 100);
      ok = mrGcode(g);
      break;
    case Act::Speed:
      snprintf(g, sizeof(g), "M220 S%d", editValue);
      ok = mrGcode(g);
      break;
    case Act::Flow:
      snprintf(g, sizeof(g), "M221 S%d", editValue);
      ok = mrGcode(g);
      break;
    case Act::Brightness:
      brightness = editValue;
      prefs.putInt("bright", brightness);
      toast("Helligkeit gespeichert", COL_OK, 1500);
      return;
    case Act::LedLight:
      ledLevel = editValue;
      prefs.putInt("leds", ledLevel);
      toast("Helligkeit gespeichert", COL_OK, 1500);
      return;
    case Act::LedCount:
      ledCount = editValue;
      prefs.putInt("ledn", ledCount);
      applyLedCount();
      toast("LED-Anzahl gespeichert", COL_OK, 1500);
      return;
    case Act::Rotation:
      rotation = editValue;
      prefs.putInt("rot", rotation);
      toast("Drehung gespeichert", COL_OK, 1500);
      return;
    case Act::Background:
      background = editValue;
      backgroundKey(themeSel, g, sizeof(g));
      prefs.putInt(g, background);
      rememberBackground();
      toast("Hintergrund gespeichert", COL_OK, 1500);
      return;
    case Act::ThemeSel:
      themeSel = editValue;
      snprintf(g, sizeof(g), "th%s", lookId);
      prefs.putInt(g, themeSel);
      rememberBackground();
      toast("Thema gespeichert", COL_OK, 1500);
      return;
    case Act::FilTemp: filamentTemp = editValue; return;
    case Act::MoveStep: moveStepIdx = editValue; return;
    case Act::ZStep: zStepIdx = editValue; return;
    default:
      return;
  }
  if (ok) toast("Gesendet", COL_OK, 1200);
  else queueFullToast();
}

// ---------------------------------------------------------------
// Rückfrage
// ---------------------------------------------------------------
void buildConfirmScreen() {
  scrConfirm = makeScreen();
  cTitle = makeLabel(scrConfirm, &lv_font_montserrat_30, 0, -120, 320);
  cText = makeLabel(scrConfirm, &lv_font_montserrat_20, 0, -45, 340, COL_DIM);
  cNo = makeLabel(scrConfirm, &lv_font_montserrat_30, -85, 70, 140);
  cYes = makeLabel(scrConfirm, &lv_font_montserrat_30, 85, 70, 140);
  for (lv_obj_t *b : {cNo, cYes}) {
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, std::min(theme->radius, 18), 0);
    lv_obj_set_style_pad_ver(b, 14, 0);
  }
  lv_label_set_text(cNo, "Nein");
  lv_label_set_text(cYes, "Ja");
  cHint = makeLabel(scrConfirm, &lv_font_montserrat_16, 0, 160, 260, COL_DIM);
  lv_label_set_text(cHint, "Drehen = waehlen\nDruecken = bestaetigen");
}

void renderConfirm() {
  // Gefährliche Rückfragen (Not-Aus, Abbrechen, Herunterfahren) ganz in Rot
  bool danger = dangerous(confirmAct);
  uint32_t noCol = danger ? 0x7A1E19 : COL_ACCENT;
  lv_obj_set_style_bg_color(cNo, col(confirmYes ? COL_RING : noCol), 0);
  lv_obj_set_style_bg_color(cYes, col(confirmYes ? (danger ? COL_ERR : COL_OK) : COL_RING), 0);
  setTextColor(cTitle, danger ? COL_ERR : COL_TEXT);
  setTextColor(cNo, danger ? 0xFFFFFF : confirmYes ? COL_TEXT : theme->onColor);
  setTextColor(cYes, danger ? 0xFFFFFF : confirmYes ? theme->onColor : COL_TEXT);
}

void askConfirm(Act a, const char *title, const char *text, const char *arg = "", int num = 0) {
  confirmReturn = view;
  confirmAct = a;
  confirmNum = num;
  confirmYes = false;  // sicherer Standard
  confirmAt = millis();
  strlcpy(confirmArg, arg, sizeof(confirmArg));
  lv_label_set_text(cTitle, title);
  lv_label_set_text(cText, text);
  renderConfirm();
  loadScreen(scrConfirm, View::Confirm);
}

void showFiles(bool refetch);

void leaveConfirm() {
  if (confirmReturn == View::Files) showFiles(false);
  else if (confirmReturn == View::Menu) showMenu(true);
  else showStatus();
}

bool buildScript(Act a, char *g, size_t len);

void runConfirmed() {
  bool ok = true;
  bool toMenu = confirmReturn == View::Menu;
  char g[160];
  switch (confirmAct) {
    case Act::Cancel:
      ok = mrCancel();
      if (ok) toast("Druck wird abgebrochen", COL_WARN);
      toMenu = false;
      break;
    case Act::EmergencyStop:
      ok = mrEmergencyStop();
      if (ok) toast("NOT-AUS ausgeloest", COL_ERR, 4000);
      toMenu = false;
      break;
    case Act::FirmwareRestart:
      ok = mrFirmwareRestart();
      if (ok) toast("Firmware startet neu", COL_WARN);
      toMenu = false;
      break;
    case Act::KlipperRestart:
      ok = mrPost("/printer/restart", "Klipper-Neustart");
      if (ok) toast("Klipper startet neu", COL_WARN);
      toMenu = false;
      break;
    case Act::HostReboot:
      ok = mrPost("/machine/reboot", "Pi-Neustart");
      if (ok) toast("Drucker startet neu", COL_WARN);
      toMenu = false;
      break;
    case Act::HostShutdown:
      ok = mrPost("/machine/shutdown", "Herunterfahren");
      if (ok) toast("Drucker faehrt herunter", COL_WARN);
      toMenu = false;
      break;
    case Act::StartPrint:
      ok = mrStartPrint(confirmArg);
      if (ok) toast("Druck startet", COL_OK);
      toMenu = false;
      break;
    case Act::WifiSetup:
      ok = mrWifiSetup();  // der Einrichtungsbildschirm erscheint von selbst
      toMenu = false;
      break;
    case Act::ToolSelect:
    case Act::ToolPark:
      toMenu = false;  // die Statusanzeige zeigt den Fortschritt
      if (toolBusy || !idle()) {  // inzwischen etwas anderes gestartet
        toast("Gerade nicht moeglich", COL_WARN);
        break;
      }
      buildScript(confirmAct, g, sizeof(g));
      ok = mrGcode(g);
      if (ok && st.toolActive != TOOL_UNKNOWN) {
        toolBusy = true;
        toolWanted = confirmAct == Act::ToolPark ? TOOL_NONE : confirmNum;
        toolSince = millis();
      } else if (ok) {
        toast("Gesendet", COL_OK, 1500);
      }
      break;
    default:
      // G-Code mit Rückfrage (Mesh, Z-Offset speichern)
      if (buildScript(confirmAct, g, sizeof(g))) {
        ok = mrGcode(g);
        if (ok) toast("Gesendet", COL_OK, 1500);
      }
      break;
  }
  if (!ok) queueFullToast();
  if (toMenu) showMenu(true);
  else goHome();
}

// ---------------------------------------------------------------
// Dateiauswahl
// ---------------------------------------------------------------
void buildFilesScreen() {
  scrFiles = makeScreen();
  fRing = makeRing(scrFiles, 464, 8, COL_ACCENT);
  fTitle = makeLabel(scrFiles, &lv_font_montserrat_16, 0, -199, 160, COL_DIM);
  // Bild der gewählten Datei, solange es fehlt ein Dateisymbol
  fIcon = makeLabel(scrFiles, &lv_font_montserrat_48, 0, FILE_IMG_Y, 100, COL_RING);
  fImg = lv_image_create(scrFiles);
  lv_obj_align(fImg, LV_ALIGN_CENTER, 0, FILE_IMG_Y);
  setHidden(fImg, true);

  // Der gewählte Name steht ganz da, die Nachbarn nur einzeilig
  fName = makeLabel(scrFiles, &lv_font_montserrat_22, 0, FILE_NAME_Y, 390);
  lv_obj_set_style_text_color(fName, col(theme->onColor), 0);
  lv_obj_set_style_bg_color(fName, col(COL_ACCENT), 0);
  lv_obj_set_style_bg_opa(fName, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(fName, std::min(theme->radius, 18), 0);
  lv_obj_set_style_pad_ver(fName, 7, 0);
  lv_obj_set_style_pad_hor(fName, 10, 0);
  for (lv_obj_t **l : {&fPrev, &fNext, &fNext2}) {
    *l = makeLabel(scrFiles, &lv_font_montserrat_18, 0, 0, 340, COL_DIM);
    lv_label_set_long_mode(*l, LV_LABEL_LONG_DOT);
    lv_obj_set_height(*l, 22);
  }
  fHint = makeLabel(scrFiles, &lv_font_montserrat_16, 0, 182, 240, COL_DIM);
  lv_label_set_text(fHint, "Lang druecken = zurueck");
}

int fileItemCount() { return filesWaiting ? 1 : files.count + 1; }  // + "Zurueck"

const char *fileItem(int i) {
  if (filesWaiting || i < 0 || i > files.count) return "";
  return i == files.count ? LV_SYMBOL_LEFT " Zurueck" : baseName(files.paths[i]);
}

void applyFileSelection() {
  const int n = fileItemCount();
  setRing(fRing, n > 1 ? fileSel * 1000 / (n - 1) : 1000, COL_ACCENT);

  const char *name = filesWaiting ? "..." : fileItem(fileSel);
  // Lange Namen in kleinerer Schrift, damit sie ganz in das Feld passen
  const lv_font_t *font = nullptr;
  for (const lv_font_t *f : {&lv_font_montserrat_22, &lv_font_montserrat_18, &lv_font_montserrat_14}) {
    lv_point_t size;
    lv_text_get_size(&size, name, f, 0, 0, 370, LV_TEXT_FLAG_NONE);
    font = f;
    if (size.y <= 3 * lv_font_get_line_height(&lv_font_montserrat_22)) break;
  }
  lv_obj_set_style_text_font(fName, font, 0);
  setText(fName, name);
  setText(fPrev, fileItem(fileSel - 1));
  setText(fNext, fileItem(fileSel + 1));
  setText(fNext2, fileItem(fileSel + 2));
  lv_obj_update_layout(fName);
  const int half = lv_obj_get_height(fName) / 2;
  lv_obj_set_y(fPrev, FILE_NAME_Y - half - 15);
  lv_obj_set_y(fNext, FILE_NAME_Y + half + 17);
  lv_obj_set_y(fNext2, FILE_NAME_Y + half + 45);

  char title[40];
  if (filesWaiting) strlcpy(title, "Lade Dateien ...", sizeof(title));
  else if (!files.ok) strlcpy(title, "Fehler beim Laden", sizeof(title));
  else if (files.count == 0) strlcpy(title, "Keine Dateien", sizeof(title));
  else if (fileSel < files.count) snprintf(title, sizeof(title), "%d / %d", fileSel + 1, files.count);
  else title[0] = '\0';
  setText(fTitle, title);

  setHidden(fImg, true);
  setText(fIcon, filesWaiting || fileSel < files.count ? LV_SYMBOL_FILE : "");
  fileThumbAt = millis();
  fileThumbStep = !filesWaiting && fileSel < files.count ? ThumbStep::Wanted : ThumbStep::Done;
}

// Lädt das Bild erst, wenn die Auswahl kurz stehen bleibt. Beim schnellen
// Drehen würde sonst jede Datei einzeln abgefragt.
void fileThumbLoop() {
  if (view != View::Files || fileThumbStep == ThumbStep::Done || fileSel >= files.count) return;
  const uint32_t now = millis();
  const char *path = files.paths[fileSel];
  if (fileThumbStep == ThumbStep::Wanted) {
    if (now - fileThumbAt < 250) return;
    fileThumbAt = now;
    if (mrRequestFileThumb(path, false)) fileThumbStep = ThumbStep::Asked;
    return;
  }
  if (now - fileThumbAt < 50) return;
  fileThumbAt = now;
  int w, h;
  uint8_t *px = nullptr;
  const FileThumb state = moonrakerFileThumb(path, false, px, w, h);
  if (state == FileThumb::Loading) return;
  fileThumbStep = ThumbStep::Done;
  if (state == FileThumb::None) return;
  heap_caps_free(filePx);
  filePx = px;
  showThumb(fImg, fileImg, filePx, w, h);
  setText(fIcon, "");
  setHidden(fImg, false);
}

void renderFiles() {
  fileSel = filesWaiting ? 0 : constrain(fileSel, 0, fileItemCount() - 1);
  applyFileSelection();
}

void showFiles(bool refetch) {
  if (refetch) {
    moonrakerFiles(files);
    filesSeqAtRequest = files.seq;
    if (!mrRequestFiles()) {
      queueFullToast();
      return;
    }
    filesWaiting = true;
    fileSel = 0;
  }
  renderFiles();
  loadScreen(scrFiles, View::Files);
}

// ---------------------------------------------------------------
// Druckerauswahl: die Drucker im Kreis angeordnet, Details in der Mitte
// ---------------------------------------------------------------
constexpr int MAX_NODES = MAX_FOUND + 1;  // + "WLAN einrichten"
constexpr int NODE_RADIUS = 178;          // Abstand der Kreise von der Mitte
constexpr int NODE_SIZE = 70;
constexpr int NODE_SIZE_SEL = 88;
constexpr uint32_t CHOOSER_DARK_MS = 30000;  // ohne Bedienung dunkel (wie im LCD-Projekt)
constexpr uint32_t RECONNECT_MS = 15000;     // Verbindung weg: so lange warten, dann Auswahl

lv_obj_t *kScan, *kTitle, *kName, *kState, *kTemps, *kHost, *kHint;
lv_obj_t *kNode[MAX_NODES], *kNodeArc[MAX_NODES], *kNodeLbl[MAX_NODES];
int kLaidOut = -1;  // Anzahl Kreise der letzten Anordnung

void wakeDisplay() {
  if (!chooserDimmed) return;
  chooserDimmed = false;
  boardSetBrightness(brightness);
  boardSetLeds(theme->accent, ledLevel);
}

const char *foundStateText(const FoundPrinter &p, char *buf, size_t len) {
  switch (p.state) {
    case FoundState::Printing: snprintf(buf, len, "druckt %u%%", p.progress); break;
    case FoundState::Paused: snprintf(buf, len, "pausiert %u%%", p.progress); break;
    case FoundState::Complete: strlcpy(buf, "fertig", len); break;
    case FoundState::Starting: strlcpy(buf, "Klipper startet", len); break;
    case FoundState::KlipperError: strlcpy(buf, "Fehler", len); break;
    case FoundState::KlipperOff: strlcpy(buf, "Klipper aus", len); break;
    case FoundState::Locked: strlcpy(buf, "gesperrt", len); break;
    case FoundState::Busy: strlcpy(buf, "arbeitet", len); break;
    case FoundState::Heating: strlcpy(buf, "heizt auf", len); break;
    default: strlcpy(buf, "bereit", len); break;
  }
  return buf;
}

uint32_t foundStateColor(FoundState s) {
  switch (s) {
    case FoundState::Busy:
    case FoundState::Printing: return COL_ACCENT;
    case FoundState::Heating: return COL_HOT;
    case FoundState::Paused:
    case FoundState::Starting: return COL_WARN;
    case FoundState::KlipperError: return COL_ERR;
    case FoundState::KlipperOff:
    case FoundState::Locked: return COL_DIM;
    default: return COL_OK;
  }
}

// Kürzel im Kreis: "blv-cube" -> "BC", "hypercube" -> "HY", IP -> letzte Zahl
void initials(const char *name, char *out, size_t len) {
  if (isdigit((unsigned char)name[0]) && strchr(name, '.')) {
    strlcpy(out, strrchr(name, '.') + 1, len);
    return;
  }
  char a = name[0] ? name[0] : '?';
  char b = name[0] ? name[1] : '\0';
  for (const char *q = name + 1; *q; q++) {
    if ((*q == '-' || *q == '_' || *q == ' ') && q[1]) {
      b = q[1];
      break;
    }
  }
  out[0] = (char)toupper((unsigned char)a);
  out[1] = b ? (char)toupper((unsigned char)b) : '\0';
  out[2] = '\0';
}

void buildChooserScreen() {
  scrChooser = makeScreen();
  kScan = makeRing(scrChooser, 476, 4, COL_ACCENT);  // Fortschritt des Netzscans

  for (int i = 0; i < MAX_NODES; i++) {
    lv_obj_t *n = lv_obj_create(scrChooser);
    lv_obj_remove_flag(n, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(n, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(n, NODE_SIZE, NODE_SIZE);
    lv_obj_set_style_radius(n, theme->radius >= 100 ? LV_RADIUS_CIRCLE : theme->radius, 0);
    lv_obj_set_style_bg_color(n, col(theme->node), 0);
    lv_obj_set_style_bg_opa(n, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(n, 2, 0);
    lv_obj_set_style_pad_all(n, 0, 0);
    kNodeArc[i] = makeRing(n, NODE_SIZE - 12, 5, COL_ACCENT);  // Druckfortschritt
    lv_obj_set_style_arc_opa(kNodeArc[i], LV_OPA_TRANSP, LV_PART_MAIN);
    kNodeLbl[i] = lv_label_create(n);
    lv_obj_set_style_text_font(kNodeLbl[i], &lv_font_montserrat_20, 0);
    lv_obj_center(kNodeLbl[i]);
    setHidden(n, true);
    kNode[i] = n;
  }

  kTitle = makeLabel(scrChooser, &lv_font_montserrat_16, 0, -94, 200, COL_DIM);
  kName = makeLabel(scrChooser, &lv_font_montserrat_28, 0, -56, 220);
  lv_label_set_long_mode(kName, LV_LABEL_LONG_SCROLL_CIRCULAR);
  kState = makeLabel(scrChooser, &lv_font_montserrat_24, 0, -16, 230);
  kTemps = makeLabel(scrChooser, &lv_font_montserrat_18, 0, 20, 230, COL_DIM);
  kHost = makeLabel(scrChooser, &lv_font_montserrat_16, 0, 48, 210, COL_DIM);
  kHint = makeLabel(scrChooser, &lv_font_montserrat_14, 0, 86, 190, COL_DIM);
}

int chooserCount() { return disc.count + 1; }

// Kreise gleichmäßig verteilen, der erste oben
void layoutNodes(int n) {
  if (n == kLaidOut) return;
  kLaidOut = n;
  for (int i = 0; i < MAX_NODES; i++) {
    setHidden(kNode[i], i >= n);
    if (i >= n) continue;
    float a = (-90.0f + 360.0f * i / n) * (float)M_PI / 180.0f;
    lv_obj_align(kNode[i], LV_ALIGN_CENTER, (int)lroundf(NODE_RADIUS * cosf(a)),
                 (int)lroundf(NODE_RADIUS * sinf(a)));
  }
}

void styleNode(int i, bool selected, uint32_t color, const char *text, int progress) {
  lv_obj_t *n = kNode[i];
  int size = selected ? NODE_SIZE_SEL : NODE_SIZE;
  if (lv_obj_get_width(n) != size) lv_obj_set_size(n, size, size);
  if (theme->blocks) setNodeStyle(n, selected ? 4 : 2, selected ? 0xFFFFFF : color, color);
  else setNodeStyle(n, selected ? 4 : 2, selected ? color : COL_RING, selected ? theme->nodeSel : theme->node);
  setText(kNodeLbl[i], text);
  setTextColor(kNodeLbl[i], theme->blocks ? theme->onColor : selected ? COL_TEXT : color);
  setHidden(kNodeArc[i], progress < 0);
  if (progress >= 0) setRing(kNodeArc[i], progress * 10, theme->blocks ? theme->onColor : color);
}

void renderChooser(bool force) {
  moonrakerDiscovery(disc);
  if (!force && disc.seq == discSeqShown && chooserWifiShown == st.wifiOk) return;
  discSeqShown = disc.seq;
  chooserWifiShown = st.wifiOk;

  int n = chooserCount();
  // Auswahl am Host festhalten, damit sie nicht springt, wenn Drucker dazukommen
  int sel = -1;
  if (!strcmp(chooserKey, "#system")) sel = n - 1;
  for (int i = 0; i < disc.count && sel < 0; i++) {
    if (!strcmp(disc.items[i].host, chooserKey)) sel = i;
  }
  if (sel < 0) sel = constrain(chooserSel, 0, n - 1);
  chooserSel = sel;

  layoutNodes(n);
  char buf[48];
  for (int i = 0; i < disc.count; i++) {
    const FoundPrinter &p = disc.items[i];
    initials(p.name, buf, sizeof(buf));
    bool job = p.state == FoundState::Printing || p.state == FoundState::Paused;
    styleNode(i, i == sel, foundStateColor(p.state), buf, job ? p.progress : -1);
  }
  styleNode(n - 1, sel == n - 1, COL_ACCENT, LV_SYMBOL_SETTINGS, -1);

  setHidden(kScan, !disc.scanning);
  if (disc.scanning) setRing(kScan, disc.scanProgress * 10, COL_ACCENT);

  if (!st.wifiOk) setText(kTitle, "WLAN getrennt");
  else if (disc.scanning) setText(kTitle, "Suche Drucker ...");
  else setText(kTitle, disc.count ? "Drucker waehlen" : "Kein Drucker gefunden");

  if (sel == n - 1) {
    setText(kName, "System");
    setText(kState, "");
    setText(kTemps, "Thema, WLAN");
    snprintf(buf, sizeof(buf), "Netz: %s", st.ssid[0] ? st.ssid : "-");
    setText(kHost, buf);
    setText(kHint, "Klick = oeffnen\nLang = neu suchen");
    return;
  }

  const FoundPrinter &p = disc.items[sel];
  static char prepared[sizeof(p.host)] = "";
  if (force || strcmp(prepared, p.host)) {
    strlcpy(prepared, p.host, sizeof(prepared));
    preparePrinterLook(p.host, p.port);
  }
  setText(kName, p.name);
  setText(kState, opening ? "Verbinde ..." : foundStateText(p, buf, sizeof(buf)));
  setTextColor(kState, opening ? COL_ACCENT : foundStateColor(p.state));
  if (p.hotend >= 0 && p.bed >= 0) snprintf(buf, sizeof(buf), "Hotend %d  Bett %d C", p.hotend, p.bed);
  else buf[0] = '\0';
  setText(kTemps, buf);
  snprintf(buf, sizeof(buf), "%s:%u", p.host, p.port);
  setText(kHost, buf);
  setText(kHint, p.state == FoundState::Locked ? "Freigabe fehlt:\ntrusted_clients"
                                               : "Klick = verbinden\nLang = neu suchen");
}

void showChooser(bool rescan) {
  sessionActive = false;
  opening = false;
  loadStartLook();
  lostSince = 0;
  if (!mrChooser(rescan)) queueFullToast();
  // zuletzt gewählten Drucker vorwählen, nach dem Systemmenü wieder System
  if (inDeviceMenu()) strlcpy(chooserKey, "#system", sizeof(chooserKey));
  else if (st.host[0]) strlcpy(chooserKey, st.host, sizeof(chooserKey));
  menuId = MenuId::Main;
  wakeDisplay();
  lastInputAt = millis();
  renderChooser(true);
  loadScreen(scrChooser, View::Chooser);
}

void chooserRotate(int detents) {
  if (opening) return;
  int n = chooserCount();
  chooserSel = wrapSel(chooserSel + detents, n);
  if (chooserSel == n - 1) strlcpy(chooserKey, "#system", sizeof(chooserKey));
  else strlcpy(chooserKey, disc.items[chooserSel].host, sizeof(chooserKey));
  renderChooser(true);
}

void chooserPress() {
  if (opening) return;
  if (chooserSel >= disc.count) {
    showDeviceMenu();
    return;
  }
  const FoundPrinter &p = disc.items[chooserSel];
  if (p.state == FoundState::Locked) {
    toast("Kein Zugriff: Display in\ntrusted_clients eintragen", COL_ERR, 4000);
    return;
  }
  if (!mrSelectPrinter(p.host, p.port)) {
    queueFullToast();
    return;
  }
  strlcpy(sessionName, p.name, sizeof(sessionName));
  strlcpy(openHost, p.host, sizeof(openHost));
  openPort = p.port;
  openAt = millis();
  opening = true;
  renderChooser(true);
}

// Wartet auf die Daten des gewählten Druckers und wechselt dann zur Statusanzeige
void openingStep() {
  if (!opening) return;
  if (view != View::Chooser) {   // z. B. WLAN-Einrichtung
    opening = false;
    return;
  }
  const bool loaded = st.apiOk && st.complete && !strcmp(st.host, openHost) && st.port == openPort;
  if (!loaded && millis() - openAt < OPEN_MAX_MS) return;
  opening = false;
  sessionActive = true;
  loadPrinterLook(openHost, openPort);
  lostSince = openAt;  // gilt als "noch nicht verbunden", bis Moonraker antwortet
  lastInputAt = millis();
  showStatus();
}

// ---------------------------------------------------------------
// WLAN-Einrichtung
// ---------------------------------------------------------------
void buildSetupScreen() {
  scrSetup = makeScreen();
  makeRing(scrSetup, 464, 8, COL_WARN);
  wTitle = makeLabel(scrSetup, &lv_font_montserrat_26, 0, -178, 260);
  lv_label_set_text(wTitle, LV_SYMBOL_WIFI " WLAN einrichten");
#if LV_USE_QRCODE
  // QR-Code mit der Handykamera scannen = mit dem Einrichtungs-WLAN verbinden
  wQr = lv_qrcode_create(scrSetup);
  lv_qrcode_set_size(wQr, 150);
  lv_qrcode_set_dark_color(wQr, col(0x000000));
  lv_qrcode_set_light_color(wQr, col(0xFFFFFF));
  lv_obj_set_style_border_color(wQr, col(0xFFFFFF), 0);
  lv_obj_set_style_border_width(wQr, 8, 0);
  lv_obj_align(wQr, LV_ALIGN_CENTER, 0, -62);
  wName = makeLabel(scrSetup, &lv_font_montserrat_24, 0, 42, 340);
  wInfo = makeLabel(scrSetup, &lv_font_montserrat_16, 0, 100, 330, COL_DIM);
#else
  wQr = nullptr;
  wName = makeLabel(scrSetup, &lv_font_montserrat_28, 0, -50, 340);
  wInfo = makeLabel(scrSetup, &lv_font_montserrat_18, 0, 40, 330, COL_DIM);
#endif
  wHint = makeLabel(scrSetup, &lv_font_montserrat_16, 0, 170, 260, COL_DIM);
}

void renderSetup() {
  if (strcmp(lv_label_get_text(wName), st.apName) == 0) return;
  setText(wName, st.apName);
#if LV_USE_QRCODE
  char qr[64];
  snprintf(qr, sizeof(qr), "WIFI:T:nopass;S:%s;;", st.apName);
  lv_qrcode_update(wQr, qr, strlen(qr));
  setText(wInfo, "Code scannen oder mit diesem\nWLAN verbinden. Sonst im\nBrowser 192.168.4.1 oeffnen.");
#else
  setText(wInfo, "Mit diesem WLAN verbinden.\nDie Einrichtungsseite oeffnet\nsich, sonst im Browser\n192.168.4.1 aufrufen.");
#endif
  setText(wHint, st.ssid[0] ? "Lang druecken = abbrechen" : "");
}

void showSetup() {
  wakeDisplay();
  renderSetup();
  loadScreen(scrSetup, View::Setup);
}

// ---------------------------------------------------------------
// Update über das WLAN
// ---------------------------------------------------------------
lv_obj_t *uRing, *uTitle, *uText, *uBig, *uInfo, *uHint;
bool updateOn = false, updateDark = false;
void buildUpdateScreen() {
  scrUpdate = makeScreen();
  uRing = makeRing(scrUpdate, 464, 8, COL_ACCENT);
  uTitle = makeLabel(scrUpdate, &lv_font_montserrat_26, 0, -160, 280);
  uText = makeLabel(scrUpdate, &lv_font_montserrat_22, 0, -84, 380);
  uBig = makeLabel(scrUpdate, &lv_font_montserrat_48, 0, 6, 340);
  uInfo = makeLabel(scrUpdate, &lv_font_montserrat_18, 0, 80, 350, COL_DIM);
  uHint = makeLabel(scrUpdate, &lv_font_montserrat_16, 0, 164, 240, COL_DIM);
}

void renderUpdate() {
  const UpdateState u = updateState();
  const bool busy = u.step == UpdateStep::Receiving || u.step == UpdateStep::Saving || u.step == UpdateStep::Done;
  char b[64];
  setText(uTitle, busy ? "Update" : LV_SYMBOL_UPLOAD " Update");
  setRing(uRing, busy ? u.percent * 10 : 0, u.step == UpdateStep::Done ? COL_OK : COL_ACCENT);
  if (u.step == UpdateStep::Done) {
    setText(uText, "Fertig");
    setText(uBig, LV_SYMBOL_OK);
    setText(uInfo, "Startet neu ...");
  } else if (busy) {
    setText(uText, "Wird uebertragen");
    snprintf(b, sizeof(b), "%d %%", u.percent);
    setText(uBig, b);
    setText(uInfo, "Nicht ausschalten! Zum Speichern\nwird das Bild kurz dunkel.");
  } else if (u.step == UpdateStep::Blocked) {
    setText(uText, "Gesperrt");
    setText(uBig, LV_SYMBOL_CLOSE);
    setText(uInfo, "Zu viele falsche Codes.\nFuer einen neuen Code\nnoch einmal oeffnen.");
  } else if (!st.wifiOk) {
    setText(uText, "WLAN getrennt");
    setText(uBig, "...");
    setText(uInfo, "");
  } else {
    snprintf(b, sizeof(b), "Im Browser oeffnen:\nhttp://%s", st.ip);
    setText(uText, b);
    setText(uBig, u.code);
    setText(uInfo, u.error[0] ? u.error : "Code dort eingeben");
  }
  setTextColor(uInfo, !busy && u.error[0] ? COL_ERR : COL_DIM);
  setText(uHint, busy ? "" : "Druecken = zurueck");
}

void showUpdate() {
  updateOpen();
  updateOn = true;
  renderUpdate();
  loadScreen(scrUpdate, View::Update);
}

// Bricht eine laufende Übertragung nicht ab: Die soll ein Stoß an den Knopf nicht stören
void leaveUpdate() {
  const UpdateStep s = updateState().step;
  if (s == UpdateStep::Receiving || s == UpdateStep::Saving || s == UpdateStep::Done) toast("Update laeuft", COL_WARN, 1500);
  else showMenu(true);
}

// Egal auf welchem Weg die Ansicht verschwindet, der Webserver geht mit aus
void updateLoop() {
  if (!updateOn) return;
  if (view != View::Update) {
    updateOn = false;
    updateClose();
    if (updateDark) boardSetBrightness(brightness);
    updateDark = false;
    return;
  }
  renderUpdate();
  const UpdateStep s = updateState().step;
  if (s == UpdateStep::Receiving || s == UpdateStep::Saving) lastInputAt = millis();
  if (updateDark != (s == UpdateStep::Saving)) {
    updateDark = !updateDark;
    boardSetBrightness(updateDark ? 0 : brightness);
  }
}

// ---------------------------------------------------------------
// Menüaktionen
// ---------------------------------------------------------------
// ---------------------------------------------------------------
// Bed Mesh als Farbkarte
// ---------------------------------------------------------------
constexpr int MESH_PX = 290;        // die Ecken bleiben damit im runden Display
BedMesh mesh;
bool meshWaiting = false;
uint32_t meshSeqAtRequest = 0;
uint16_t *meshPx = nullptr;         // im PSRAM, beim ersten Anzeigen angelegt
lv_image_dsc_t meshImg = {};
lv_obj_t *bTitle, *bImg, *bInfo, *bLow, *bHigh, *bSpan;

void buildMeshScreen() {
  scrMesh = makeScreen();
  bImg = lv_image_create(scrMesh);
  lv_obj_center(bImg);
  bTitle = makeLabel(scrMesh, &lv_font_montserrat_20, 0, -196, 220);
  lv_label_set_long_mode(bTitle, LV_LABEL_LONG_DOT);
  lv_obj_set_height(bTitle, 24);
  bInfo = makeLabel(scrMesh, &lv_font_montserrat_22, 0, 0, 320, COL_DIM);
  // die Farben der Werte sind zugleich die Legende der Karte
  bLow = makeLabel(scrMesh, &lv_font_montserrat_18, -66, 164, 120, 0x4D8DFF);
  bHigh = makeLabel(scrMesh, &lv_font_montserrat_18, 66, 164, 120, COL_ERR);
  bSpan = makeLabel(scrMesh, &lv_font_montserrat_18, 0, 192, 200);
}

void renderMesh() {
  bool show = !meshWaiting && mesh.ok;
  if (show && !meshPx) {
    meshPx = (uint16_t *)heap_caps_malloc(MESH_PX * MESH_PX * 2, MALLOC_CAP_SPIRAM);
  }
  if (!meshPx) show = false;
  for (lv_obj_t *o : {bImg, bLow, bHigh, bSpan}) setHidden(o, !show);
  setHidden(bInfo, show);
  if (!show) {
    setText(bTitle, "Bed Mesh");
    setText(bInfo, meshWaiting ? "Lade Mesh ..." : mesh.ok ? "Zu wenig Speicher" : "Kein Mesh aktiv");
    return;
  }

  int w, h;
  meshImageSize(mesh, MESH_PX, w, h);
  meshDraw(mesh, meshPx, w, h);
  meshImg.header.magic = LV_IMAGE_HEADER_MAGIC;
  meshImg.header.cf = LV_COLOR_FORMAT_RGB565;
  meshImg.header.w = w;
  meshImg.header.h = h;
  meshImg.header.stride = w * 2;
  meshImg.data_size = w * h * 2;
  meshImg.data = (const uint8_t *)meshPx;
  lv_image_set_src(bImg, &meshImg);
  lv_obj_center(bImg);
  lv_obj_invalidate(bImg);

  char buf[48];
  setText(bTitle, mesh.profile[0] ? mesh.profile : "Bed Mesh");
  snprintf(buf, sizeof(buf), "%+.3f", mesh.lo);
  setText(bLow, buf);
  snprintf(buf, sizeof(buf), "%+.3f", mesh.hi);
  setText(bHigh, buf);
  snprintf(buf, sizeof(buf), "Spanne %.3f mm", mesh.hi - mesh.lo);
  setText(bSpan, buf);
}

void showMesh() {
  moonrakerMesh(mesh);
  meshSeqAtRequest = mesh.seq;
  if (!mrRequestMesh()) {
    queueFullToast();
    return;
  }
  meshWaiting = true;
  renderMesh();
  loadScreen(scrMesh, View::Mesh);
}

// ---------------------------------------------------------------
// Raspberry Pi: Temperatur, Auslastung, Speicher und Spannung
// ---------------------------------------------------------------
lv_obj_t *pTempArc, *pLoadArc, *pName, *pTemp, *pLoad, *pMemory, *pVolt;

void buildPiScreen() {
  scrPi = makeScreen();
  pTempArc = makeGauge(scrPi, 115, false, COL_OK);
  pLoadArc = makeGauge(scrPi, 295, true, COL_ACCENT);
  lv_obj_t *title = makeLabel(scrPi, &lv_font_montserrat_28, 0, -130, 280);
  lv_label_set_text(title, "Raspberry Pi");
  pName = makeLabel(scrPi, &lv_font_montserrat_18, 0, -98, 260, COL_DIM);
  lv_label_set_long_mode(pName, LV_LABEL_LONG_DOT);
  lv_obj_set_height(pName, 22);
  pTemp = makeLabel(scrPi, &lv_font_montserrat_48, -88, -28, 170);
  pLoad = makeLabel(scrPi, &lv_font_montserrat_48, 88, -28, 170);
  lv_label_set_text(makeLabel(scrPi, &lv_font_montserrat_16, -88, 14, 170, COL_DIM), "Temperatur C");
  lv_label_set_text(makeLabel(scrPi, &lv_font_montserrat_16, 88, 14, 170, COL_DIM), "Auslastung %");
  pMemory = makeLabel(scrPi, &lv_font_montserrat_22, 0, 68, 320);
  pVolt = makeLabel(scrPi, &lv_font_montserrat_22, 0, 102, 320);
  lv_label_set_text(makeLabel(scrPi, &lv_font_montserrat_16, 0, 164, 240, COL_DIM), "Druecken = zurueck");
}

void renderPi() {
  const PiStats p = st.apiOk ? st.pi : PiStats();
  char buf[40];
  setText(pName, sessionName);
  if (p.temp >= 0) snprintf(buf, sizeof(buf), "%.0f", p.temp);
  else strlcpy(buf, "-", sizeof(buf));
  setText(pTemp, buf);
  setTextColor(pTemp, piTempColor(COL_TEXT));
  setRing(pTempArc, constrain((int)lroundf(p.temp * 10), 0, 1000), piTempColor(COL_OK));

  if (p.load >= 0) snprintf(buf, sizeof(buf), "%.0f", p.load);
  else strlcpy(buf, "-", sizeof(buf));
  setText(pLoad, buf);
  setRing(pLoadArc, constrain((int)lroundf(p.load * 10), 0, 1000), COL_ACCENT);

  if (p.memory >= 0) snprintf(buf, sizeof(buf), "Speicher %.0f %%", p.memory);
  else buf[0] = '\0';
  setText(pMemory, buf);
  setText(pVolt, p.undervoltage < 0 ? "" : p.undervoltage ? "Spannung zu niedrig" : "Spannung OK");
  setTextColor(pVolt, p.undervoltage > 0 ? COL_ERR : COL_OK);
}

// ---------------------------------------------------------------
// Kamera: Einzelbilder der Webcam, Drehen zoomt
// ---------------------------------------------------------------
bool cameraOn = false;
bool cameraSeen = false;             // seit dem Öffnen kam ein Bild
uint32_t cameraFrameAt = 0;
uint32_t cameraZoomAt = 0;           // Zoomstufe kurz einblenden
int cameraZoomSel = CAM_ZOOM_DEFAULT;
lv_obj_t *vImg, *vInfo, *vZoom, *vState;

lv_obj_t *makeBadge(lv_obj_t *parent, const lv_font_t *font, int y) {
  lv_obj_t *l = makeLabel(parent, font, 0, y, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(l, col(COL_BG), 0);
  lv_obj_set_style_bg_opa(l, LV_OPA_60, 0);
  lv_obj_set_style_radius(l, 12, 0);
  lv_obj_set_style_pad_hor(l, 12, 0);
  lv_obj_set_style_pad_ver(l, 4, 0);
  return l;
}

void buildCameraScreen() {
  scrCamera = makeScreen();
  vImg = lv_image_create(scrCamera);
  lv_obj_center(vImg);
  vInfo = makeLabel(scrCamera, &lv_font_montserrat_22, 0, 0, 340);
  vZoom = makeBadge(scrCamera, &lv_font_montserrat_20, -190);
  vState = makeBadge(scrCamera, &lv_font_montserrat_20, 192);
}

void renderCamera() {
  char buf[64];
  const uint32_t now = millis();
  // erst nach ein paar Sekunden ohne Bild melden, einzelne Aussetzer sind egal
  const bool stale = now - cameraFrameAt > 5000;
  setHidden(vImg, !cameraSeen || stale);
  setHidden(vInfo, cameraSeen && !stale);
  if (!cameraSeen || stale) {
    cameraError(buf, sizeof(buf));
    setText(vInfo, buf[0] ? buf : "Lade Kamerabild ...");
  }
  setHidden(vZoom, now - cameraZoomAt > 1500);
  setText(vZoom, CAM_ZOOM_NAMES[cameraZoomSel]);

  const bool job = active();
  setHidden(vState, !job);
  if (job) {
    snprintf(buf, sizeof(buf), "%s%d %%", st.print == PrintState::Paused ? "Pausiert  " : "",
             (int)lroundf(st.progress * 100));
    setText(vState, buf);
  }
}

void showCamera() {
  cameraOn = true;
  cameraSeen = false;
  cameraFrameAt = millis();
  cameraZoomAt = millis() - 60000;
  cameraOpen(st.camera, cameraZoomSel);
  renderCamera();
  loadScreen(scrCamera, View::Camera);
}

// Fertige Bilder anzeigen; beim Verlassen der Ansicht nicht weiter laden
void cameraLoop() {
  if (!cameraOn) return;
  if (view != View::Camera) {
    cameraOn = false;
    cameraClose();
    return;
  }
  const uint16_t *px = cameraFrame();
  if (px) {
    static lv_image_dsc_t img[2] = {};
    static int which = 0;
    which = 1 - which;
    lv_image_dsc_t &d = img[which];
    d.header.magic = LV_IMAGE_HEADER_MAGIC;
    d.header.cf = LV_COLOR_FORMAT_RGB565;
    d.header.w = CAM_SIZE;
    d.header.h = CAM_SIZE;
    d.header.stride = CAM_SIZE * 2;
    d.data_size = CAM_SIZE * CAM_SIZE * 2;
    d.data = (const uint8_t *)px;
    lv_image_set_src(vImg, &d);
    cameraSeen = true;
    cameraFrameAt = millis();
  }
  renderCamera();
}

void sendSimple(const char *gcode, const char *msg) {
  if (mrGcode(gcode)) toast(msg, COL_OK);
  else queueFullToast();
}

// Extruderfahrt in Stücken bis max_extrude_only_distance
void addExtrude(char *g, size_t len, float length, int feed) {
  float rest = fabsf(length);
  float sign = length < 0 ? -1 : 1;
  char line[32];
  while (rest > 0.0005f) {
    float part = std::min(rest, st.extrudeChunk);
    snprintf(line, sizeof(line), "\nG1 E%g F%d", sign * part, feed);
    strlcat(g, line, len);
    rest -= part;
  }
}

// G-Code zu einem Menüpunkt. false = kein G-Code-Punkt.
bool buildScript(Act a, char *g, size_t len) {
  const char *home = allHomed() ? "" : "G28\n";
  int arg = confirmNum;
  switch (a) {
    case Act::ZTilt: snprintf(g, len, "%sZ_TILT_ADJUST\nG28 Z", home); return true;
    case Act::Qgl: snprintf(g, len, "%sQUAD_GANTRY_LEVEL\nG28 Z", home); return true;
    case Act::MotorsOff: strlcpy(g, "M84", len); return true;
    case Act::Cooldown: strlcpy(g, "TURN_OFF_HEATERS", len); return true;
    case Act::ZReset:
      snprintf(g, len, "SET_GCODE_OFFSET Z=0%s", axisHomed('z') ? " MOVE=1" : "");
      return true;
    case Act::ZSave:
      snprintf(g, len, "%s\nSAVE_CONFIG", st.zProbe ? "Z_OFFSET_APPLY_PROBE" : "Z_OFFSET_APPLY_ENDSTOP");
      return true;
    case Act::MeshCalibrate: snprintf(g, len, "%sBED_MESH_CALIBRATE", home); return true;
    case Act::MeshLoad: strlcpy(g, "BED_MESH_PROFILE LOAD=default", len); return true;
    case Act::MeshClear: strlcpy(g, "BED_MESH_CLEAR", len); return true;
    case Act::MeshSave:
      snprintf(g, len, "BED_MESH_PROFILE SAVE=%s\nSAVE_CONFIG",
               st.meshProfile[0] ? st.meshProfile : "default");
      return true;
    case Act::Preheat:
      snprintf(g, len,
               "M104 S%d\n"
               "SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=%d",
               arg ? PREHEAT_PETG_HOTEND : PREHEAT_PLA_HOTEND,
               arg ? PREHEAT_PETG_BED : PREHEAT_PLA_BED);
      return true;
    case Act::Home: {
      static const char *const cmds[] = {"G28", "G28 X Y", "G28 X", "G28 Y", "G28 Z"};
      strlcpy(g, cmds[constrain(arg, 0, 4)], len);
      return true;
    }
    case Act::FilLoad:
    case Act::FilUnload: {
      // Aufheizen und warten, dann Makro oder eingebauter Ablauf (Direktantrieb)
      bool load = a == Act::FilLoad;
      if (load ? st.hasLoadMacro : st.hasUnloadMacro) {
        snprintf(g, len, "M109 S%d\n%s TEMP=%d", filamentTemp,
                 load ? "LOAD_FILAMENT" : "UNLOAD_FILAMENT", filamentTemp);
        if (st.tools.count > 1 && st.toolActive >= 0) {  // manche Makros verlangen es
          char tool[12];
          snprintf(tool, sizeof(tool), " TOOL=%d", st.toolActive);
          strlcat(g, tool, len);
        }
        return true;
      }
      snprintf(g, len, "SAVE_GCODE_STATE NAME=knob_fil\nM109 S%d\nM83", filamentTemp);
      if (load) {
        addExtrude(g, len, 50, 1200);
        addExtrude(g, len, 30, 300);
      } else {
        addExtrude(g, len, 5, 300);   // Spitze kurz anschmelzen
        addExtrude(g, len, -60, 1200);
      }
      strlcat(g, "\nRESTORE_GCODE_STATE NAME=knob_fil", len);
      return true;
    }
    case Act::ToolSelect: toolSelectCommand(st.tools, arg, g, len); return true;
    case Act::ToolPark: strlcpy(g, "PARK_TOOL", len); return true;
    default:
      return false;
  }
}

// Während eines Wechsels keine weiteren Befehle an den Kopf, und ohne
// Werkzeug gibt es nichts zu heizen.
bool toolBlocks(Act a) {
  switch (a) {
    case Act::Home: case Act::ZTilt: case Act::Qgl: case Act::JogX: case Act::JogY: case Act::JogZ:
    case Act::MotorsOff: case Act::MeshCalibrate: case Act::Files: case Act::ToolSelect: case Act::ToolPark:
      if (!toolBusy) return false;
      break;
    case Act::Preheat: case Act::HotendTemp: case Act::FilLoad: case Act::FilUnload:
      if (toolBusy) break;
      if (st.tools.count < 2 || st.toolActive != TOOL_NONE) return false;
      toast("Kein Werkzeug am Kopf", COL_WARN);
      return true;
    default:
      return false;
  }
  toast("Werkzeugwechsel laeuft", COL_WARN);
  return true;
}

void runAction(const MenuItem &item) {
  Act a = item.act;
  char g[160];
  confirmNum = item.arg;
  if (toolBlocks(a)) return;
  switch (a) {
    case Act::Back: menuUp(); return;
    case Act::Sub: enterSub((MenuId)item.arg); return;
    case Act::Files: showFiles(true); return;
    case Act::ChangePrinter: showChooser(false); return;
    case Act::WifiSetup:
      askConfirm(Act::WifiSetup, "WLAN neu?",
                 "Das Display trennt sich vom Netz\nund oeffnet ein Einrichtungs-WLAN.");
      return;
    case Act::Pause:
      if (mrPause()) toast("Pausiere ...", COL_WARN); else queueFullToast();
      showStatus();
      return;
    case Act::Resume:
      if (mrResume()) toast("Setze fort ...", COL_OK); else queueFullToast();
      showStatus();
      return;
    case Act::Cancel:
      askConfirm(Act::Cancel, "Druck abbrechen?", baseName(st.filename));
      return;
    case Act::EmergencyStop:
      askConfirm(Act::EmergencyStop, "Sicher?", "Not-Aus: Klipper stoppt sofort.\nDanach Firmware-Neustart.");
      return;
    case Act::FirmwareRestart:
      askConfirm(Act::FirmwareRestart, "Firmware-Neustart?",
                 st.message[0] && fault() ? st.message : "Klipper und Drucker neu starten");
      return;
    case Act::KlipperRestart:
      askConfirm(Act::KlipperRestart, "Klipper neu?", "RESTART, z. B. nach einer\nAenderung an der printer.cfg");
      return;
    case Act::HostReboot:
      askConfirm(Act::HostReboot, "Neu starten?", "Der Rechner des Druckers\n(Pi) startet neu.");
      return;
    case Act::HostShutdown:
      askConfirm(Act::HostShutdown, "Herunterfahren?", "Der Pi geht aus. Wieder an\nnur per Stromstecker.");
      return;
    case Act::ZSave:
      askConfirm(Act::ZSave, "Z-Offset speichern?", "SAVE_CONFIG:\nKlipper startet neu", "", item.arg);
      return;
    case Act::ToolSelect:
    case Act::ToolPark: {
      if (a == Act::ToolSelect && item.arg == st.toolActive) {
        toast("Ist schon am Kopf", COL_OK, 1500);
        return;
      }
      char title[24], text[96];
      if (a == Act::ToolPark) strlcpy(title, "Parken?", sizeof(title));
      else snprintf(title, sizeof(title), "Zu T%d wechseln?", item.arg);
      snprintf(text, sizeof(text), "%s%s", "Der Druckkopf faehrt.",
               st.tools.macros && !allHomed() ? "\nVorher ggf. Homing." : "");
      askConfirm(a, title, text, "", item.arg);
      return;
    }
    case Act::MeshShow: showMesh(); return;
    case Act::Camera: showCamera(); return;
    case Act::PiInfo:
      renderPi();
      loadScreen(scrPi, View::Pi);
      return;
    case Act::Update: showUpdate(); return;
    case Act::MeshCalibrate:
      askConfirm(Act::MeshCalibrate, "Mesh kalibrieren?", "Das Bett wird vermessen.", "", item.arg);
      return;
    case Act::MeshSave:
      askConfirm(Act::MeshSave, "Mesh speichern?", "SAVE_CONFIG:\nKlipper startet neu", "", item.arg);
      return;
    case Act::JogX:
    case Act::JogY:
    case Act::JogZ: {
      char axis = a == Act::JogX ? 'x' : a == Act::JogY ? 'y' : 'z';
      if (!axisHomed(axis)) {
        toast("Erst Homing ausfuehren", COL_WARN);
        return;
      }
      showEdit(a);
      return;
    }
    default:
      if (buildScript(a, g, sizeof(g))) {
        const char *msg = a == Act::FilLoad ? "Heizt auf, laedt dann"
                        : a == Act::FilUnload ? "Heizt auf, entlaedt dann" : "Gesendet";
        sendSimple(g, msg);
        renderMenu(true);  // das Menü bleibt offen
      } else {
        showEdit(a, item.arg);
      }
      return;
  }
}

void buildScreens() {
  buildStatus();
  buildMenuScreen();
  buildEditScreen();
  buildConfirmScreen();
  buildFilesScreen();
  buildMeshScreen();
  buildPiScreen();
  buildCameraScreen();
  buildChooserScreen();
  buildSetupScreen();
  buildUpdateScreen();
}

// Nach einem Themenwechsel alle Bildschirme neu anlegen. Erst löschen, dann
// bauen: Beides zugleich bräuchte zu viel internen Speicher. Der Aufrufer
// lädt danach seinen Bildschirm.
void rebuildUi() {
  removeThumb();
  lv_obj_t *blank = lv_obj_create(nullptr);
  lv_screen_load(blank);
  for (lv_obj_t *s : {scrStatus, scrMenu, scrEdit, scrConfirm, scrFiles, scrMesh, scrPi, scrCamera, scrChooser, scrSetup, scrUpdate}) {
    lv_obj_delete(s);
  }
  sToolCount = -1;
  mLaidOut = -1;
  mSizeShown = 0;
  zoomSel = -1;
  kLaidOut = -1;
  bgShown = BG_BLACK;
  buildScreens();
  lv_obj_set_style_text_color(toastLbl, col(theme->onColor), 0);
  renderStatus();
  lv_screen_load(scrStatus);
  lv_obj_delete(blank);
}

}  // namespace

// ---------------------------------------------------------------
// Öffentliche Funktionen
// ---------------------------------------------------------------
void uiBegin() {
  prefs.begin("knob", false);
  brightness = constrain(prefs.getInt("bright", DISPLAY_BRIGHTNESS), 10, 100);
  boardSetBrightness(brightness);
  ledLevel = constrain(prefs.getInt("leds", LED_BRIGHTNESS), 0, 100);
  ledCount = constrain(prefs.getInt("ledn", LED_COUNT), 0, LED_COUNT_MAX);
  boardSetLedCount(ledCount, false);
  rotation = constrain(prefs.getInt("rot", DISPLAY_ROTATION), 0, 359);
  boardSetRotation(rotation);

  buildScreens();

  toastLbl = lv_label_create(lv_layer_top());
  lv_obj_set_width(toastLbl, 330);
  lv_obj_align(toastLbl, LV_ALIGN_CENTER, 0, 130);
  lv_obj_set_style_text_font(toastLbl, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(toastLbl, col(theme->onColor), 0);
  lv_obj_set_style_text_align(toastLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_bg_opa(toastLbl, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(toastLbl, 16, 0);
  lv_obj_set_style_pad_all(toastLbl, 12, 0);
  setHidden(toastLbl, true);

  renderStatus();
  lv_screen_load(scrStatus);
  view = View::Status;

  loadStartLook();
  bootCover = lv_obj_create(lv_layer_sys());
  lv_obj_remove_style_all(bootCover);
  lv_obj_set_size(bootCover, 480, 480);
  lv_obj_set_style_bg_color(bootCover, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(bootCover, LV_OPA_COVER, 0);
  xTaskCreatePinnedToCore(backgroundTask, "background", 4096, nullptr, 0, nullptr, 0);
  lastInputAt = millis();
}

// Ist die Auswahl dunkel, weckt die erste Eingabe nur das Display.
bool wakeOnly() {
  lastInputAt = millis();
  if (view != View::Chooser || !chooserDimmed) return false;
  wakeDisplay();
  mrChooser(false);  // inzwischen kann ein Drucker eingeschaltet worden sein
  return true;
}

void uiRotate(int detents) {
  if (wakeOnly()) return;
  switch (view) {
    case View::Mesh:
    case View::Pi:
    case View::Update:
      break;
    case View::Thumb:
      closeThumb();
      break;
    case View::Camera:
      cameraZoomSel = clampSel(cameraZoomSel + detents, CAM_ZOOMS);
      cameraZoomAt = millis();
      cameraZoom(cameraZoomSel);
      break;
    case View::Status:
      if (sessionActive && st.apiOk) showMenu(false);
      else if (st.wifiOk) showChooser(false);
      break;
    case View::Menu:
      menuSel = wrapSel(menuSel + detents, menuCount);
      applyMenuSelection(true);
      break;
    case View::Edit:
      editTurned = true;
      if (editLive) {
        livePending += detents;
      } else {
        if (editAct == Act::Rotation) editValue = wrapSel(editValue + detents * editStep, 360);
        else editValue = constrain(editValue + detents * editStep, editMin, editMax);
        if (editAct == Act::Brightness) boardSetBrightness(editValue);
        if (editAct == Act::LedLight) boardSetLeds(theme->accent, editValue);
        if (editAct == Act::LedCount) previewLedCount(editValue);
        if (editAct == Act::Rotation) applyRotation(editValue);
        if (editAct == Act::Background) applyBackground(editValue);
        if (editAct == Act::ThemeSel && &THEMES[editValue] != theme) {
          const int v = editValue;
          applyTheme(v);              // baut alle Bildschirme neu auf
          showEdit(Act::ThemeSel);
          editValue = v;
        }
      }
      renderEdit();
      break;
    case View::Confirm:
      confirmYes = !confirmYes;
      renderConfirm();
      break;
    case View::Files:
      fileSel = clampSel(fileSel + detents, fileItemCount());
      applyFileSelection();
      break;
    case View::Chooser:
      chooserRotate(detents);
      break;
    case View::Setup:
      break;
  }
}

void uiPress() {
  if (wakeOnly()) return;
  switch (view) {
    case View::Thumb:
      closeThumb();
      break;
    case View::Mesh:
    case View::Pi:
    case View::Camera:
      showMenu(true);
      break;
    case View::Update:
      leaveUpdate();
      break;
    case View::Status:
      if (!st.wifiOk) {
        askConfirm(Act::WifiSetup, "WLAN einrichten?",
                   "Das Display oeffnet ein\nEinrichtungs-WLAN.");
      } else if (!sessionActive || !st.apiOk) {
        showChooser(false);
      } else {
        showMenu(false);
      }
      break;
    case View::Menu:
      runAction(menu[menuSel]);
      break;
    case View::Chooser:
      chooserPress();
      break;
    case View::Setup:
      break;
    case View::Edit:
      if (editAct == Act::Rotation && !editFine) {   // zweiter Schritt: genau ausrichten
        editFine = true;
        editStep = 1;
        setText(eUnit, "Grad, 1er-Schritte");
        setText(eHint, "Druecken = setzen\nLang = abbrechen");
        break;
      }
      if (editLive) flushLive();
      else sendEdit();
      leaveEdit();
      break;
    case View::Confirm:
      if (confirmYes) runConfirmed();
      else leaveConfirm();
      break;
    case View::Files:
      if (filesWaiting) break;
      if (fileSel >= files.count) {
        showMenu(true);
      } else {
        askConfirm(Act::StartPrint, "Drucken?", baseName(files.paths[fileSel]),
                   files.paths[fileSel]);
      }
      break;
  }
}

// Angetippter Kreis, wenn n Kreise gleichmäßig verteilt sind (der erste oben),
// sonst -1. x und y ab der Bildmitte.
int nodeAt(int x, int y, int n, int radius, int size) {
  const int reach = size / 2 + 8;
  int best = -1, bestD = reach * reach + 1;
  for (int i = 0; i < n; i++) {
    const float a = (-90.0f + 360.0f * i / n) * (float)M_PI / 180.0f;
    const int dx = x - (int)lroundf(radius * cosf(a)), dy = y - (int)lroundf(radius * sinf(a));
    if (dx * dx + dy * dy < bestD) {
      best = i;
      bestD = dx * dx + dy * dy;
    }
  }
  return best;
}

bool hit(lv_obj_t *o, int x, int y) {
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  return x >= a.x1 - 8 && x <= a.x2 + 8 && y >= a.y1 - 8 && y <= a.y2 + 8;
}

// Statusanzeige: das Vorschaubild wird groß, eine Temperatur öffnet deren
// Einstellung, ein Werkzeug fragt nach dem Wechsel. false = dort gibt es nichts anzutippen. x und y ab der Mitte.
bool tapStatus(int x, int y) {
  if (!ready() || !sessionActive) return false;
  if (!lv_obj_has_flag(sThumb, LV_OBJ_FLAG_HIDDEN) && hit(sThumb, x + 240, y + 240)) {
    openThumb();
    return true;
  }
  if (sToolCount > 0 && y >= 18 && y < 60) {
    const int left = -sToolCount * 23;   // die Werkzeuge stehen im Abstand von 46
    if (x < left || x >= -left) return false;
    if (!idle()) toast("Waehrend des Drucks\nkein Wechsel", COL_WARN);
    else runAction({Act::ToolSelect, (x - left) / 46, ""});
    return true;
  }
  if (y >= 60 && y <= 126 && abs(x) >= 8 && abs(x) <= 175) {
    runAction({x < 0 ? Act::HotendTemp : Act::BedTemp, 0, ""});
    return true;
  }
  return false;
}

constexpr uint32_t TAP_GAP_MS = 350;   // Doppeltipper soll nicht gleich im nächsten Menü landen
constexpr uint32_t TAP_YES_MS = 1000;  // so lange nimmt eine neue Rückfrage kein getipptes „Ja“ an
constexpr int TAP_CENTER = 125;        // Mitte bis zu diesem Radius wirkt wie der Knopf

// Kreise, Ja/Nein, Temperaturen und Werkzeuge direkt antippen. Überall sonst wirkt Tippen wie der Knopf.
void uiTap(int x, int y) {
  static uint32_t lastTap = 0;
  if (wakeOnly()) return;
  const uint32_t now = millis();
  if (lastTap && now - lastTap < TAP_GAP_MS) return;
  lastTap = now;

  const int dx = x - 240, dy = y - 240;
  const bool center = dx * dx + dy * dy <= TAP_CENTER * TAP_CENTER;
  if (view == View::Menu && !center) {
    const int i = nodeAt(dx, dy, menuCount, NODE_RADIUS_MENU, menuNodeSize(menuCount));
    if (i < 0) return;                 // daneben
    menuSel = i;
    applyMenuSelection(true);
  } else if (view == View::Chooser && !center) {
    const int i = nodeAt(dx, dy, chooserCount(), NODE_RADIUS, NODE_SIZE);
    if (i < 0) return;
    chooserRotate(i - chooserSel);
  } else if (view == View::Status) {
    if (tapStatus(dx, dy)) return;
  } else if (view == View::Edit && editFromStatus && !editTurned) {
    // Ein zweiter Tipper auf dieselbe Stelle darf nicht gleich heizen
    toast("Erst drehen oder\nKnopf druecken", COL_WARN, 1500);
    return;
  } else if (view == View::Confirm) {
    const bool yes = hit(cYes, x, y);
    if (!yes && !hit(cNo, x, y)) return;
    // „Ja“ liegt z. B. dort, wo eben das Werkzeug angetippt wurde
    if (yes && now - confirmAt < TAP_YES_MS) return;
    confirmYes = yes;
    renderConfirm();
  }
  uiPress();
}

void uiLongPress() {
  if (wakeOnly()) return;
  switch (view) {
    case View::Thumb:
      closeThumb();
      break;
    case View::Mesh:
    case View::Pi:
    case View::Camera:
      showMenu(true);
      break;
    case View::Update:
      leaveUpdate();
      break;
    case View::Status:
      // wie im LCD-Projekt: zurück zur Druckerauswahl
      if (st.wifiOk) showChooser(false);
      break;
    case View::Menu:
      menuUp();
      break;
    case View::Edit:
      // Bereits gesendete Bewegungen bleiben, nicht gesendete werden verworfen.
      livePending = 0;
      revertEdit();
      leaveEdit();
      break;
    case View::Confirm:
      leaveConfirm();
      break;
    case View::Files:
      showMenu(true);
      break;
    case View::Chooser:
      if (opening) showChooser(false);   // Verbinden abbrechen
      else if (mrChooser(true)) toast("Suche neu ...", COL_ACCENT, 1500);  // wie im LCD-Projekt
      else queueFullToast();
      break;
    case View::Setup:
      // Abbrechen geht nur, wenn schon ein WLAN gespeichert ist:
      // Neustart, danach verbindet sich das Display wieder damit.
      if (st.ssid[0]) {
        toast("Abbruch, starte neu ...", COL_WARN);
        lv_timer_handler();
        delay(300);
        ESP.restart();
      }
      break;
  }
}

void uiUpdate(const PrinterStatus &status) {
  bool first = !haveStatus;
  st = status;
  haveStatus = true;

  if (first) lastErrorSeq = st.errorSeq;
  if (toolBusy) {
    char msg[40];
    if (!isReady() || !sessionActive) {
      toolBusy = false;
    } else if (st.toolActive == toolWanted) {
      toolBusy = false;
      if (toolWanted == TOOL_NONE) strlcpy(msg, "Werkzeug geparkt", sizeof(msg));
      else snprintf(msg, sizeof(msg), "T%d ist am Kopf", toolWanted);
      toast(msg, COL_OK);
    } else if (millis() - toolSince > TOOL_CHANGE_MS) {
      toolBusy = false;
      toast("Wechsel nicht bestaetigt:\nKopf pruefen", COL_ERR, 6000);
    }
  }
  if (st.errorSeq != lastErrorSeq) {
    lastErrorSeq = st.errorSeq;
    toolBusy = false;  // z. B. vom Makro abgelehnt
    toast(st.lastError, COL_ERR, 4000);
  }

  renderStatus();

  // Einrichtungs-WLAN offen: immer dessen Anleitung zeigen
  if (st.setupMode) {
    if (view != View::Setup) showSetup();
    else renderSetup();
    return;
  }

  // Nach dem Start (sobald das WLAN steht) erst die Druckerauswahl zeigen
  if (st.wifiOk && !bootChooserDone) {
    bootChooserDone = true;
    if (!sessionActive && view == View::Status) {
      showChooser(false);
      return;
    }
  }

  openingStep();

  // Verbindung zum gewählten Drucker weg: 15 s warten, dann zur Auswahl.
  // Ein Update braucht den Drucker nicht.
  if (sessionActive && view != View::Update) {
    if (st.apiOk) {
      lostSince = 0;
    } else {
      if (!lostSince) lostSince = millis();
      if (millis() - lostSince > RECONNECT_MS) {
        char msg[64];
        snprintf(msg, sizeof(msg), "Keine Verbindung zu\n%s", sessionName);
        if (view == View::Edit) {
          livePending = 0;
          revertEdit();
        }
        showChooser(false);
        toast(msg, COL_ERR, 4000);
        return;
      }
    }
  }

  switch (view) {
    case View::Chooser:
      renderChooser(false);
      break;
    case View::Menu:
      // Zustand hat sich geändert, z. B. Druck fertig: Menü anpassen
      renderMenu(true);
      break;
    case View::Edit:
      renderEdit();
      break;
    case View::Files:
      if (filesWaiting) {
        moonrakerFiles(files);
        if (files.seq != filesSeqAtRequest && !files.loading) {
          filesWaiting = false;
          renderFiles();
        }
      }
      break;
    case View::Pi:
      renderPi();
      break;
    case View::Mesh:
      if (meshWaiting) {
        moonrakerMesh(mesh);
        if (mesh.seq != meshSeqAtRequest) {
          meshWaiting = false;
          lastInputAt = millis();
          renderMesh();
        }
      }
      break;
    default:
      break;
  }
}

void uiLoop() {
  uint32_t now = millis();

  if (view == View::Edit && editLive && livePending != 0 && now - lastLiveSend >= LIVE_SEND_MS) {
    flushLive();
    renderEdit();
  }

  // Auswahl ohne Bedienung: dunkel schalten, die Suche läuft weiter
  if (view == View::Chooser && !chooserDimmed && now - lastInputAt > CHOOSER_DARK_MS) {
    chooserDimmed = true;
    boardSetBrightness(0);
    boardSetLeds(theme->accent, 0);
  }

  if (view != View::Status && view != View::Setup && view != View::Chooser &&
      now - lastInputAt > (view == View::Camera ? CAMERA_TIMEOUT_MS : view == View::Update ? UPDATE_TIMEOUT_MS : MENU_TIMEOUT_MS)) {
    if (view == View::Edit) {
      if (editLive) flushLive();
      else revertEdit();
    }
    goHome();
  }

  thumbLoop();
  fileThumbLoop();
  cameraLoop();
  updateLoop();
  updateBackground();
  if (bootCover && (bgShown == bgWanted || now > BOOT_COVER_MS)) {
    lv_obj_delete(bootCover);
    bootCover = nullptr;
  }

  if (toastUntil && (int32_t)(now - toastUntil) > 0) {
    setHidden(toastLbl, true);
    toastUntil = 0;
  }
}
