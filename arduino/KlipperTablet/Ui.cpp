// Oberfläche für 800x480 mit Touch.
// Hinweis: Die LVGL-Standardschrift Montserrat kennt keine Umlaute und kein
// Gradzeichen. Darum steht auf dem Display "ue" statt "ü" und "C" statt "°C".
//
// Aufbau: oben eine Leiste mit Drucker, Zustand und Uhr, links die Seiten, rechts
// der Inhalt. Jede Seite hat build...() für den Aufbau und update...() für die Werte.
// Ändert sich, was eine Seite zeigen muss (pageKey), wird sie neu aufgebaut.

#include "Camera.h"
#include "Ui.h"
#include "config.h"
#include "Themes.h"
#include "StatusLight.h"

#include <lvgl.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <algorithm>
#include <math.h>
#include <string.h>
#include <time.h>

namespace {

constexpr int TOP_H = 52, NAV_W = 92, PAD = 12;
constexpr int BODY_W = 800 - NAV_W, BODY_H = 480 - TOP_H;
constexpr uint32_t LOST_MS = 5000;            // so lange darf Moonraker schweigen
constexpr uint32_t TOOL_CHANGE_MS = 180000;   // mit Homing dauert es am längsten

enum class Page : uint8_t { Status, Move, Heat, Files, More, Mesh, Chooser, Setup, Camera };

enum class Act : uint8_t {
  None, Go, Chooser, Rescan, Pick, WifiSetup, WifiLeave,
  Pause, Resume, Cancel, EmergencyStop, FirmwareRestart, KlipperRestart, HostReboot, HostShutdown,
  Hotend, Bed, Preheat, Cooldown, Speed, Flow, ZOffset, ZStep, ZReset, ZSave, Fan,
  Home, Jog, JogStep, ZTilt, Qgl, MotorsOff, Tool, Park,
  FilTemp, FilLoad, FilUnload,
  File, FilePage, FileRefresh,
  MeshCalibrate, MeshLoad, MeshClear, MeshSave,
  Picture, Leds, LedTest, Sleep, DeepSleep, PowerOff, ThemeNext
};

const Theme *theme = &THEMES[DEFAULT_THEME];
PrinterStatus st;
bool haveStatus = false;
Preferences prefs;
int themeSel = DEFAULT_THEME, brightness = DISPLAY_BRIGHTNESS, contrast = DISPLAY_CONTRAST, saturation = DISPLAY_SATURATION, ledLevel = LED_BRIGHTNESS, sleepMin = SLEEP_MINUTES;
char printerName[32] = "", printerHost[48] = "";
uint32_t pickedAt = 0;                        // Auswahl unterwegs, st nennt noch den alten Drucker

Page page = Page::Status;
uint32_t shownKey = 0;
bool rebuild = true;
uint32_t lastErrorSeq = 0, lostSince = 0;

const float JOG_STEPS[] = {0.1f, 1, 10, 50};
int jogStep = 2;
int filamentTemp = PREHEAT_PLA_HOTEND;

bool toolBusy = false;
int toolWanted = TOOL_UNKNOWN;
uint32_t toolSince = 0;

// Ruhezustand
uint32_t lastTouchAt = 0;
bool asleep = false, swallow = false;
bool deepSleep = DEEP_SLEEP, switchedOff = false;
uint32_t asleepAt = 0, workAt = 0;           // Bild aus seit, Drucker zuletzt beschäftigt

lv_obj_t *root, *body, *tName, *tState, *tClock, *tWifi, *navBtn[5];
lv_obj_t *toastBox, *toastLbl;
uint32_t toastUntil = 0;

// ---------------------------------------------------------------
// Bausteine
// ---------------------------------------------------------------
lv_color_t col(uint32_t hex) { return lv_color_hex(hex); }
int corner() { return std::min(theme->radius, 14); }

void setText(lv_obj_t *l, const char *t) {
  if (l && strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t);
}
void setColor(lv_obj_t *l, uint32_t hex) {
  if (l && !lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), col(hex))) lv_obj_set_style_text_color(l, col(hex), 0);
}
void setHidden(lv_obj_t *o, bool h) {
  if (o && lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
    if (h) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
}

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, int radius) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, col(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h) {
  lv_obj_t *o = box(parent, x, y, w, h, theme->node, corner());
  lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_border_color(o, col(theme->ring), 0);
  return o;
}

lv_obj_t *label(lv_obj_t *parent, const char *t, const lv_font_t *font, uint32_t color, lv_align_t align, int x, int y, int w = 0) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, t);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, col(color), 0);
  if (w) {   // in einer Zeile, zu Langes endet auf Punkte
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_size(l, w, lv_font_get_line_height(font));
    const bool left = align == LV_ALIGN_TOP_LEFT || align == LV_ALIGN_LEFT_MID || align == LV_ALIGN_BOTTOM_LEFT;
    lv_obj_set_style_text_align(l, left ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, 0);
  }
  lv_obj_align(l, align, x, y);
  return l;
}

lv_obj_t *wrapped(lv_obj_t *parent, const char *t, const lv_font_t *font, uint32_t color, lv_align_t align, int x, int y, int w) {
  lv_obj_t *l = label(parent, t, font, color, align, x, y);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(l, w);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(l, align, x, y);
  return l;
}

// Dateiname vollständig zeigen: umbrechen und die größte Schrift nehmen, die hineinpasst
void fitName(lv_obj_t *l, const char *path, int w, int h, std::initializer_list<const lv_font_t *> fonts) {
  char name[96];
  const char *s = strrchr(path, '/');
  strlcpy(name, s ? s + 1 : path, sizeof(name));
  char *dot = strrchr(name, '.');
  if (dot && dot != name) *dot = '\0';
  if (!strcmp(lv_label_get_text(l), name)) return;
  const lv_font_t *font = nullptr;
  for (const lv_font_t *f : fonts) {
    lv_point_t size;
    lv_text_get_size(&size, name, f, 0, 0, w, LV_TEXT_FLAG_NONE);
    font = f;
    if (size.y <= h) break;
  }
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_size(l, w, h);
  lv_obj_set_style_text_font(l, font, 0);
  lv_label_set_text(l, name);
}

void run(Act a, int arg);
void onClick(lv_event_t *e) {
  const uint32_t v = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
  run((Act)(v >> 16), (int16_t)(v & 0xFFFF));
}
void clickable(lv_obj_t *o, Act a, int arg = 0) {
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(o, col(theme->nodeSel), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(o, col(theme->accent), LV_STATE_PRESSED);
  lv_obj_add_event_cb(o, onClick, LV_EVENT_CLICKED, (void *)(uintptr_t)((uint32_t)a << 16 | (uint16_t)arg));
}

lv_obj_t *button(lv_obj_t *parent, const char *t, int x, int y, int w, int h, Act a, int arg = 0, uint32_t color = 0,
                 const lv_font_t *font = &lv_font_montserrat_18) {
  lv_obj_t *o = card(parent, x, y, w, h);
  if (color) lv_obj_set_style_border_color(o, col(color), 0);
  clickable(o, a, arg);
  lv_obj_t *l = label(o, t, font, color ? color : theme->text, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return o;
}
void buttonText(lv_obj_t *b, const char *t) { setText(lv_obj_get_child(b, 0), t); }
void mark(lv_obj_t *b, bool on) {   // gewählte Schaltfläche
  lv_obj_set_style_border_color(b, col(on ? theme->accent : theme->ring), 0);
  lv_obj_set_style_bg_color(b, col(on ? theme->nodeSel : theme->node), 0);
}

// Kachel: kleine Überschrift, großer Wert
lv_obj_t *tile(lv_obj_t *parent, const char *title, int x, int y, int w, int h, Act a, int arg = 0) {
  lv_obj_t *o = card(parent, x, y, w, h);
  if (a != Act::None) clickable(o, a, arg);
  label(o, title, &lv_font_montserrat_14, theme->dim, LV_ALIGN_TOP_MID, 0, 9, w - 12);
  return label(o, "--", &lv_font_montserrat_22, theme->text, LV_ALIGN_BOTTOM_MID, 0, -10, w - 8);
}

void toast(const char *msg, uint32_t color, uint32_t ms = 2500) {
  setText(toastLbl, msg);
  lv_obj_set_style_border_color(toastBox, col(color), 0);
  setHidden(toastBox, false);
  toastUntil = millis() + ms;
  if (!toastUntil) toastUntil = 1;
}
void sent(bool ok, const char *msg = "Gesendet", uint32_t color = 0) {
  if (ok) toast(msg, color ? color : theme->ok, 1800);
  else toast("Nicht gesendet: Warteschlange voll", theme->err);
}

// ---------------------------------------------------------------
// Zustand
// ---------------------------------------------------------------
uint32_t waitSince = 0;                       // Drucker gewechselt, seine Daten fehlen noch
// Nichts mehr vom vorherigen Drucker zeigen
void forget(PrinterStatus &s) {
  s.apiOk = false;
  s.klippy = KlippyState::Offline;
  s.print = PrintState::Unknown;
  s.thumbSeq = 0;
  s.hostSet = true;
  strlcpy(s.host, printerHost, sizeof(s.host));
}

bool online() { return st.hostSet && st.apiOk; }
bool ready() { return online() && st.klippy == KlippyState::Ready; }
bool active() { return ready() && (st.print == PrintState::Printing || st.print == PrintState::Paused); }
bool idle() { return ready() && !active(); }
bool showJob() { return active() || (ready() && st.print == PrintState::Complete); }
bool homed(char a) { return strchr(st.homedAxes, a) != nullptr; }
bool allHomed() { return homed('x') && homed('y') && homed('z'); }

const char *baseName(const char *p) {
  const char *s = strrchr(p, '/');
  return s ? s + 1 : p;
}
void duration(char *buf, size_t len, float seconds) {
  const int m = ((int)seconds + 59) / 60;
  if (m >= 60) snprintf(buf, len, "%d:%02d h", m / 60, m % 60);
  else snprintf(buf, len, "%d min", m);
}
bool clockText(time_t t, char *clock, size_t cl, char *date, size_t dl) {
  static const char *const days[] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
  tm v;
  localtime_r(&t, &v);
  if (v.tm_year + 1900 < 2024) return false;
  snprintf(clock, cl, "%02d:%02d", v.tm_hour, v.tm_min);
  if (date) snprintf(date, dl, "%s, %d.%d.%d", days[v.tm_wday], v.tm_mday, v.tm_mon + 1, v.tm_year + 1900);
  return true;
}
void temperature(lv_obj_t *l, float now, float target) {
  char b[32];
  if (target > 0) snprintf(b, sizeof(b), "%.0f / %.0f C", now, target);
  else snprintf(b, sizeof(b), "%.0f C", now);
  setText(l, b);
  setColor(l, heatingUp(now, target) ? theme->hot : target > 0 ? theme->ok : theme->text);
}

void stateText(char *buf, size_t len, uint32_t &color) {
  auto set = [&](const char *t, uint32_t c) { strlcpy(buf, t, len); color = c; };
  if (st.setupMode) return set("WLAN einrichten", theme->warn);
  if (!st.wifiOk) return set("WLAN getrennt", theme->err);
  if (!st.hostSet) return set("Kein Drucker gewaehlt", theme->warn);
  if (!st.apiOk) return set("Verbinde ...", theme->warn);
  switch (st.klippy) {
    case KlippyState::Startup: return set("Klipper startet", theme->warn);
    case KlippyState::Shutdown: return set("Klipper gestoppt", theme->err);
    case KlippyState::Error: return set("Klipper-Fehler", theme->err);
    case KlippyState::Offline: return set("Klipper getrennt", theme->err);
    default: break;
  }
  if (toolBusy) {
    if (toolWanted == TOOL_NONE) return set("Parkt Werkzeug ...", theme->warn);
    snprintf(buf, len, "Holt T%d ...", toolWanted);
    color = theme->warn;
    return;
  }
  switch (st.print) {
    case PrintState::Printing: return set("Druckt", theme->accent);
    case PrintState::Paused: return set("Pausiert", theme->warn);
    case PrintState::Error: return set("Druckfehler", theme->err);
    default: break;
  }
  if (heatingUp(st.hotend, st.hotendTarget) || heatingUp(st.bed, st.bedTarget)) return set("Heizt auf", theme->hot);
  if (st.busy) return set("Arbeitet", theme->accent);
  if (st.print == PrintState::Complete) return set("Fertig", theme->ok);
  if (st.print == PrintState::Cancelled) return set("Abgebrochen", theme->warn);
  set("Bereit", theme->ok);
}

// ---------------------------------------------------------------
// Rückfrage und Werteingabe liegen über der Seite
// ---------------------------------------------------------------
lv_obj_t *dialog = nullptr;
void closeDialog() {
  if (dialog) lv_obj_delete_async(dialog);
  dialog = nullptr;
}
lv_obj_t *openDialog(int w, int h) {
  closeDialog();
  dialog = box(lv_layer_top(), 0, 0, 800, 480, 0x000000, 0);
  lv_obj_set_style_bg_opa(dialog, LV_OPA_70, 0);
  lv_obj_add_flag(dialog, LV_OBJ_FLAG_CLICKABLE);   // hält Berührungen von der Seite fern
  lv_obj_t *p = card(dialog, (800 - w) / 2, (480 - h) / 2, w, h);
  lv_obj_set_style_border_width(p, 2, 0);
  lv_obj_move_foreground(toastBox);
  return p;
}

Act askAct = Act::None;
int askArg = 0;
char askFile[96] = "";
void confirmed();
void ask(Act a, int arg, const char *title, const char *text, const char *yes, bool danger) {
  askAct = a;
  askArg = arg;
  lv_obj_t *p = openDialog(520, 270);
  const uint32_t c = danger ? theme->err : theme->accent;
  lv_obj_set_style_border_color(p, col(c), 0);
  label(p, title, &lv_font_montserrat_28, theme->text, LV_ALIGN_TOP_MID, 0, 24, 490);
  wrapped(p, text, &lv_font_montserrat_18, theme->dim, LV_ALIGN_TOP_MID, 0, 76, 470);
  lv_obj_t *no = button(p, "Nein", 20, 184, 230, 66, Act::None);
  lv_obj_add_event_cb(no, [](lv_event_t *) { closeDialog(); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *ok = button(p, yes, 270, 184, 230, 66, Act::None, 0, c);
  lv_obj_add_event_cb(ok, [](lv_event_t *) { closeDialog(); confirmed(); }, LV_EVENT_CLICKED, nullptr);
}

// Werteingabe. Beim Statuslicht wirkt die Vorschau sofort, der Rest erst mit "Setzen".
Act valAct = Act::None;
int valArg = 0, valNow = 0, valOld = 0, valMin = 0, valMax = 100;
const char *valUnit = "";
lv_obj_t *vText, *vSlider;
void applyValue(bool commit);
void showValue() {
  char b[24];
  if (valNow == 0 && valMin == 0) strlcpy(b, "Aus", sizeof(b));
  else snprintf(b, sizeof(b), "%d %s", valNow, valUnit);
  setText(vText, b);
  if (lv_slider_get_value(vSlider) != valNow) lv_slider_set_value(vSlider, valNow, LV_ANIM_OFF);
  if (valAct == Act::Leds) ledLevel = valNow;
}
void openValue(Act a, int arg, const char *title, const char *unit, int now, int lo, int hi, int small, int big) {
  valAct = a;
  valArg = arg;
  valUnit = unit;
  valMin = lo;
  valMax = hi;
  valNow = valOld = constrain(now, lo, hi);
  lv_obj_t *p = openDialog(600, 330);
  label(p, title, &lv_font_montserrat_20, theme->dim, LV_ALIGN_TOP_MID, 0, 18, 560);
  vText = label(p, "", &lv_font_montserrat_48, theme->text, LV_ALIGN_TOP_MID, 0, 72, 230);
  const int steps[] = {-big, -small, small, big};
  const int xs[] = {20, 104, 412, 496};
  for (int i = 0; i < 4; i++) {
    char b[8];
    snprintf(b, sizeof(b), "%+d", steps[i]);
    lv_obj_t *o = button(p, b, xs[i], 62, 76, 76, Act::None, 0, 0, &lv_font_montserrat_22);
    auto step = [](lv_event_t *e) {
      valNow = constrain(valNow + (int)(intptr_t)lv_event_get_user_data(e), valMin, valMax);
      showValue();
    };
    lv_obj_add_event_cb(o, step, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)steps[i]);
    lv_obj_add_event_cb(o, step, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)steps[i]);
  }
  vSlider = lv_slider_create(p);
  lv_obj_set_size(vSlider, 520, 16);
  lv_obj_align(vSlider, LV_ALIGN_TOP_MID, 0, 178);
  lv_slider_set_range(vSlider, lo, hi);
  lv_obj_set_ext_click_area(vSlider, 14);
  lv_obj_set_style_bg_color(vSlider, col(theme->ring), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(vSlider, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(vSlider, col(theme->accent), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(vSlider, col(theme->accent), LV_PART_KNOB);
  lv_obj_add_event_cb(vSlider, [](lv_event_t *) {
    valNow = lv_slider_get_value(vSlider);
    showValue();
  }, LV_EVENT_VALUE_CHANGED, nullptr);

  const bool off = lo == 0;
  const int w = off ? 180 : 272;
  if (off) lv_obj_add_event_cb(button(p, "Aus", 20, 246, w, 64, Act::None),
                               [](lv_event_t *) { valNow = 0; closeDialog(); applyValue(true); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(button(p, "Abbrechen", off ? 210 : 20, 246, w, 64, Act::None),
                      [](lv_event_t *) { valNow = valOld; closeDialog(); applyValue(false); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(button(p, "Setzen", off ? 400 : 308, 246, w, 64, Act::None, 0, theme->accent),
                      [](lv_event_t *) { closeDialog(); applyValue(true); }, LV_EVENT_CLICKED, nullptr);
  showValue();
}

void applyValue(bool commit) {
  char g[96];
  switch (valAct) {
    case Act::Leds:
      ledLevel = valNow;
      if (commit) prefs.putInt("leds", ledLevel);
      return;
    default: break;
  }
  if (!commit) return;
  switch (valAct) {
    case Act::FilTemp: filamentTemp = valNow; rebuild = true; return;
    case Act::Hotend: snprintf(g, sizeof(g), "M104 S%d", valNow); break;   // gilt für das aktive Werkzeug
    case Act::Bed: snprintf(g, sizeof(g), "SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=%d", valNow); break;
    case Act::Speed: snprintf(g, sizeof(g), "M220 S%d", valNow); break;
    case Act::Flow: snprintf(g, sizeof(g), "M221 S%d", valNow); break;
    case Act::Fan:
      if (valArg >= 0) snprintf(g, sizeof(g), "SET_FAN_SPEED FAN=%s SPEED=%.2f", st.fanNames[valArg], valNow / 100.0f);
      else snprintf(g, sizeof(g), "M106 S%d", (valNow * 255 + 50) / 100);
      break;
    default: return;
  }
  if (!ready()) toast("Drucker nicht bereit", theme->warn);
  else sent(mrGcode(g));
}

// Z-Offset: jeder Schritt wird gleich gesendet, damit man die Wirkung sieht
lv_obj_t *zText = nullptr;
float zShown = 0;
uint32_t zSentAt = 0;
void openZOffset() {
  lv_obj_t *p = openDialog(600, 310);
  label(p, "Z-Offset, wirkt sofort", &lv_font_montserrat_20, theme->dim, LV_ALIGN_TOP_MID, 0, 18, 560);
  zShown = st.zOffset;
  char b[24];
  snprintf(b, sizeof(b), "%+.3f", zShown);
  zText = label(p, b, &lv_font_montserrat_40, theme->text, LV_ALIGN_TOP_MID, 0, 78, 200);
  const int um[] = {-50, -10, 10, 50};
  const int xs[] = {20, 110, 408, 498};
  for (int i = 0; i < 4; i++) {
    snprintf(b, sizeof(b), "%+.2f", um[i] / 1000.0f);
    button(p, b, xs[i], 62, 82, 82, Act::ZStep, um[i]);
  }
  label(p, "minus = naeher ans Bett", &lv_font_montserrat_14, theme->dim, LV_ALIGN_TOP_MID, 0, 164, 560);
  button(p, "Auf 0", 20, 224, 180, 66, Act::ZReset);
  if (idle()) button(p, "Speichern", 210, 224, 180, 66, Act::ZSave);
  lv_obj_add_event_cb(button(p, "Fertig", 400, 224, 180, 66, Act::None, 0, theme->accent),
                      [](lv_event_t *) { closeDialog(); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(p, [](lv_event_t *) { zText = nullptr; }, LV_EVENT_DELETE, nullptr);
}

// Bild: drei Regler, die sofort wirken. Gespeichert wird beim Schließen.
struct PictureRow { const char *name; int *value; int lo, hi, start; };
PictureRow pictureRows[] = {{"Helligkeit", &brightness, 5, 100, DISPLAY_BRIGHTNESS},
                            {"Kontrast", &contrast, 50, 300, DISPLAY_CONTRAST},
                            {"Farbstaerke", &saturation, 0, 400, DISPLAY_SATURATION}};
lv_obj_t *pSlider[3], *pValue[3];
bool colorsDirty = false;      // Die Tabelle zu rechnen dauert, darum gebündelt in uiLoop()
void showPicture() {
  char b[16];
  for (int i = 0; i < 3; i++) {
    const int v = *pictureRows[i].value;
    if (lv_slider_get_value(pSlider[i]) != v) lv_slider_set_value(pSlider[i], v, LV_ANIM_OFF);
    snprintf(b, sizeof(b), "%d %%", v);
    setText(pValue[i], b);
  }
}
void savePicture() {
  prefs.putInt("bright", brightness);
  prefs.putInt("contrast", contrast);
  prefs.putInt("satur", saturation);
}
void openPicture() {
  lv_obj_t *p = openDialog(700, 420);
  lv_obj_set_style_bg_opa(dialog, LV_OPA_30, 0);   // die Seite dahinter soll man noch beurteilen können
  static const uint32_t bars[] = {0xFF453A, 0xFF9F0A, 0xFFE040, 0x34C759, 0x2F9BFF, 0xB060FF, 0xFFFFFF, 0x808080, 0x202020};
  for (int i = 0; i < 9; i++) box(p, 20 + i * 73, 20, 73, 64, bars[i], 0);
  for (int i = 0; i < 3; i++) {
    const int y = 118 + i * 72;
    label(p, pictureRows[i].name, &lv_font_montserrat_20, theme->text, LV_ALIGN_TOP_LEFT, 24, y);
    pValue[i] = label(p, "", &lv_font_montserrat_20, theme->text, LV_ALIGN_TOP_RIGHT, -24, y);
    lv_obj_t *s = pSlider[i] = lv_slider_create(p);
    lv_obj_set_pos(s, 180, y + 4);
    lv_obj_set_size(s, 400, 16);
    lv_slider_set_range(s, pictureRows[i].lo, pictureRows[i].hi);
    lv_obj_set_ext_click_area(s, 18);
    lv_obj_set_style_bg_color(s, col(theme->ring), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s, col(theme->accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, col(theme->accent), LV_PART_KNOB);
    lv_obj_add_event_cb(s, [](lv_event_t *e) {
      const int k = (int)(intptr_t)lv_event_get_user_data(e);
      *pictureRows[k].value = lv_slider_get_value(pSlider[k]);
      if (k == 0) boardSetBrightness(brightness);
      else colorsDirty = true;
      showPicture();
    }, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)i);
  }
  showPicture();
  lv_obj_add_event_cb(button(p, "Zuruecksetzen", 20, 334, 320, 66, Act::None), [](lv_event_t *) {
    for (PictureRow &q : pictureRows) *q.value = q.start;
    boardSetBrightness(brightness);
    colorsDirty = true;
    showPicture();
  }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(button(p, "Fertig", 360, 334, 320, 66, Act::None, 0, theme->accent), [](lv_event_t *) { closeDialog(); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(p, [](lv_event_t *) { savePicture(); }, LV_EVENT_DELETE, nullptr);   // auch wenn das Bild ausgeht
}

// LED-Test: Das Fenster zeigt, was am Gehäuse gerade leuchten muss.
bool ledTest = false;
uint32_t ledTestAt = 0;
int ledTestStep = -1;
lv_obj_t *tStep, *tSeg[LIGHT_SEGMENTS];
void showLedTest() {
  static const char *const names[] = {"Alle rot", "Alle gruen", "Alle blau", "Alle weiss"};
  LedColor c[LIGHT_SEGMENTS];
  const int step = lightTest(millis() - ledTestAt, LED_MAX_MA, LED_COUNT, c);
  if (step == ledTestStep) return;
  ledTestStep = step;
  char b[24];
  if (step < 4) strlcpy(b, names[step], sizeof(b));
  else if (step < 4 + LIGHT_SEGMENTS) snprintf(b, sizeof(b), "Segment %d von %d", step - 3, LIGHT_SEGMENTS);
  else strlcpy(b, "Alle aus", sizeof(b));
  setText(tStep, b);
  for (int i = 0; i < LIGHT_SEGMENTS; i++)
    lv_obj_set_style_bg_color(tSeg[i], col(lightTestOn(step, i) ? lightTestColor(step) : theme->ring), 0);
}
void openLedTest() {
  lv_obj_t *p = openDialog(600, 330);
  label(p, "LED-Test", &lv_font_montserrat_20, theme->dim, LV_ALIGN_TOP_MID, 0, 18, 560);
  tStep = label(p, "", &lv_font_montserrat_28, theme->text, LV_ALIGN_TOP_MID, 0, 54, 560);
  for (int i = 0; i < LIGHT_SEGMENTS; i++) tSeg[i] = box(p, 20 + i * 71, 106, 63, 44, theme->ring, 8);
  wrapped(p, "So muessen die LEDs am Gehaeuse leuchten. Bleibt alles dunkel: Stecker an J7 und 5 V pruefen.",
          &lv_font_montserrat_18, theme->dim, LV_ALIGN_TOP_MID, 0, 172, 550);
  lv_obj_add_event_cb(button(p, "Beenden", 185, 246, 230, 64, Act::None, 0, theme->accent),
                      [](lv_event_t *) { closeDialog(); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(p, [](lv_event_t *) { ledTest = false; }, LV_EVENT_DELETE, nullptr);   // auch wenn das Bild ausgeht
  ledTest = true;
  ledTestAt = millis();
  ledTestStep = -1;
  showLedTest();
}

// ---------------------------------------------------------------
// Statusseite
// ---------------------------------------------------------------
lv_obj_t *sHot, *sBed, *sSpeed, *sFlow, *sZ, *sPct, *sBar, *sFile, *sLayer, *sHeight, *sSince, *sLeft, *sEnd, *sThumb, *sNoThumb;
lv_obj_t *sHotArc, *sBedArc, *sClock, *sDate, *sNote, *sMsg, *sTool[MAX_TOOLS];
uint8_t *thumbPx = nullptr;
lv_image_dsc_t thumbImg = {};
uint32_t thumbSeq = 0;
uint32_t thumbReady = 0, thumbBack = 0;   // fertiges Bild in thumbPx und die Farbe dahinter

void imageDsc(lv_image_dsc_t &d, const void *px, int w, int h, bool alpha) {
  d.header.magic = LV_IMAGE_HEADER_MAGIC;
  d.header.cf = alpha ? LV_COLOR_FORMAT_ARGB8888 : LV_COLOR_FORMAT_RGB565;
  d.header.w = w;
  d.header.h = h;
  d.header.stride = w * (alpha ? 4 : 2);
  d.data_size = d.header.stride * h;
  d.data = (const uint8_t *)px;
}

// ARGB8888 fest mit der Hintergrundfarbe verrechnen, das Ergebnis (RGB565) steht im
// selben Speicher. Ohne Transparenz zeichnet LVGL das Bild viel schneller.
void flatten(uint8_t *px, int n, uint32_t back) {
  uint16_t *out = (uint16_t *)px;
  const int br = back >> 16 & 255, bg = back >> 8 & 255, bb = back & 255;
  for (int i = 0; i < n; i++, px += 4) {
    const int a = px[3], b = (px[0] * a + bb * (255 - a)) / 255, g = (px[1] * a + bg * (255 - a)) / 255, r = (px[2] * a + br * (255 - a)) / 255;
    out[i] = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
  }
}

lv_obj_t *gauge(int x, const char *title, Act a, lv_obj_t *&value) {
  lv_obj_t *c = card(body, x, PAD, 212, 230);
  clickable(c, a);
  lv_obj_t *arc = lv_arc_create(c);
  lv_obj_set_size(arc, 180, 180);
  lv_obj_align(arc, LV_ALIGN_TOP_MID, 0, 16);
  lv_arc_set_rotation(arc, 135);
  lv_arc_set_bg_angles(arc, 0, 270);
  lv_arc_set_range(arc, 0, 1000);
  lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  for (lv_part_t part : {LV_PART_MAIN, LV_PART_INDICATOR}) {
    lv_obj_set_style_arc_width(arc, std::max(theme->ringWidth, 8), part);
    lv_obj_set_style_arc_rounded(arc, theme->ringRound, part);
  }
  lv_obj_set_style_arc_color(arc, col(theme->ring), LV_PART_MAIN);
  value = label(c, "--", &lv_font_montserrat_22, theme->text, LV_ALIGN_TOP_MID, 0, 92, 140);
  label(c, title, &lv_font_montserrat_16, theme->dim, LV_ALIGN_BOTTOM_MID, 0, -14, 190);
  return arc;
}
void updateGauge(lv_obj_t *arc, float now, float target, int maxTemp, uint32_t color) {
  const int v = constrain((int)(now * 1000 / std::max(maxTemp, 1)), 0, 1000);
  if (lv_arc_get_value(arc) != v) lv_arc_set_value(arc, v);
  lv_obj_set_style_arc_color(arc, col(target > 0 ? color : theme->dim), LV_PART_INDICATOR);
}

void toolRow(int y, int h) {
  const int n = st.tools.count + (st.tools.park ? 1 : 0);
  const int w = (BODY_W - PAD * 2 - (n - 1) * 10) / n;
  for (int i = 0; i < n; i++) {
    char b[8];
    snprintf(b, sizeof(b), "T%d", i);
    const bool park = i >= st.tools.count;
    lv_obj_t *o = button(body, park ? "Parken" : b, PAD + i * (w + 10), y, w, h, park ? Act::Park : Act::Tool, i, 0, &lv_font_montserrat_20);
    if (!park) sTool[i] = o;
  }
}

void buildStatus() {
  if (waitSince) {
    lv_obj_t *c = card(body, PAD, PAD, BODY_W - 2 * PAD, BODY_H - 2 * PAD);
    label(c, LV_SYMBOL_REFRESH, &lv_font_montserrat_48, theme->accent, LV_ALIGN_CENTER, 0, -50);
    sMsg = wrapped(c, "", &lv_font_montserrat_20, theme->text, LV_ALIGN_CENTER, 0, 30, 620);
    return;
  }
  if (!online() || !ready()) {   // Störung: Meldung und was jetzt hilft
    lv_obj_t *c = card(body, PAD, PAD, BODY_W - 2 * PAD, 300);
    label(c, LV_SYMBOL_WARNING, &lv_font_montserrat_48, theme->warn, LV_ALIGN_TOP_MID, 0, 28);
    sMsg = wrapped(c, "", &lv_font_montserrat_20, theme->text, LV_ALIGN_TOP_MID, 0, 110, 620);
    if (online()) {
      button(body, LV_SYMBOL_REFRESH "  Firmware-Neustart", PAD, 328, 224, 88, Act::FirmwareRestart, 0, theme->warn);
      button(body, "Klipper-Neustart", 246, 328, 220, 88, Act::KlipperRestart);
      button(body, "Anderer Drucker", 476, 328, 220, 88, Act::Chooser);
    } else {
      button(body, LV_SYMBOL_LIST "  Drucker waehlen", PAD, 328, 337, 88, Act::Chooser, 0, theme->accent);
      button(body, LV_SYMBOL_WIFI "  WLAN einrichten", 359, 328, 337, 88, Act::WifiSetup);
    }
    return;
  }
  if (showJob()) {
    lv_obj_t *c = card(body, PAD, PAD, 250, 230);
    sNoThumb = label(c, LV_SYMBOL_IMAGE, &lv_font_montserrat_48, theme->ring, LV_ALIGN_CENTER, 0, 0);
    sThumb = lv_image_create(c);
    lv_obj_center(sThumb);
    thumbSeq = 0;
    setHidden(sThumb, true);

    c = card(body, 272, PAD, 424, 230);
    sFile = label(c, "", &lv_font_montserrat_18, theme->text, LV_ALIGN_TOP_LEFT, 18, 12, 388);
    sPct = label(c, "", &lv_font_montserrat_48, theme->text, LV_ALIGN_TOP_LEFT, 18, 72);
    sLeft = label(c, "", &lv_font_montserrat_24, theme->text, LV_ALIGN_TOP_RIGHT, -18, 74);
    sEnd = label(c, "", &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_RIGHT, -18, 104);
    sBar = lv_bar_create(c);
    lv_obj_set_size(sBar, 388, 18);
    lv_obj_align(sBar, LV_ALIGN_TOP_MID, 0, 136);
    lv_bar_set_range(sBar, 0, 1000);
    for (lv_part_t part : {LV_PART_MAIN, LV_PART_INDICATOR}) {
      lv_obj_set_style_radius(sBar, theme->ringRound ? 9 : 2, part);
      lv_obj_set_style_bg_opa(sBar, LV_OPA_COVER, part);
    }
    lv_obj_set_style_bg_color(sBar, col(theme->ring), LV_PART_MAIN);
    sLayer = label(c, "", &lv_font_montserrat_18, theme->dim, LV_ALIGN_TOP_LEFT, 18, 162, 388);
    sHeight = label(c, "", &lv_font_montserrat_18, theme->dim, LV_ALIGN_TOP_RIGHT, -18, 162);
    sSince = label(c, "", &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_LEFT, 18, 185, 388);
    sNote = label(c, "", &lv_font_montserrat_16, theme->accent, LV_ALIGN_TOP_LEFT, 18, 206, 388);

    const int w = 129, y = 254, h = 76;
    auto x = [](int i) { return PAD + i * 139; };
    sHot = tile(body, "Hotend", x(0), y, w, h, Act::Hotend);
    sBed = tile(body, "Bett", x(1), y, w, h, Act::Bed);
    sSpeed = tile(body, "Tempo", x(2), y, w, h, Act::Speed);
    sFlow = tile(body, "Fluss", x(3), y, w, h, Act::Flow);
    sZ = tile(body, "Z-Offset", x(4), y, w, h, Act::ZOffset);
    const bool cam = st.camera.url[0];         // mit Webcam drei statt zwei Knöpfe
    const int bw = cam ? 221 : 337, bx = PAD + 684 - bw;
    if (cam) button(body, LV_SYMBOL_VIDEO "  Kamera", PAD + 231, 342, bw, 74, Act::Go, (int)Page::Camera, theme->accent, &lv_font_montserrat_22);
    if (st.print == PrintState::Printing) button(body, LV_SYMBOL_PAUSE "  Pause", PAD, 342, bw, 74, Act::Pause, 0, theme->warn, &lv_font_montserrat_22);
    if (st.print == PrintState::Paused) button(body, LV_SYMBOL_PLAY "  Fortsetzen", PAD, 342, bw, 74, Act::Resume, 0, theme->ok, &lv_font_montserrat_22);
    if (active()) button(body, LV_SYMBOL_STOP "  Abbrechen", bx, 342, bw, 74, Act::Cancel, 0, theme->err, &lv_font_montserrat_22);
    else {
      button(body, cam ? LV_SYMBOL_DIRECTORY "  Dateien" : LV_SYMBOL_DIRECTORY "  Naechster Druck", PAD, 342, bw, 74, Act::Go, (int)Page::Files, theme->accent, &lv_font_montserrat_22);
      button(body, "Abkuehlen", bx, 342, bw, 74, Act::Cooldown, 0, 0, &lv_font_montserrat_22);
    }
    return;
  }
  sHotArc = gauge(PAD, "Hotend", Act::Hotend, sHot);
  sBedArc = gauge(PAD + 222, "Bett", Act::Bed, sBed);
  lv_obj_t *c = card(body, 456, PAD, 240, 230);
  sClock = label(c, "--:--", &lv_font_montserrat_48, theme->text, LV_ALIGN_TOP_MID, 0, 44, 220);
  sDate = label(c, "", &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_MID, 0, 108, 226);
  sNote = wrapped(c, "", &lv_font_montserrat_16, theme->accent, LV_ALIGN_TOP_MID, 0, 146, 214);

  const bool tools = st.tools.count > 1;
  if (tools) toolRow(254, 76);
  const int y = tools ? 342 : 254, h = tools ? 74 : 162;
  char b[40];
  snprintf(b, sizeof(b), "PLA\n%d / %d C", PREHEAT_PLA_HOTEND, PREHEAT_PLA_BED);
  const bool cam = st.camera.url[0];           // mit Webcam fünf statt vier Knöpfe
  const int bw = cam ? 129 : 163;
  auto x = [&](int i) { return cam ? PAD + i * 139 : PAD + i * 174 - (i == 3); };
  button(body, b, x(0), y, bw, h, Act::Preheat, 0);
  snprintf(b, sizeof(b), "PETG\n%d / %d C", PREHEAT_PETG_HOTEND, PREHEAT_PETG_BED);
  button(body, b, x(1), y, bw, h, Act::Preheat, 1);
  button(body, "Abkuehlen", x(2), y, bw, h, Act::Cooldown);
  button(body, LV_SYMBOL_HOME "  Homing", x(3), y, bw, h, Act::Home, 0);
  if (cam) button(body, LV_SYMBOL_VIDEO "\nKamera", x(4), y, bw, h, Act::Go, (int)Page::Camera, theme->accent);
}

void updateStatus() {
  char b[128], c[16], d[40];
  if (!online() || !ready()) {
    if (waitSince) snprintf(b, sizeof(b), "Verbinde mit %s ...", printerName);
    else if (!st.wifiOk) {
      if (st.ssid[0]) snprintf(b, sizeof(b), "Verbinde mit WLAN %s ...", st.ssid);
      else strlcpy(b, "Kein WLAN eingerichtet", sizeof(b));
    } else if (!st.hostSet) strlcpy(b, "Noch kein Drucker gewaehlt", sizeof(b));
    else if (!st.apiOk) snprintf(b, sizeof(b), "%s antwortet nicht.\nIst der Drucker eingeschaltet?", printerName);
    else if (st.message[0]) strlcpy(b, st.message, sizeof(b));
    else strlcpy(b, "Klipper ist nicht bereit", sizeof(b));
    setText(sMsg, b);
    return;
  }
  temperature(sHot, st.hotend, st.hotendTarget);
  temperature(sBed, st.bed, st.bedTarget);
  setText(sNote, st.print == PrintState::Error && st.message[0] ? st.message : st.note);
  if (showJob()) {
    const bool done = st.print == PrintState::Complete;
    const float p = done ? 1 : st.progress;
    fitName(sFile, st.filename, 388, 58, {&lv_font_montserrat_20, &lv_font_montserrat_18, &lv_font_montserrat_16, &lv_font_montserrat_14, &lv_font_montserrat_12});
    snprintf(b, sizeof(b), "%d %%", (int)lroundf(p * 100));
    setText(sPct, b);
    lv_bar_set_value(sBar, (int)lroundf(p * 1000), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sBar, col(done ? theme->ok : st.print == PrintState::Paused ? theme->warn : theme->accent), LV_PART_INDICATOR);
    if (done) {
      duration(c, sizeof(c), st.totalDuration);
      snprintf(b, sizeof(b), "Dauer %s", c);
      setText(sLeft, b);
      setText(sEnd, "");
    } else if (st.remaining >= 0) {
      duration(c, sizeof(c), st.remaining);
      snprintf(b, sizeof(b), "noch %s", c);
      setText(sLeft, b);
      if (st.print == PrintState::Printing && clockText(time(nullptr) + (time_t)st.remaining, c, sizeof(c), nullptr, 0)) {
        snprintf(b, sizeof(b), "fertig um %s", c);
        setText(sEnd, b);
      } else setText(sEnd, "");
    } else {
      setText(sLeft, "");
      setText(sEnd, "");
    }
    d[0] = '\0';                        // gedruckte Hoehe, nach dem Druck die ganze
    if (done && st.heightTotal > 0) snprintf(d, sizeof(d), "%.1f mm", st.heightTotal);
    else if (!done && st.height >= 0 && st.heightTotal > 0) snprintf(d, sizeof(d), "%.1f / %.1f mm", st.height, st.heightTotal);
    else if (!done && st.height >= 0) snprintf(d, sizeof(d), "%.1f mm", st.height);
    const bool layers = !done && st.layerTotal > 0;
    if (layers) snprintf(b, sizeof(b), "Schicht %d von %d", st.layer, st.layerTotal);
    else snprintf(b, sizeof(b), "%s%s", d[0] ? "Hoehe " : "", d);
    setText(sLayer, b);
    setText(sHeight, layers ? d : "");
    if (done) b[0] = '\0';
    else {
      duration(c, sizeof(c), st.totalDuration);
      snprintf(b, sizeof(b), "Laeuft seit %s", c);
      if (st.tools.count > 1 && st.toolActive >= 0) {
        snprintf(d, sizeof(d), ",  T%d", st.toolActive);
        strlcat(b, d, sizeof(b));
      }
    }
    setText(sSince, b);
    snprintf(b, sizeof(b), "%d %%", (int)lroundf(st.speedFactor * 100));
    setText(sSpeed, b);
    snprintf(b, sizeof(b), "%d %%", (int)lroundf(st.extrudeFactor * 100));
    setText(sFlow, b);
    snprintf(b, sizeof(b), "%+.3f", st.zOffset);
    setText(sZ, b);
    if (st.thumbSeq != thumbSeq) {
      int w = 0, h = 0;
      if (!thumbPx) thumbPx = (uint8_t *)heap_caps_malloc(THUMB_W * THUMB_H * 4, MALLOC_CAP_SPIRAM);
      bool ok = thumbPx && st.thumbSeq && thumbReady == st.thumbSeq && thumbBack == theme->node;
      if (!ok && thumbPx && st.thumbSeq && moonrakerThumb(thumbPx, w, h)) {
        flatten(thumbPx, w * h, theme->node);
        lv_image_cache_drop(&thumbImg);
        imageDsc(thumbImg, thumbPx, w, h, false);
        thumbReady = st.thumbSeq;
        thumbBack = theme->node;
        ok = true;
      }
      if (ok) {
        lv_image_set_src(sThumb, &thumbImg);
        lv_obj_center(sThumb);
        lv_obj_invalidate(sThumb);
      }
      thumbSeq = st.thumbSeq;
      setHidden(sThumb, !ok);
      setHidden(sNoThumb, ok);
    }
    return;
  }
  updateGauge(sHotArc, st.hotend, st.hotendTarget, st.maxHotend, theme->hot);
  updateGauge(sBedArc, st.bed, st.bedTarget, st.maxBed, theme->bed);
  if (clockText(time(nullptr), c, sizeof(c), d, sizeof(d))) {
    setText(sClock, c);
    setText(sDate, d);
  }
  for (int i = 0; i < st.tools.count && st.tools.count > 1; i++) {
    if (sTool[i]) mark(sTool[i], i == st.toolActive);
  }
}

// ---------------------------------------------------------------
// Achsen bewegen
// ---------------------------------------------------------------
lv_obj_t *mStep[4], *mHomed;
void locked(const char *what) {
  lv_obj_t *c = card(body, PAD, PAD, BODY_W - 2 * PAD, BODY_H - 2 * PAD);
  label(c, active() ? LV_SYMBOL_PLAY : LV_SYMBOL_WARNING, &lv_font_montserrat_48, theme->dim, LV_ALIGN_CENTER, 0, -50);
  char b[80];
  snprintf(b, sizeof(b), active() ? "%s\nWaehrend des Drucks gesperrt" : "%s\nDrucker nicht bereit", what);
  wrapped(c, b, &lv_font_montserrat_20, theme->dim, LV_ALIGN_CENTER, 0, 30, 500);
}
void buildMove() {
  if (!idle()) return locked("Achsen bewegen");
  constexpr int S = 100, G = 8;
  const lv_font_t *big = &lv_font_montserrat_24;
  auto at = [](int i) { return PAD + i * (S + G); };
  button(body, LV_SYMBOL_UP "\nY", at(1), at(0), S, S, Act::Jog, 2, 0, big);
  button(body, LV_SYMBOL_LEFT " X", at(0), at(1), S, S, Act::Jog, -1, 0, big);
  button(body, LV_SYMBOL_HOME "\nXY", at(1), at(1), S, S, Act::Home, 1, theme->accent, big);
  button(body, "X " LV_SYMBOL_RIGHT, at(2), at(1), S, S, Act::Jog, 1, 0, big);
  button(body, "Y\n" LV_SYMBOL_DOWN, at(1), at(2), S, S, Act::Jog, -2, 0, big);
  button(body, LV_SYMBOL_UP "\nZ", at(3) + 14, at(0), S, S, Act::Jog, 3, 0, big);
  button(body, LV_SYMBOL_HOME "\nZ", at(3) + 14, at(1), S, S, Act::Home, 4, theme->accent, big);
  button(body, "Z\n" LV_SYMBOL_DOWN, at(3) + 14, at(2), S, S, Act::Jog, -3, 0, big);
  for (int i = 0; i < 4; i++) {
    char b[16];
    snprintf(b, sizeof(b), "%g mm", JOG_STEPS[i]);
    mStep[i] = button(body, b, PAD + i * 112, 342, 104, 74, Act::JogStep, i);
    mark(mStep[i], i == jogStep);
  }
  const int x = 472, w = 224;
  int y = PAD;
  button(body, LV_SYMBOL_HOME "  Alle Achsen", x, y, w, 74, Act::Home, 0, theme->accent);
  y += 82;
  if (st.hasZTilt) { button(body, "Z-Tilt", x, y, w, 74, Act::ZTilt); y += 82; }
  if (st.hasQgl) { button(body, "Quad Gantry Level", x, y, w, 74, Act::Qgl); y += 82; }
  button(body, "Motoren aus", x, y, w, 74, Act::MotorsOff);
  mHomed = label(body, "", &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_LEFT, x, 372, w);
}
void updateMove() {
  if (!idle()) return;
  char b[48];
  if (!st.homedAxes[0]) strlcpy(b, "Kein Homing", sizeof(b));
  else snprintf(b, sizeof(b), "Homing: %s%s%s", homed('x') ? "X " : "", homed('y') ? "Y " : "", homed('z') ? "Z" : "");
  setText(mHomed, b);
  setColor(mHomed, allHomed() ? theme->ok : theme->warn);
}

// ---------------------------------------------------------------
// Heizen, Lüfter und Filament
// ---------------------------------------------------------------
lv_obj_t *hHot, *hBed, *hFan[PrinterStatus::MAX_FANS + 1];
void buildHeat() {
  if (!ready()) return locked("Heizen");
  hHot = tile(body, "Hotend", PAD, PAD, 163, 92, Act::Hotend);
  hBed = tile(body, "Bett", 186, PAD, 163, 92, Act::Bed);
  char b[40];
  if (idle()) {
    button(body, "PLA", 359, PAD, 106, 92, Act::Preheat, 0);
    button(body, "PETG", 474, PAD, 106, 92, Act::Preheat, 1);
    button(body, "Aus", 589, PAD, 107, 92, Act::Cooldown, 0, theme->warn);
  }
  label(body, "Luefter", &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_LEFT, PAD + 4, 122);
  const int n = st.fanCount + 1, w = (BODY_W - 2 * PAD - (n - 1) * 10) / n;
  for (int i = 0; i < n; i++) hFan[i] = tile(body, i ? st.fanNames[i - 1] : "Bauteil", PAD + i * (w + 10), 148, w, 92, Act::Fan, i - 1);
  if (idle()) {
    label(body, "Filament", &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_LEFT, PAD + 4, 258);
    snprintf(b, sizeof(b), "Temperatur\n%d C", filamentTemp);
    button(body, b, PAD, 284, 221, 92, Act::FilTemp);
    button(body, LV_SYMBOL_DOWNLOAD "  Laden", 243, 284, 222, 92, Act::FilLoad, 0, theme->accent);
    button(body, LV_SYMBOL_UPLOAD "  Entladen", 475, 284, 221, 92, Act::FilUnload);
  }
}
void updateHeat() {
  if (!ready()) return;
  temperature(hHot, st.hotend, st.hotendTarget);
  temperature(hBed, st.bed, st.bedTarget);
  for (int i = 0; i <= st.fanCount; i++) {
    const int v = (int)lroundf((i ? st.fanSpeeds[i - 1] : st.fanSpeed) * 100);
    char b[16];
    if (v) snprintf(b, sizeof(b), "%d %%", v);
    else strlcpy(b, "Aus", sizeof(b));
    setText(hFan[i], b);
    setColor(hFan[i], v ? theme->accent : theme->text);
  }
}

// ---------------------------------------------------------------
// Dateien: sechs je Seite, Vorschaubilder kommen nacheinander
// ---------------------------------------------------------------
constexpr int PER_PAGE = 6;
FileList files;
bool filesWaiting = false;
uint32_t filesSeq = 0;
int filePage = 0;
struct FileSlot {
  lv_obj_t *img, *icon;
  uint8_t *px;
  lv_image_dsc_t dsc;
  char path[96];      // dieses Bild liegt in px (auch: hat keins)
};
FileSlot slots[PER_PAGE] = {};
int fileAsked = -1;
uint32_t fileAskedAt = 0;

int filePages() { return std::max(1, (files.count + PER_PAGE - 1) / PER_PAGE); }
void requestFiles() {
  moonrakerFiles(files);
  filesSeq = files.seq;
  filesWaiting = mrRequestFiles();
  if (!filesWaiting) sent(false);
  filePage = 0;
  rebuild = true;
}
void showSlot(FileSlot &s) {
  setHidden(s.img, !s.px);
  setHidden(s.icon, s.px);
  if (!s.px) return;
  lv_image_set_src(s.img, &s.dsc);
  lv_obj_align(s.img, LV_ALIGN_TOP_MID, 0, 8);
}
void buildFiles() {
  fileAsked = -1;
  if (!idle()) return locked("Dateien");
  if (filesWaiting || files.count == 0) {
    lv_obj_t *c = card(body, PAD, PAD, BODY_W - 2 * PAD, 340);
    label(c, filesWaiting ? "Lade Dateien ..." : files.ok ? "Keine Druckdateien" : "Dateiliste nicht geladen",
          &lv_font_montserrat_22, theme->dim, LV_ALIGN_CENTER, 0, 0);
  } else {
    filePage = std::min(filePage, filePages() - 1);
    for (int i = 0; i < PER_PAGE; i++) {
      const int n = filePage * PER_PAGE + i;
      FileSlot &s = slots[i];
      if (n >= files.count) { s.img = nullptr; continue; }
      lv_obj_t *c = card(body, PAD + i % 3 * 232, PAD + i / 3 * 174, 220, 164);
      clickable(c, Act::File, n);
      s.icon = label(c, LV_SYMBOL_FILE, &lv_font_montserrat_40, theme->ring, LV_ALIGN_TOP_MID, 0, 28);
      s.img = lv_image_create(c);
      lv_obj_t *l = wrapped(c, "", &lv_font_montserrat_14, theme->text, LV_ALIGN_TOP_MID, 0, 98, 206);
      fitName(l, files.paths[n], 206, 62, {&lv_font_montserrat_16, &lv_font_montserrat_14, &lv_font_montserrat_12, &lv_font_montserrat_10});
      if (strcmp(s.path, files.paths[n])) {
        heap_caps_free(s.px);
        s.px = nullptr;
        s.path[0] = '\0';
      }
      showSlot(s);
    }
  }
  button(body, LV_SYMBOL_LEFT, PAD, 362, 163, 54, Act::FilePage, -1, 0, &lv_font_montserrat_24);
  char b[24];
  snprintf(b, sizeof(b), "Seite %d von %d", filePage + 1, filePages());
  label(body, b, &lv_font_montserrat_18, theme->dim, LV_ALIGN_TOP_LEFT, 200, 378);
  button(body, LV_SYMBOL_REFRESH, 359, 362, 163, 54, Act::FileRefresh, 0, 0, &lv_font_montserrat_24);
  button(body, LV_SYMBOL_RIGHT, 533, 362, 163, 54, Act::FilePage, 1, 0, &lv_font_montserrat_24);
}
void updateFiles() {
  if (filesWaiting) {
    moonrakerFiles(files);
    if (files.seq != filesSeq && !files.loading) {
      filesWaiting = false;
      for (FileSlot &s : slots) s.path[0] = '\0';   // Dateien können ersetzt worden sein
      rebuild = true;
    }
    return;
  }
  if (!idle() || !files.count) return;
  if (fileAsked >= 0) {
    FileSlot &s = slots[fileAsked];
    const char *path = files.paths[filePage * PER_PAGE + fileAsked];
    uint8_t *px = nullptr;
    int w = 0, h = 0;
    const FileThumb r = moonrakerFileThumb(path, false, px, w, h);
    if (r == FileThumb::Loading && millis() - fileAskedAt < 12000) return;
    lv_image_cache_drop(&s.dsc);
    heap_caps_free(s.px);
    s.px = r == FileThumb::Ready ? px : nullptr;
    if (s.px) imageDsc(s.dsc, s.px, w, h, true);
    strlcpy(s.path, path, sizeof(s.path));
    showSlot(s);
    fileAsked = -1;
  }
  for (int i = 0; i < PER_PAGE && filePage * PER_PAGE + i < files.count; i++) {
    if (slots[i].path[0]) continue;
    if (mrRequestFileThumb(files.paths[filePage * PER_PAGE + i], false)) {
      fileAsked = i;
      fileAskedAt = millis();
    }
    return;
  }
}

// ---------------------------------------------------------------
// Mehr: Einstellungen und seltene Befehle
// ---------------------------------------------------------------
lv_obj_t *oInfo, *oPi;
void buildMore() {
  char b[48];
  struct Item { const char *text; Act act; uint32_t color; };
  Item items[16];
  int n = 0;
  char zb[32], ds[32], sl[32], th[40], br[32], ld[32];
  snprintf(zb, sizeof(zb), "Z-Offset\n%+.3f", st.zOffset);
  if (sleepMin) snprintf(sl, sizeof(sl), "Bild aus nach\n%d min", sleepMin);
  else strlcpy(sl, "Bild aus nach\nnie", sizeof(sl));
  snprintf(th, sizeof(th), "Thema\n%s", theme->name);
  strlcpy(br, "Bild\nHelligkeit, Farben", sizeof(br));
  if (ledLevel) snprintf(ld, sizeof(ld), "Statuslicht\n%d %%", ledLevel);
  else strlcpy(ld, "Statuslicht\nAus", sizeof(ld));
  items[n++] = {th, Act::ThemeNext, 0};
  items[n++] = {br, Act::Picture, 0};
  items[n++] = {ld, Act::Leds, 0};
  items[n++] = {sl, Act::Sleep, 0};
  if (ready()) items[n++] = {zb, Act::ZOffset, 0};
  if (idle() && st.hasBedMesh) items[n++] = {"Bed Mesh", Act::Go, 0};
  items[n++] = {LV_SYMBOL_WIFI "\nWLAN", Act::WifiSetup, 0};
  if (online() && !active()) {
    items[n++] = {"Klipper\nneu starten", Act::KlipperRestart, theme->warn};
    items[n++] = {"Firmware\nneu starten", Act::FirmwareRestart, theme->warn};
    items[n++] = {"Raspberry Pi\nneu starten", Act::HostReboot, theme->warn};
    items[n++] = {"Raspberry Pi\nausschalten", Act::HostShutdown, theme->err};
  }
  snprintf(ds, sizeof(ds), "Schlafmodus\n%s", !sleepMin || !deepSleep ? "Aus" : "An");
  items[n++] = {ds, Act::DeepSleep, 0};
  items[n++] = {"Funktionstest\nLEDs", Act::LedTest, 0};
  for (int i = 0; i < n; i++) {
    button(body, items[i].text, PAD + i % 4 * 174, PAD + i / 4 * 80, 162, 72, items[i].act, items[i].act == Act::Go ? (int)Page::Mesh : 0, items[i].color, &lv_font_montserrat_16);
  }
  lv_obj_t *c = card(body, PAD, 332, BODY_W - 2 * PAD, 84);
  oPi = label(c, "", &lv_font_montserrat_16, theme->text, LV_ALIGN_TOP_LEFT, 16, 14, 650);
  snprintf(b, sizeof(b), "KlipperTablet, Stand %s", __DATE__);
  oInfo = label(c, b, &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_LEFT, 16, 46, 650);
}
void updateMore() {
  char b[128];
  if (st.pi.known()) {
    snprintf(b, sizeof(b), "Raspberry Pi: %.0f C, CPU %.0f %%, Speicher %.0f %%%s", st.pi.temp, st.pi.load, st.pi.memory,
             st.pi.undervoltage == 1 ? ", UNTERSPANNUNG" : "");
    setText(oPi, b);
    setColor(oPi, st.pi.undervoltage == 1 || st.pi.temp >= PI_HOT ? theme->err : st.pi.temp >= PI_WARM ? theme->warn : theme->text);
  } else setText(oPi, "Raspberry Pi: keine Werte");
  snprintf(b, sizeof(b), "Display %s, Drucker %s, Stand %s", st.ip[0] ? st.ip : "-", st.host[0] ? st.host : "-", __DATE__);
  setText(oInfo, b);
}

// ---------------------------------------------------------------
// Bed Mesh
// ---------------------------------------------------------------
constexpr int MESH_PX = 380;
BedMesh mesh;
bool meshWaiting = false;
uint32_t meshSeq = 0;
uint16_t *meshPx = nullptr;
lv_image_dsc_t meshImg = {};
char meshShown[24] = "";
void requestMesh() {
  moonrakerMesh(mesh);
  meshSeq = mesh.seq;
  meshWaiting = mrRequestMesh();
  strlcpy(meshShown, st.meshProfile, sizeof(meshShown));
  rebuild = true;
}
void buildMesh() {
  if (!idle()) return locked("Bed Mesh");
  lv_obj_t *c = card(body, PAD, PAD, 404, 404);
  if (!meshPx) meshPx = (uint16_t *)heap_caps_malloc(MESH_PX * MESH_PX * 2, MALLOC_CAP_SPIRAM);
  const bool show = !meshWaiting && mesh.ok && meshPx;
  char b[48];
  if (show) {
    int w, h;
    meshImageSize(mesh, MESH_PX, w, h);
    meshDraw(mesh, meshPx, w, h);
    lv_image_cache_drop(&meshImg);
    imageDsc(meshImg, meshPx, w, h, false);
    lv_obj_t *img = lv_image_create(c);
    lv_image_set_src(img, &meshImg);
    lv_obj_center(img);
    snprintf(b, sizeof(b), "Profil %s", mesh.profile[0] ? mesh.profile : "-");
    label(body, b, &lv_font_montserrat_18, theme->text, LV_ALIGN_TOP_LEFT, 436, 14, 260);
    snprintf(b, sizeof(b), "Spanne %.3f mm", mesh.hi - mesh.lo);
    label(body, b, &lv_font_montserrat_18, theme->accent, LV_ALIGN_TOP_LEFT, 436, 40, 260);
    snprintf(b, sizeof(b), "%+.3f bis %+.3f", mesh.lo, mesh.hi);
    label(body, b, &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_LEFT, 436, 66, 260);
  } else {
    label(c, meshWaiting ? "Lade Mesh ..." : "Kein Mesh aktiv", &lv_font_montserrat_20, theme->dim, LV_ALIGN_CENTER, 0, 0);
  }
  button(body, "Kalibrieren", 436, 100, 260, 56, Act::MeshCalibrate, 0, theme->accent);
  button(body, "Profil default laden", 436, 165, 260, 56, Act::MeshLoad);
  if (st.meshProfile[0]) {
    button(body, "Mesh ausschalten", 436, 230, 260, 56, Act::MeshClear);
    button(body, "Speichern", 436, 295, 260, 56, Act::MeshSave);
  }
  button(body, LV_SYMBOL_LEFT "  Zurueck", 436, 360, 260, 56, Act::Go, (int)Page::More);
}
void updateMesh() {
  if (meshWaiting) {
    moonrakerMesh(mesh);
    if (mesh.seq != meshSeq) {
      meshWaiting = false;
      rebuild = true;
    }
  } else if (idle() && strcmp(meshShown, st.meshProfile)) requestMesh();   // geladen oder ausgeschaltet
}

// ---------------------------------------------------------------
// Druckerauswahl, über die ganze Breite
// ---------------------------------------------------------------
Discovery disc;
uint32_t discShown = 0;
lv_obj_t *kScan, *kNone, *kCard[MAX_FOUND], *kState[MAX_FOUND], *kTemp[MAX_FOUND];
uint32_t kOpened = 0;
bool samePrinters(const Discovery &a, const Discovery &b) {
  if (a.count != b.count) return false;
  for (int i = 0; i < a.count; i++) {
    if (strcmp(a.items[i].host, b.items[i].host) || strcmp(a.items[i].name, b.items[i].name)) return false;
  }
  return true;
}
const char *foundText(const FoundPrinter &p, char *b, size_t len, uint32_t &c) {
  c = theme->ok;
  switch (p.state) {
    case FoundState::Printing: snprintf(b, len, "druckt, %u %%", p.progress); c = theme->accent; return b;
    case FoundState::Paused: snprintf(b, len, "pausiert, %u %%", p.progress); c = theme->warn; return b;
    case FoundState::Complete: return "fertig";
    case FoundState::Starting: c = theme->warn; return "Klipper startet";
    case FoundState::KlipperError: c = theme->err; return "Fehler";
    case FoundState::KlipperOff: c = theme->dim; return "Klipper aus";
    case FoundState::Locked: c = theme->dim; return "gesperrt";
    case FoundState::Busy: c = theme->accent; return "arbeitet";
    case FoundState::Heating: c = theme->hot; return "heizt auf";
    default: return "bereit";
  }
}
// Zustand und Temperaturen in den vorhandenen Kacheln nachführen
void fillChooser() {
  char b[48];
  for (int i = 0; i < disc.count; i++) {
    const FoundPrinter &p = disc.items[i];
    uint32_t color;
    const char *t = foundText(p, b, sizeof(b), color);
    if (!lv_color_eq(lv_obj_get_style_border_color(kCard[i], LV_PART_MAIN), col(color))) lv_obj_set_style_border_color(kCard[i], col(color), 0);
    setText(kState[i], t);
    setColor(kState[i], color);
    b[0] = '\0';
    if (p.hotend >= 0 && p.bed >= 0) snprintf(b, sizeof(b), "%d / %d C", p.hotend, p.bed);
    setText(kTemp[i], b);
  }
}
void buildChooser() {
  moonrakerDiscovery(disc);
  discShown = disc.seq;
  for (int i = 0; i < disc.count; i++) {
    const FoundPrinter &p = disc.items[i];
    lv_obj_t *c = card(body, PAD + i % 4 * 196, PAD + i / 4 * 166, 186, 156);
    clickable(c, Act::Pick, i);
    kCard[i] = c;
    label(c, p.name, &lv_font_montserrat_20, theme->text, LV_ALIGN_TOP_MID, 0, 18, 170);
    kState[i] = label(c, "", &lv_font_montserrat_18, theme->dim, LV_ALIGN_TOP_MID, 0, 50, 170);
    kTemp[i] = label(c, "", &lv_font_montserrat_16, theme->dim, LV_ALIGN_TOP_MID, 0, 84, 170);
    label(c, p.host, &lv_font_montserrat_14, theme->dim, LV_ALIGN_TOP_MID, 0, 118, 170);
  }
  fillChooser();
  kNone = nullptr;
  if (!disc.count) kNone = label(body, "", &lv_font_montserrat_24, theme->dim, LV_ALIGN_TOP_MID, 0, 140, 600);
  kScan = button(body, "", PAD, 350, 250, 66, Act::Rescan, 0, theme->accent);
  button(body, LV_SYMBOL_WIFI "  WLAN", 274, 350, 250, 66, Act::WifiSetup);
  if (st.hostSet) button(body, LV_SYMBOL_LEFT "  Zurueck", 536, 350, 252, 66, Act::Go, (int)Page::Status);
}
void updateChooser() {
  static Discovery now;
  moonrakerDiscovery(now);
  if (!samePrinters(now, disc)) rebuild = true;   // die Kacheln zeigen bis dahin noch die alte Liste
  else {
    disc = now;
    if (disc.seq != discShown) fillChooser();
    discShown = disc.seq;
  }
  // Direkt nach dem Öffnen hat die Suche noch nicht begonnen
  if (kNone) setText(kNone, now.scanning || millis() - kOpened < 3000 ? "Suche Drucker im Netz ..." : "Kein Drucker gefunden");
  char b[32];
  if (disc.scanning) snprintf(b, sizeof(b), "Suche ... %d %%", disc.scanProgress);
  else strlcpy(b, LV_SYMBOL_REFRESH "  Neu suchen", sizeof(b));
  buttonText(kScan, b);
}

// ---------------------------------------------------------------
// Kamera: nur auf Wunsch, geladen wird nur, solange sie offen ist
// ---------------------------------------------------------------
lv_obj_t *cImg, *cInfo, *cPct;
lv_image_dsc_t cameraImg = {};
bool cameraOn = false, cameraSeen = false;
uint32_t cameraAt = 0;                       // letztes Bild
char cameraShown[sizeof(CameraConfig::url)] = "";

void buildCamera() {
  lv_obj_t *c = box(body, 0, 0, CAMERA_W, CAMERA_H, 0x000000, 0);
  lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(c, onClick, LV_EVENT_CLICKED, (void *)(uintptr_t)((uint32_t)Act::Go << 16 | (uint32_t)Page::Status));
  cImg = lv_image_create(c);
  setHidden(cImg, true);
  cInfo = wrapped(c, "Lade Kamerabild ...", &lv_font_montserrat_20, 0xFFFFFF, LV_ALIGN_CENTER, 0, 0, 560);
  cPct = label(c, "", &lv_font_montserrat_20, 0xFFFFFF, LV_ALIGN_BOTTOM_MID, 0, -10);
  lv_obj_set_style_bg_color(cPct, col(0x000000), 0);
  lv_obj_set_style_bg_opa(cPct, LV_OPA_60, 0);
  lv_obj_set_style_radius(cPct, 8, 0);
  lv_obj_set_style_pad_hor(cPct, 12, 0);
  lv_obj_set_style_pad_ver(cPct, 4, 0);
  strlcpy(cameraShown, st.camera.url, sizeof(cameraShown));
  cameraSeen = false;
  cameraAt = millis();
  cameraOn = true;
  cameraOpen(st.camera, 0);
}
void updateCamera() {
  if (strcmp(cameraShown, st.camera.url)) {   // anderer Drucker oder Kamera ausgetragen
    if (!st.camera.url[0]) page = Page::Status;
    rebuild = true;
    return;
  }
  const bool ok = cameraSeen && millis() - cameraAt < 5000;
  setHidden(cImg, !ok);
  setHidden(cInfo, ok);
  if (!ok) {
    char b[64], e[48];
    cameraError(e, sizeof(e));
    snprintf(b, sizeof(b), "%s", e[0] ? e : "Lade Kamerabild ...");
    setText(cInfo, b);
  }
  char p[16] = "";
  if (active()) snprintf(p, sizeof(p), "%d %%", (int)lroundf(st.progress * 100));
  setText(cPct, p);
  setHidden(cPct, !p[0]);
}
void cameraLoop() {
  if (!cameraOn) return;
  if (page == Page::Camera && (asleep || millis() - lastTouchAt > CAMERA_TIMEOUT_MS)) {
    page = Page::Status;
    rebuild = true;
  }
  if (page != Page::Camera) {
    cameraOn = false;
    cameraClose();
    return;
  }
  const uint16_t *px = rebuild ? nullptr : cameraFrame();
  if (!px) return;
  lv_image_cache_drop(&cameraImg);
  imageDsc(cameraImg, px, CAMERA_W, CAMERA_H, false);
  lv_image_set_src(cImg, &cameraImg);
  lv_obj_invalidate(cImg);
  setHidden(cImg, false);
  setHidden(cInfo, true);
  cameraSeen = true;
  cameraAt = millis();
}

// ---------------------------------------------------------------
// WLAN-Einrichtung
// ---------------------------------------------------------------
void buildSetup() {
  char b[80];
  lv_obj_t *q = lv_qrcode_create(body);
  lv_qrcode_set_size(q, 280);
  lv_qrcode_set_dark_color(q, col(0x000000));
  lv_qrcode_set_light_color(q, col(0xFFFFFF));
  snprintf(b, sizeof(b), "WIFI:T:nopass;S:%s;;", st.apName);
  lv_qrcode_update(q, b, strlen(b));
  lv_obj_set_style_border_color(q, col(0xFFFFFF), 0);
  lv_obj_set_style_border_width(q, 12, 0);
  lv_obj_set_pos(q, 50, 50);
  label(body, "WLAN einrichten", &lv_font_montserrat_28, theme->text, LV_ALIGN_TOP_LEFT, 400, 50);
  label(body, "1. Code mit dem Handy scannen\n    oder mit diesem WLAN verbinden:", &lv_font_montserrat_18, theme->dim, LV_ALIGN_TOP_LEFT, 400, 106);
  label(body, st.apName, &lv_font_montserrat_22, theme->accent, LV_ALIGN_TOP_LEFT, 422, 160);
  label(body, "2. Auf der Seite, die sich oeffnet,\n    dein Heimnetz eintragen.\n    Sonst im Browser 192.168.4.1", &lv_font_montserrat_18, theme->dim, LV_ALIGN_TOP_LEFT, 400, 206);
  if (st.ssid[0]) button(body, "Abbrechen", 400, 310, 260, 66, Act::WifiLeave);
}

// ---------------------------------------------------------------
// Seitenwechsel
// ---------------------------------------------------------------
void go(Page p) {
  if (page == Page::Chooser && p != Page::Chooser && p != Page::Setup && st.hostSet) {
    mrSelectPrinter(st.host, st.port);   // beendet die Suche, sonst ruht die Abfrage
  }
  page = p;
  rebuild = true;
  if (p == Page::Files) requestFiles();
  if (p == Page::Mesh) requestMesh();
}

// Alles, was den Aufbau einer Seite bestimmt
uint32_t pageKey() {
  uint32_t k = (uint32_t)page;
  auto add = [&](uint32_t v) { k = k * 131 + v; };
  // Diese Seiten hängen nicht vom Zustand des Druckers ab
  if (page == Page::Chooser) return 1 + st.hostSet;
  if (page == Page::Camera) return 4;
  if (waitSince && page == Page::Status) return 3;
  add(online());
  add(waitSince != 0);
  add((uint32_t)st.klippy);
  add(active() ? 1 : 0);
  add((uint32_t)st.print);
  add(st.capsLoaded);
  add(st.tools.count);
  add(st.fanCount);
  add(st.hasZTilt | st.hasQgl << 1 | st.hasBedMesh << 2 | st.tools.park << 3);
  add(st.meshProfile[0] != 0);
  add(st.camera.url[0] != 0);
  add(st.hostSet | st.setupMode << 1);
  return k;
}

void buildPage() {
  lv_obj_clean(body);
  sNote = sHot = sBed = sMsg = nullptr;
  for (lv_obj_t *&t : sTool) t = nullptr;
  const bool wide = page == Page::Chooser || page == Page::Setup;
  setHidden(lv_obj_get_parent(navBtn[0]), wide);
  lv_obj_set_pos(body, wide ? 0 : NAV_W, TOP_H);
  lv_obj_set_width(body, wide ? 800 : BODY_W);
  for (int i = 0; i < 5; i++) mark(navBtn[i], (int)page == i || (page == Page::Mesh && i == (int)Page::More) || (page == Page::Camera && i == (int)Page::Status));
  switch (page) {
    case Page::Status: buildStatus(); break;
    case Page::Move: buildMove(); break;
    case Page::Heat: buildHeat(); break;
    case Page::Files: buildFiles(); break;
    case Page::More: buildMore(); break;
    case Page::Mesh: buildMesh(); break;
    case Page::Chooser: buildChooser(); break;
    case Page::Setup: buildSetup(); break;
    case Page::Camera: buildCamera(); break;
  }
  shownKey = pageKey();
  rebuild = false;
}
void updatePage() {
  switch (page) {
    case Page::Status: updateStatus(); break;
    case Page::Move: updateMove(); break;
    case Page::Heat: updateHeat(); break;
    case Page::Files: updateFiles(); break;
    case Page::More: updateMore(); break;
    case Page::Mesh: updateMesh(); break;
    case Page::Chooser: updateChooser(); break;
    case Page::Camera: updateCamera(); break;
    default: break;
  }
}

void updateTop() {
  char b[48], c[16];
  uint32_t color = theme->text;
  stateText(b, sizeof(b), color);
  setText(tState, b);
  setColor(tState, color);
  snprintf(b, sizeof(b), "%s  " LV_SYMBOL_DOWN, page == Page::Chooser ? "Drucker waehlen" : printerName[0] ? printerName : "Kein Drucker");
  setText(tName, b);
  setText(tClock, clockText(time(nullptr), c, sizeof(c), nullptr, 0) ? c : "");
  setColor(tWifi, st.wifiOk ? theme->ok : theme->err);
}

void buildFrame() {
  lv_obj_clean(lv_layer_top());
  dialog = nullptr;
  zText = nullptr;
  lv_obj_t *old = root;
  root = lv_obj_create(nullptr);
  lv_obj_remove_style_all(root);
  lv_obj_set_style_bg_color(root, col(theme->bg), 0);
  lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
  lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *top = box(root, 0, 0, 800, TOP_H, theme->node, 0);
  lv_obj_t *name = box(top, 0, 0, 330, TOP_H, theme->node, 0);
  clickable(name, Act::Chooser);
  tName = label(name, "", &lv_font_montserrat_20, theme->text, LV_ALIGN_LEFT_MID, 18, 0, 300);
  tState = label(top, "", &lv_font_montserrat_20, theme->text, LV_ALIGN_CENTER, 80, 0, 300);
  tClock = label(top, "", &lv_font_montserrat_20, theme->text, LV_ALIGN_RIGHT_MID, -76, 0);
  tWifi = label(top, LV_SYMBOL_WIFI, &lv_font_montserrat_18, theme->dim, LV_ALIGN_RIGHT_MID, -148, 0);
  lv_obj_t *off = box(top, 738, 0, 62, TOP_H, theme->node, 0);
  clickable(off, Act::PowerOff);
  label(off, LV_SYMBOL_POWER, &lv_font_montserrat_24, theme->warn, LV_ALIGN_CENTER, 0, 0);

  lv_obj_t *nav = box(root, 0, TOP_H, NAV_W, BODY_H, theme->bg, 0);
  static const char *const names[] = {LV_SYMBOL_HOME "\nStatus", LV_SYMBOL_GPS "\nAchsen", LV_SYMBOL_TINT "\nHeizen",
                                      LV_SYMBOL_DIRECTORY "\nDateien", LV_SYMBOL_SETTINGS "\nMehr"};
  for (int i = 0; i < 5; i++) navBtn[i] = button(nav, names[i], 8, 12 + i * 67, NAV_W - 8, 60, Act::Go, i, 0, &lv_font_montserrat_14);
  lv_obj_t *stop = button(nav, LV_SYMBOL_WARNING "\nNot-Aus", 8, 347, NAV_W - 8, 69, Act::EmergencyStop, 0, theme->err, &lv_font_montserrat_14);
  lv_obj_set_style_bg_color(stop, col(theme->err), 0);
  lv_obj_set_style_text_color(lv_obj_get_child(stop, 0), col(0xFFFFFF), 0);

  body = box(root, NAV_W, TOP_H, BODY_W, BODY_H, theme->bg, 0);

  toastBox = card(lv_layer_top(), 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_border_width(toastBox, 2, 0);
  lv_obj_set_style_pad_all(toastBox, 16, 0);
  lv_obj_align(toastBox, LV_ALIGN_BOTTOM_MID, 0, -20);
  toastLbl = label(toastBox, "", &lv_font_montserrat_18, theme->text, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_max_width(toastLbl, 620, 0);
  lv_obj_set_style_text_align(toastLbl, LV_TEXT_ALIGN_CENTER, 0);
  setHidden(toastBox, true);
  toastUntil = 0;

  lv_screen_load(root);
  if (old) lv_obj_delete_async(old);
  rebuild = true;
}

// ---------------------------------------------------------------
// Befehle
// ---------------------------------------------------------------
// Extruderfahrt in Stücken bis max_extrude_only_distance
void addExtrude(char *g, size_t len, float length, int feed) {
  float rest = fabsf(length);
  char line[32];
  while (rest > 0.0005f) {
    const float part = std::min(rest, std::max(st.extrudeChunk, 1.0f));
    snprintf(line, sizeof(line), "\nG1 E%g F%d", length < 0 ? -part : part, feed);
    strlcat(g, line, len);
    rest -= part;
  }
}
void filamentScript(bool load, char *g, size_t len) {
  if (load ? st.hasLoadMacro : st.hasUnloadMacro) {
    snprintf(g, len, "M109 S%d\n%s TEMP=%d", filamentTemp, load ? "LOAD_FILAMENT" : "UNLOAD_FILAMENT", filamentTemp);
    if (st.tools.count > 1 && st.toolActive >= 0) {   // manche Makros verlangen es
      char t[12];
      snprintf(t, sizeof(t), " TOOL=%d", st.toolActive);
      strlcat(g, t, len);
    }
    return;
  }
  snprintf(g, len, "SAVE_GCODE_STATE NAME=tab_fil\nM109 S%d\nM83", filamentTemp);
  if (load) {
    addExtrude(g, len, 50, 1200);
    addExtrude(g, len, 30, 300);
  } else {
    addExtrude(g, len, 5, 300);   // Spitze kurz anschmelzen
    addExtrude(g, len, -60, 1200);
  }
  strlcat(g, "\nRESTORE_GCODE_STATE NAME=tab_fil", len);
}

bool needsHead(Act a) {
  switch (a) {
    case Act::Home: case Act::Jog: case Act::ZTilt: case Act::Qgl: case Act::MotorsOff: case Act::Tool: case Act::Park:
    case Act::MeshCalibrate: case Act::Preheat: case Act::FilLoad: case Act::FilUnload: case Act::File: return true;
    default: return false;
  }
}
// Darf der Befehl jetzt laufen? Sonst sagt eine Meldung, warum nicht.
bool allowed(Act a) {
  if (needsHead(a)) {
    if (!idle()) { toast(active() ? "Waehrend des Drucks gesperrt" : "Drucker nicht bereit", theme->warn); return false; }
    if (toolBusy) { toast("Werkzeugwechsel laeuft", theme->warn); return false; }
  }
  const bool heats = a == Act::Preheat || a == Act::Hotend || a == Act::FilLoad || a == Act::FilUnload;
  if (heats && st.tools.count > 1 && st.toolActive == TOOL_NONE) { toast("Kein Werkzeug am Kopf", theme->warn); return false; }
  return true;
}

void jog(int arg) {
  const int axis = abs(arg) - 1;
  const char name = "XYZ"[axis];
  if (!homed((char)(name + 32))) return toast("Erst Homing ausfuehren", theme->warn);
  const float d = JOG_STEPS[jogStep] * (arg < 0 ? -1 : 1);
  char g[80];
  snprintf(g, sizeof(g), "SAVE_GCODE_STATE NAME=tab_jog\nG91\nG1 %c%g F%d\nRESTORE_GCODE_STATE NAME=tab_jog", name, d,
           axis == 2 ? JOG_FEED_Z : JOG_FEED_XY);
  if (!mrGcode(g)) sent(false);
}

void run(Act a, int arg) {
  char g[160], t[96];
  if (!allowed(a)) return;
  switch (a) {
    case Act::None: return;
    case Act::Go: go((Page)arg); return;
    case Act::Chooser:
      if (st.setupMode || page == Page::Chooser) return;
      if (!st.wifiOk) return toast("Erst mit dem WLAN verbinden", theme->warn);
      if (!mrChooser(false)) return sent(false);
      kOpened = millis();
      go(Page::Chooser);
      return;
    case Act::Rescan: if (!mrChooser(true)) sent(false); return;
    case Act::Pick: {
      if (arg >= disc.count) return;
      const FoundPrinter &p = disc.items[arg];
      if (p.state == FoundState::Locked) return toast("Kein Zugriff: Display in trusted_clients eintragen", theme->err, 4000);
      if (!mrSelectPrinter(p.host, p.port)) return sent(false);
      strlcpy(printerName, p.name, sizeof(printerName));
      strlcpy(printerHost, p.host, sizeof(printerHost));
      pickedAt = millis() | 1;
      prefs.putString("name", printerName);
      prefs.putString("nhost", printerHost);
      toolBusy = false;
      lostSince = 0;
      waitSince = pickedAt;
      forget(st);
      page = Page::Status;
      rebuild = true;
      return;
    }
    case Act::WifiSetup:
      return ask(a, 0, "WLAN einrichten?", "Das Display trennt sich vom Netz und oeffnet ein eigenes WLAN fuer die Einrichtung.", "Einrichten", false);
    case Act::WifiLeave: ESP.restart(); return;

    case Act::Pause: sent(mrPause(), "Pausiere ...", theme->warn); return;
    case Act::Resume: sent(mrResume(), "Setze fort ..."); return;
    case Act::Cancel: return ask(a, 0, "Druck abbrechen?", baseName(st.filename), "Ja, abbrechen", true);
    case Act::EmergencyStop:
      if (!online()) return toast("Keine Verbindung zum Drucker", theme->err);
      return ask(a, 0, "Not-Aus?", "Klipper stoppt sofort. Danach ist ein Firmware-Neustart noetig.", "NOT-AUS", true);
    case Act::FirmwareRestart: return ask(a, 0, "Firmware neu starten?", "Klipper und die Steuerung des Druckers starten neu.", "Neu starten", false);
    case Act::KlipperRestart: return ask(a, 0, "Klipper neu starten?", "Zum Beispiel nach einer Aenderung an der printer.cfg.", "Neu starten", false);
    case Act::HostReboot: return ask(a, 0, "Raspberry Pi neu starten?", "Der Rechner des Druckers startet neu.", "Neu starten", true);
    case Act::HostShutdown: return ask(a, 0, "Raspberry Pi ausschalten?", "Wieder an geht er nur ueber den Stromstecker.", "Ausschalten", true);

    case Act::Hotend: openValue(a, 0, "Hotend", "C", (int)st.hotendTarget, 0, st.maxHotend, 1, 10); return;
    case Act::Bed: openValue(a, 0, "Bett", "C", (int)st.bedTarget, 0, st.maxBed, 1, 10); return;
    case Act::Speed: openValue(a, 0, "Tempo", "%", (int)lroundf(st.speedFactor * 100), 10, 300, 1, 10); return;
    case Act::Flow: openValue(a, 0, "Flussrate", "%", (int)lroundf(st.extrudeFactor * 100), 50, 150, 1, 5); return;
    case Act::Fan:
      openValue(a, arg, arg < 0 ? "Bauteilluefter" : st.fanNames[arg], "%", (int)lroundf((arg < 0 ? st.fanSpeed : st.fanSpeeds[arg]) * 100), 0, 100, 5, 20);
      return;
    case Act::FilTemp: openValue(a, 0, "Filament-Temperatur", "C", filamentTemp, st.minExtrude, st.maxHotend, 1, 10); return;
    case Act::Preheat:
      snprintf(g, sizeof(g), "M104 S%d\nSET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=%d", arg ? PREHEAT_PETG_HOTEND : PREHEAT_PLA_HOTEND,
               arg ? PREHEAT_PETG_BED : PREHEAT_PLA_BED);
      sent(mrGcode(g), arg ? "Heizt fuer PETG" : "Heizt fuer PLA", theme->hot);
      return;
    case Act::Cooldown:
      if (!idle()) return toast("Waehrend des Drucks gesperrt", theme->warn);
      sent(mrGcode("TURN_OFF_HEATERS"), "Heizung aus");
      return;

    case Act::ZOffset: openZOffset(); return;
    case Act::ZStep:
      if (!ready()) return;
      snprintf(g, sizeof(g), "SET_GCODE_OFFSET Z_ADJUST=%.3f%s", arg / 1000.0f, homed('z') ? " MOVE=1" : "");
      if (!mrGcode(g)) return sent(false);
      zShown += arg / 1000.0f;
      zSentAt = millis();
      snprintf(t, sizeof(t), "%+.3f", zShown);
      setText(zText, t);
      return;
    case Act::ZReset:
      if (!ready()) return;
      snprintf(g, sizeof(g), "SET_GCODE_OFFSET Z=0%s", homed('z') ? " MOVE=1" : "");
      if (!mrGcode(g)) return sent(false);
      zShown = 0;
      zSentAt = millis();
      setText(zText, "+0.000");
      return;
    case Act::ZSave: return ask(a, 0, "Z-Offset speichern?", "SAVE_CONFIG: Klipper startet neu.", "Speichern", false);

    case Act::Home: {
      static const char *const cmds[] = {"G28", "G28 X Y", "G28 X", "G28 Y", "G28 Z"};
      sent(mrGcode(cmds[constrain(arg, 0, 4)]), "Homing");
      return;
    }
    case Act::Jog: jog(arg); return;
    case Act::JogStep:
      jogStep = arg;
      for (int i = 0; i < 4; i++) mark(mStep[i], i == jogStep);
      return;
    case Act::ZTilt: return ask(a, 0, "Z-Tilt ausfuehren?", "Der Druckkopf faehrt, das Bett wird ausgerichtet.", "Starten", false);
    case Act::Qgl: return ask(a, 0, "Portal ausrichten?", "Der Druckkopf faehrt (Quad Gantry Level).", "Starten", false);
    case Act::MotorsOff: sent(mrGcode("M84"), "Motoren aus"); return;
    case Act::Tool:
      if (arg == st.toolActive) return toast("Ist schon am Kopf", theme->ok, 1500);
      snprintf(t, sizeof(t), "Zu T%d wechseln?", arg);
      return ask(a, arg, t, st.tools.macros && !allHomed() ? "Der Druckkopf faehrt, vorher eventuell Homing." : "Der Druckkopf faehrt.", "Wechseln", false);
    case Act::Park: return ask(a, 0, "Werkzeug parken?", "Der Druckkopf faehrt.", "Parken", false);
    case Act::FilLoad:
    case Act::FilUnload:
      snprintf(t, sizeof(t), "Das Hotend heizt auf %d C, danach laeuft der Extruder.", filamentTemp);
      return ask(a, 0, a == Act::FilLoad ? "Filament laden?" : "Filament entladen?", t, "Starten", false);

    case Act::File:
      if (arg >= files.count) return;
      strlcpy(askFile, files.paths[arg], sizeof(askFile));
      return ask(a, 0, "Drucken?", baseName(askFile), "Drucken", false);
    case Act::FilePage: {
      const int p = constrain(filePage + arg, 0, filePages() - 1);
      if (p != filePage) { filePage = p; rebuild = true; }
      return;
    }
    case Act::FileRefresh: requestFiles(); return;

    case Act::MeshCalibrate: return ask(a, 0, "Bett vermessen?", "Der Druckkopf faehrt und tastet das Bett ab.", "Starten", false);
    case Act::MeshLoad: sent(mrGcode("BED_MESH_PROFILE LOAD=default"), "Profil geladen"); return;
    case Act::MeshClear: sent(mrGcode("BED_MESH_CLEAR"), "Mesh ausgeschaltet"); return;
    case Act::MeshSave: return ask(a, 0, "Mesh speichern?", "SAVE_CONFIG: Klipper startet neu.", "Speichern", false);

    case Act::Picture: openPicture(); return;
    case Act::Leds: openValue(a, 0, "Statuslicht", "%", ledLevel, 0, 100, 5, 20); return;
    case Act::LedTest: openLedTest(); return;
    case Act::Sleep: {
      static const int opts[] = {0, 1, 2, 5, 10, 30};
      int i = 0;
      while (i < 6 && opts[i] != sleepMin) i++;
      sleepMin = opts[(i + 1) % 6];
      prefs.putInt("sleep", sleepMin);
      rebuild = true;
      return;
    }
    case Act::PowerOff:
      return ask(a, 0, "Tablet ausschalten?", active() ? "Der Druck laeuft weiter. Einschalten: Knopf der Powerbank, am Netzteil Bildschirm antippen."
                                                       : "Einschalten: Knopf der Powerbank, am Netzteil Bildschirm antippen.", "Ausschalten", false);
    case Act::DeepSleep:
      if (!sleepMin) return toast("Erst \"Bild aus nach\" einstellen", theme->warn);
      deepSleep = !deepSleep;
      prefs.putInt("deep", deepSleep);
      toast(deepSleep ? "WLAN und Licht gehen mit aus" : "Nur das Bild geht aus", theme->accent);
      rebuild = true;
      return;
    case Act::ThemeNext:
      themeSel = (themeSel + 1) % THEME_COUNT;
      theme = &THEMES[themeSel];
      prefs.putInt("theme", themeSel);
      buildFrame();
      return;
  }
}

void confirmed() {
  char g[256];
  const Act a = askAct;
  askAct = Act::None;
  if (!allowed(a)) return;   // inzwischen kann ein Druck laufen
  const bool restarts = a == Act::ZSave || a == Act::MeshSave || a == Act::KlipperRestart || a == Act::FirmwareRestart ||
                        a == Act::HostReboot || a == Act::HostShutdown;
  // Ein stehender Drucker darf immer neu starten, ein druckender nie
  if (restarts && active()) return toast("Waehrend des Drucks gesperrt", theme->warn);
  const char *home = allHomed() ? "" : "G28\n";
  switch (a) {
    case Act::WifiSetup: sent(mrWifiSetup(), "Oeffne Einrichtungs-WLAN ..."); return;
    case Act::Cancel: sent(mrCancel(), "Druck wird abgebrochen", theme->warn); return;
    case Act::PowerOff: switchedOff = true; return;
    case Act::EmergencyStop: sent(mrEmergencyStop(), "NOT-AUS ausgeloest", theme->err); return;
    case Act::FirmwareRestart: sent(mrFirmwareRestart(), "Firmware startet neu", theme->warn); return;
    case Act::KlipperRestart: sent(mrPost("/printer/restart", "Klipper-Neustart"), "Klipper startet neu", theme->warn); return;
    case Act::HostReboot: sent(mrPost("/machine/reboot", "Pi-Neustart"), "Raspberry Pi startet neu", theme->warn); return;
    case Act::HostShutdown: sent(mrPost("/machine/shutdown", "Herunterfahren"), "Raspberry Pi faehrt herunter", theme->warn); return;
    case Act::File:
      sent(mrStartPrint(askFile), "Druck startet");
      go(Page::Status);
      return;
    case Act::Tool:
    case Act::Park:
      if (a == Act::Tool) toolSelectCommand(st.tools, askArg, g, sizeof(g));
      else strlcpy(g, "PARK_TOOL", sizeof(g));
      if (!mrGcode(g)) return sent(false);
      if (st.toolActive != TOOL_UNKNOWN) {
        toolBusy = true;
        toolWanted = a == Act::Park ? TOOL_NONE : askArg;
        toolSince = millis();
      }
      return;
    case Act::FilLoad:
    case Act::FilUnload:
      filamentScript(a == Act::FilLoad, g, sizeof(g));
      sent(mrGcode(g), a == Act::FilLoad ? "Heizt auf, laedt dann" : "Heizt auf, entlaedt dann", theme->hot);
      return;
    case Act::ZTilt: snprintf(g, sizeof(g), "%sZ_TILT_ADJUST\nG28 Z", home); break;
    case Act::Qgl: snprintf(g, sizeof(g), "%sQUAD_GANTRY_LEVEL\nG28 Z", home); break;
    case Act::MeshCalibrate: snprintf(g, sizeof(g), "%sBED_MESH_CALIBRATE", home); break;
    case Act::MeshSave:
      snprintf(g, sizeof(g), "BED_MESH_PROFILE SAVE=%s\nSAVE_CONFIG", st.meshProfile[0] ? st.meshProfile : "default");
      break;
    case Act::ZSave: snprintf(g, sizeof(g), "%s\nSAVE_CONFIG", st.zProbe ? "Z_OFFSET_APPLY_PROBE" : "Z_OFFSET_APPLY_ENDSTOP"); break;
    default: return;
  }
  sent(mrGcode(g));
}

void trackTool() {
  if (!toolBusy) return;
  char b[40];
  if (!ready()) toolBusy = false;
  else if (st.toolActive == toolWanted) {
    toolBusy = false;
    if (toolWanted == TOOL_NONE) strlcpy(b, "Werkzeug geparkt", sizeof(b));
    else snprintf(b, sizeof(b), "T%d ist am Kopf", toolWanted);
    toast(b, theme->ok);
  } else if (millis() - toolSince > TOOL_CHANGE_MS) {
    toolBusy = false;
    toast("Wechsel nicht bestaetigt: Kopf pruefen", theme->err, 6000);
  }
}

}  // namespace

int uiTheme() { return themeSel; }
const char *uiPrinterName() { return printerName; }
int uiLedLevel() { return ledLevel; }
bool uiLightTest(uint32_t &ms) {
  ms = millis() - ledTestAt;
  return ledTest;
}

void uiBegin() {
  prefs.begin("tablet", false);
  themeSel = constrain(prefs.getInt("theme", DEFAULT_THEME), 0, THEME_COUNT - 1);
  theme = &THEMES[themeSel];
  brightness = constrain(prefs.getInt("bright", DISPLAY_BRIGHTNESS), 5, 100);
  contrast = constrain(prefs.getInt("contrast", DISPLAY_CONTRAST), 50, 300);
  saturation = constrain(prefs.getInt("satur", DISPLAY_SATURATION), 0, 400);
  ledLevel = constrain(prefs.getInt("leds", LED_BRIGHTNESS), 0, 100);
  sleepMin = constrain(prefs.getInt("sleep", SLEEP_MINUTES), 0, 60);
  deepSleep = prefs.getInt("deep", DEEP_SLEEP);
  swallow = true;                        // der Finger, der geweckt hat, soll nichts auslösen
  strlcpy(printerName, prefs.getString("name", "").c_str(), sizeof(printerName));
  strlcpy(printerHost, prefs.getString("nhost", "").c_str(), sizeof(printerHost));
  buildFrame();
  boardSetColors(contrast, saturation);
  buildPage();
  updateTop();
  updatePage();
  lv_refr_now(nullptr);
  boardSetBrightness(brightness);
  lastTouchAt = millis();
}

bool uiTouch(bool down) {
  if (!down) {
    swallow = false;
    return false;
  }
  lastTouchAt = millis();
  if (asleep) {   // erste Berührung weckt nur
    asleep = false;
    swallow = true;
    boardSetBrightness(brightness);
  }
  return !swallow;
}

bool uiWantsSleep() {
  const uint32_t now = millis();
  if (switchedOff) return true;
  if (!asleep || !deepSleep || st.setupMode || now - asleepAt < 60000) return false;
  // Fällt nur das WLAN aus, kann der Druck noch laufen: dann länger warten
  return !workAt || now - workAt > (st.apiOk ? 60000UL : 600000UL);
}

void uiUpdate(const PrinterStatus &status) {
  const bool first = !haveStatus;
  const bool wasOnline = online();
  const PrintState before = st.print;
  PrinterStatus next = status;
  // Der Netzwerk-Task meldet kurz noch den alten Drucker und lädt dann den neuen
  if (waitSince && ((next.complete && !strcmp(next.host, printerHost)) || millis() - waitSince > 5000)) waitSince = 0;
  if (waitSince) forget(next);
  // Kurze Aussetzer nicht zeigen, sonst springt die Seite hin und her
  if (!first && next.wifiOk && next.hostSet && !next.apiOk && wasOnline && !strcmp(next.host, st.host)) {
    if (!lostSince) lostSince = millis() ? millis() : 1;
    if (millis() - lostSince < LOST_MS) next = st;
  } else lostSince = 0;
  st = next;
  haveStatus = true;
  if (first) lastErrorSeq = status.errorSeq;
  if (status.errorSeq != lastErrorSeq) {
    lastErrorSeq = status.errorSeq;
    toolBusy = false;
    toast(status.lastError, theme->err, 5000);
  }
  if (!strcmp(printerHost, st.host) || millis() - pickedAt > 5000) pickedAt = 0;
  if (st.hostSet && !pickedAt && strcmp(printerHost, st.host)) {   // z. B. Adresse aus config.h
    strlcpy(printerHost, st.host, sizeof(printerHost));
    strlcpy(printerName, st.host, sizeof(printerName));
    for (int i = 0; i < disc.count; i++) {
      if (!strcmp(disc.items[i].host, st.host)) strlcpy(printerName, disc.items[i].name, sizeof(printerName));
    }
  }
  trackTool();
  if (st.apiOk && (st.print == PrintState::Printing || st.print == PrintState::Paused || st.busy || st.hotendTarget > 0 ||
                   st.bedTarget > 0 || st.klippy == KlippyState::Shutdown || st.klippy == KlippyState::Error)) workAt = millis();
  // Druck zu Ende oder angehalten: Bild kurz an
  if (asleep && before == PrintState::Printing && st.print != before && ready()) {
    asleep = false;
    lastTouchAt = millis();
    boardSetBrightness(brightness);
  }

  static bool offered = false;
  if (st.setupMode && page != Page::Setup) {
    closeDialog();
    page = Page::Setup;
    rebuild = true;
  } else if (!st.setupMode && page == Page::Setup) {
    page = Page::Status;
    rebuild = true;
  } else if (st.wifiOk && !st.hostSet && !offered && page == Page::Status) {   // erster Start
    offered = true;
    run(Act::Chooser, 0);
  }

  // Den Z-Offset nachführen, falls ihn jemand anders ändert
  if (zText && millis() - zSentAt > 3000 && fabsf(zShown - st.zOffset) > 0.0005f) {
    char b[16];
    zShown = st.zOffset;
    snprintf(b, sizeof(b), "%+.3f", zShown);
    setText(zText, b);
  }
  if (rebuild || pageKey() != shownKey) buildPage();
  updatePage();
  updateTop();
}

void uiLoop() {
  const uint32_t now = millis();
  cameraLoop();
  if (ledTest && dialog) {
    if (now - lastTouchAt > LED_TEST_MS) closeDialog();
    else showLedTest();
  }
  static uint32_t colorsAt = 0;
  if (colorsDirty && now - colorsAt > 200) {
    colorsDirty = false;
    colorsAt = now;
    boardSetColors(contrast, saturation);
  }
  if (rebuild && haveStatus) {   // nicht erst bei der nächsten Abfrage
    buildPage();
    updatePage();
    updateTop();
  }
  if (toastUntil && (int32_t)(now - toastUntil) > 0) {
    setHidden(toastBox, true);
    toastUntil = 0;
  }
  if (!asleep && sleepMin && now - lastTouchAt > sleepMin * 60000UL && page != Page::Setup) {
    asleep = true;
    asleepAt = now;
    closeDialog();
    boardSetBrightness(0);
  }
}

#if NET_DEBUG
// Jede Seite dreimal zeichnen: Aufbau der Objekte und Ausgabe in Millisekunden
void uiBench() {
  const Page was = page;
  float all = 0;
  for (const Page p : {Page::Status, Page::Move, Page::Heat, Page::Files, Page::More}) {
    float make = 0, draw = 0;
    for (int i = 0; i < 3; i++) {
      page = p;
      const uint32_t a = micros();
      buildPage();
      updatePage();
      updateTop();
      const uint32_t b = micros();
      lv_refr_now(nullptr);
      make += (b - a) / 3000.0f;
      draw += (micros() - b) / 3000.0f;
    }
    all += make + draw;
    Serial.printf("  Seite %d: Aufbau %.1f, Zeichnen %.1f ms\n", (int)p, make, draw);
  }
  lv_obj_invalidate(lv_screen_active());
  const uint32_t a = micros();
  lv_refr_now(nullptr);
  Serial.printf("  ganzes Bild %.1f ms, Seitenwechsel im Mittel %.1f ms\n", (micros() - a) / 1000.0f, all / 5);
  page = was;
  rebuild = true;
}
#endif
