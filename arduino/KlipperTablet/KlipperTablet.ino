// KlipperTablet – Touch-Bedienung für Klipper/Moonraker
// Hardware: Elecrow CrowPanel 7.0" Basic (DIS08070H V3.0, ESP32-S3, 800x480)
//
// Netzwerk, Druckersuche, Bed Mesh und Themen kommen aus ../KlipperKnob (Verweise).
// Einstellungen stehen in config.h.

#include "config.h"
#include "Board70.h"
#include "Sleep70.h"
#include "Moonraker.h"
#include "StatusLight.h"
#include "Ui.h"
#include <WiFi.h>
#include <esp_wifi.h>

void boardSetBrightness(int percent) { boardBacklight(percent); }
void boardSetColors(int contrast, int saturation) {
  boardColorsSet(contrast, saturation);
  lv_obj_invalidate(lv_screen_active());
  lv_obj_invalidate(lv_layer_top());
}

bool boardTouchFilter(bool down) {
  static bool was = false;
  if (TOUCH_DEBUG && down != was) Serial.printf("TOUCH %d bei %d,%d\n", down, boardTouchX, boardTouchY);
  was = down;
  return uiTouch(down);
}

static void lightLoop(const PrinterStatus &st, bool off = false) {
  static bool ready = rmtInit(LED_PIN, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_4, 10000000);
  static const uint8_t segment[LED_COUNT / 2] = LED_SEGMENTS;
  static rmt_data_t data[LED_COUNT * 24];
  static LedColor shown[LIGHT_SEGMENTS];
  static uint32_t at = 0, sentAt = 0;
  const uint32_t now = millis();
  if (!ready || (!off && now - at < 40)) return;
  at = now;
  LedColor c[LIGHT_SEGMENTS];
  uint32_t testMs;
  if (!off && uiLightTest(testMs)) lightTest(testMs, LED_MAX_MA, LED_COUNT, c);
  else lightSegments(st, THEMES[uiTheme()], off ? 0 : uiLedLevel(), LED_MAX_MA, LED_COUNT, now, c);
  bool same = true;
  for (int i = 0; i < LIGHT_SEGMENTS; i++) same &= c[i] == shown[i];
  if (same && !off && now - sentAt < 2000) return;   // alle 2 s auffrischen, falls etwas gestört wurde
  sentAt = now;
  for (int i = 0; i < LIGHT_SEGMENTS; i++) shown[i] = c[i];
  for (int i = 0; i < LED_COUNT * 24; i++) {
    const LedColor &p = c[segment[i / 48]];
    const uint32_t grb = ((uint32_t)p.g << 16) | ((uint32_t)p.r << 8) | p.b;
    const bool one = (grb >> (23 - i % 24)) & 1;
    data[i].level0 = 1;
    data[i].duration0 = one ? 8 : 4;         // je 0,1 us
    data[i].level1 = 0;
    data[i].duration1 = one ? 4 : 8;
  }
  rmtWrite(LED_PIN, data, LED_COUNT * 24, 20);
}

#if NET_DEBUG
// Testbefehle, je eine Zeile: p16 = Bildtakt in MHz, d20 = Treiberstärke Takt 2, Daten 0,
// m = Zeichnen messen, b0..b100 = Beleuchtung, t8..t78 = Sendeleistung in 0,25 dBm, s1/s0 = Bildausgabe aus/an
static void debugLoop() {
  static uint32_t at = 0;
  if (Serial.available()) {
    Serial.setTimeout(50);
    const String c = Serial.readStringUntil('\n');
    const int v = c.substring(1).toInt();
    switch (c[0]) {
      case 'p': esp_lcd_rgb_panel_set_pclk(boardPanel, v * 1000000); break;
      case 'd': boardDrive(constrain(v / 10, 0, 3), constrain(v % 10, 0, 3)); break;
      case 'b': boardBacklight(v); break;
      case 't': esp_wifi_set_max_tx_power(v); break;
      case 's': for (int pin : LCD_DATA) gpio_set_direction((gpio_num_t)pin, v ? GPIO_MODE_INPUT : GPIO_MODE_OUTPUT); break;
      case 'c': mrChooser(v); break;                         // c0 = Auswahl, c1 = neu suchen
      case 'r': { const PrinterStatus s = moonrakerStatus(); mrSelectPrinter(s.host, s.port); break; }   // zurück
      case 'm': uiBench(); break;
      case 'z': lightLoop(moonrakerStatus(), true); boardSleep(); break;
      default: break;
    }
    Serial.printf("TEST %s\n", c.c_str());
  }
  if (millis() - at < 2000) return;
  at = millis();
  static Discovery d;
  moonrakerDiscovery(d);
  wifi_ps_type_t ps = WIFI_PS_NONE;
  esp_wifi_get_ps(&ps);
  Serial.printf("NETZ rssi %d kanal %d ps %d ip %s frei %u kleinster %u block %u suche %d/%d drucker %d\n", WiFi.RSSI(), WiFi.channel(), ps,
                WiFi.localIP().toString().c_str(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                d.scanning, d.scanProgress, d.count);
  for (int i = 0; i < d.count; i++) Serial.printf("  %s = %s\n", d.items[i].host, d.items[i].name);
}
#endif

void setup() {
  Serial.begin(115200);
  if (NET_DEBUG) Serial.printf("Startgrund %d\n", esp_reset_reason());
  boardSleepUntilTouch();
  boardBegin();
  uiBegin();
  moonrakerBegin();
  Serial.printf("KlipperTablet bereit, intern frei %u, PSRAM frei %u\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void loop() {
  static PrinterStatus st;
  static uint32_t lastStatus = 0;
  if (millis() - lastStatus >= 200) {
    lastStatus = millis();
    st = moonrakerStatus();
    uiUpdate(st);
  }
  uiLoop();
  if (uiWantsSleep()) {
    lightLoop(st, true);                 // die LEDs behalten sonst ihre Farbe
    boardSleep();
  }
#if NET_DEBUG
  debugLoop();
#endif
  lightLoop(st);
  lv_timer_handler();
  delay(3);
}
