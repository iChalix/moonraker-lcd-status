#pragma once
// Hardware des Elecrow CrowPanel 7.0" Basic (DIS08070H V3.0, ESP32-S3, 800x480).
// Pins und Zeiten stammen aus Elecrows Beispiel example/V3.0/Arduino/Course/LVGL_Arduino7.0.
// Nur aus KlipperTablet.ino einbinden: die Objekte sind static.

#include <Arduino.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include "config.h"
#include "ColorAdjust.h"

static constexpr int SCREEN_W = 800, SCREEN_H = 480;
static constexpr int BACKLIGHT_PIN = 2;
static constexpr int I2C_SDA_PIN = 19, I2C_SCL_PIN = 20;
static constexpr uint8_t EXPANDER = 0x18;   // PCA9557: IO0 = Touch-Reset, IO1 = Touch-INT

// Reihenfolge der Datenleitungen: Blau 0-4, Grün 0-5, Rot 0-4
static constexpr int LCD_DATA[16] = {15, 7, 6, 5, 4, 9, 46, 3, 8, 16, 1, 14, 21, 47, 48, 45};
static constexpr int LCD_DE = 41, LCD_VSYNC = 40, LCD_HSYNC = 39, LCD_PCLK = 0;

static esp_lcd_panel_handle_t boardPanel = nullptr;
static uint16_t *boardFb = nullptr;       // Bildspeicher im PSRAM

// Treiberstärke, 0 (schwach) bis 3. Steile Flanken stören das WLAN, siehe config.h.
inline void boardDrive(int clock, int data) {
  for (int pin : LCD_DATA) gpio_set_drive_capability((gpio_num_t)pin, (gpio_drive_cap_t)data);
  for (int pin : {LCD_DE, LCD_VSYNC, LCD_HSYNC, LCD_PCLK}) gpio_set_drive_capability((gpio_num_t)pin, (gpio_drive_cap_t)clock);
}

inline bool boardPanelBegin() {
  esp_lcd_rgb_panel_config_t c = {};
  c.clk_src = LCD_CLK_SRC_DEFAULT;
  c.timings.pclk_hz = LCD_PCLK_HZ;
  c.timings.h_res = SCREEN_W;
  c.timings.v_res = SCREEN_H;
  c.timings.hsync_front_porch = 40;
  c.timings.hsync_pulse_width = 48;
  c.timings.hsync_back_porch = 40;
  c.timings.vsync_front_porch = 1;
  c.timings.vsync_pulse_width = 31;
  c.timings.vsync_back_porch = 13;
  c.timings.flags.hsync_idle_low = 1;
  c.timings.flags.vsync_idle_low = 1;
  c.timings.flags.pclk_active_neg = 1;
  c.data_width = 16;
  c.bits_per_pixel = 16;
  c.num_fbs = 1;
  // Zwischenpuffer im internen Speicher, sonst verrutscht das Bild, sobald WLAN
  // und Zeichnen gleichzeitig auf das PSRAM zugreifen.
  c.bounce_buffer_size_px = SCREEN_W * 10;
  c.dma_burst_size = 64;
  c.hsync_gpio_num = LCD_HSYNC;
  c.vsync_gpio_num = LCD_VSYNC;
  c.de_gpio_num = LCD_DE;
  c.pclk_gpio_num = LCD_PCLK;
  c.disp_gpio_num = -1;
  for (int i = 0; i < 16; i++) c.data_gpio_nums[i] = LCD_DATA[i];
  c.flags.fb_in_psram = 1;
  if (esp_lcd_new_rgb_panel(&c, &boardPanel) != ESP_OK) return false;
  boardDrive(LCD_DRIVE_CLOCK, LCD_DRIVE_DATA);
  esp_lcd_panel_reset(boardPanel);
  esp_lcd_panel_init(boardPanel);
  void *fb = nullptr;
  esp_lcd_rgb_panel_get_frame_buffer(boardPanel, 1, &fb);
  boardFb = (uint16_t *)fb;
  return boardFb != nullptr;
}

static uint8_t boardTouchAddr = 0;   // GT911, 0 = nicht gefunden
static bool boardTouchDown = false;
static int16_t boardTouchX = 0, boardTouchY = 0;
bool boardTouchFilter(bool down);     // in KlipperTablet.ino: weckt das Display

static uint16_t *boardColors = nullptr;   // Farbtabelle, nullptr = unverändert

inline void boardColorsSet(int contrast, int saturation) {
  static uint16_t *table = nullptr;
  if (!table) table = (uint16_t *)heap_caps_malloc(65536 * 2, MALLOC_CAP_SPIRAM);
  const bool neutral = contrast == 100 && saturation == 100;
  if (table && !neutral) colorTable(table, contrast, saturation);
  boardColors = neutral ? nullptr : table;
}

inline bool boardExpander(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(EXPANDER);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// Touch-Reset. INT bleibt dabei auf Low, damit wählt der GT911 die Adresse 0x5D.
inline void boardTouchBegin() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 400000);
  bool ok = boardExpander(0x02, 0x00);   // keine Umkehrung
  ok &= boardExpander(0x01, 0x00);       // IO0 und IO1 auf Low
  ok &= boardExpander(0x03, 0xFC);       // nur diese beiden sind Ausgänge
  delay(20);
  ok &= boardExpander(0x01, 0x01);
  delay(100);
  ok &= boardExpander(0x03, 0xFE);       // INT gehört wieder dem GT911
  delay(50);
  for (uint8_t a : {0x5D, 0x14}) {
    Wire.beginTransmission(a);
    if (!boardTouchAddr && Wire.endTransmission() == 0) boardTouchAddr = a;
  }
  Serial.printf("Touch: Portbaustein %s, GT911 %s 0x%02X\n", ok ? "ok" : "FEHLT",
                boardTouchAddr ? "an" : "FEHLT", boardTouchAddr);
}

// true = seit der letzten Abfrage hat jemand getippt oder losgelassen
inline bool boardTouchPoll() {
  if (!boardTouchAddr) return false;
  Wire.beginTransmission(boardTouchAddr);
  Wire.write(0x81);
  Wire.write(0x4E);
  if (Wire.endTransmission(false) || Wire.requestFrom(boardTouchAddr, (uint8_t)6) != 6) return false;
  uint8_t d[6];
  for (uint8_t &b : d) b = Wire.read();
  if (!(d[0] & 0x80)) return false;      // seit der letzten Abfrage nichts Neues
  boardTouchDown = (d[0] & 0x0F) > 0;
  if (boardTouchDown) {                  // d[1] = Nummer des Fingers
    boardTouchX = constrain(d[2] | d[3] << 8, 0, SCREEN_W - 1);
    boardTouchY = constrain(d[4] | d[5] << 8, 0, SCREEN_H - 1);
  }
  Wire.beginTransmission(boardTouchAddr);
  Wire.write(0x81);
  Wire.write(0x4E);
  Wire.write(0);                         // gelesen, Platz für die nächste Messung
  Wire.endTransmission();
  return true;
}

inline void boardBacklight(int percent) {
  ledcWrite(BACKLIGHT_PIN, constrain(percent, 0, 100) * 255 / 100);
}

inline void boardBegin() {
  ledcAttach(BACKLIGHT_PIN, 1000, 8);
  boardBacklight(0);                     // erst einschalten, wenn etwas zu sehen ist
  boardTouchBegin();
  // Das ständige Nachladen des Bildes läuft auf dem Kern, der das Display einrichtet.
  // Auf Kern 0 bremst es das Zeichnen in loop() nicht.
  static volatile bool ready = false;
  xTaskCreatePinnedToCore([](void *) {
    boardPanelBegin();
    ready = true;
    vTaskDelete(nullptr);
  }, "panel", 8192, nullptr, 5, nullptr, 0);
  while (!ready) delay(1);
  if (!boardFb) Serial.println("Display: kein Bildspeicher, PSRAM auf OPI stellen");

  lv_init();
  lv_tick_set_cb(millis);
  size_t bytes = SCREEN_W * DRAW_ROWS * 2;
  uint8_t *buf = (uint8_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf) buf = (uint8_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  lv_display_t *d = lv_display_create(SCREEN_W, SCREEN_H);
  lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(d, buf, nullptr, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(d, [](lv_display_t *disp, const lv_area_t *a, uint8_t *p) {
    const int w = a->x2 - a->x1 + 1;
    const uint16_t *src = (const uint16_t *)p;
    for (int y = a->y1; boardFb && y <= a->y2; y++, src += w) {
      uint16_t *dst = boardFb + y * SCREEN_W + a->x1;
      if (!boardColors) memcpy(dst, src, w * 2);
      else for (int x = 0; x < w; x++) dst[x] = boardColors[src[x]];
    }
    lv_display_flush_ready(disp);
  });
  lv_timer_set_period(lv_display_get_refr_timer(d), UI_PERIOD_MS);

  lv_indev_t *in = lv_indev_create();
  lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
  lv_timer_set_period(lv_indev_get_read_timer(in), UI_PERIOD_MS);
  lv_indev_set_read_cb(in, [](lv_indev_t *, lv_indev_data_t *data) {
    boardTouchPoll();
    data->point.x = boardTouchX;
    data->point.y = boardTouchY;
    data->state = boardTouchFilter(boardTouchDown) ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  });
}
