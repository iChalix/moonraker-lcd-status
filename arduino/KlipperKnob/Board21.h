#pragma once
// Hardware des Elecrow CrowPanel 2.1" Rotary Display (ESP32-S3, 480x480, ST7701).
// Pins, Timing und Einschaltsequenz stammen aus Elecrows offiziellem Beispiel
// example/Arduino/Examples/Lesson02-Rotate/Board21.h.
// Nur aus KlipperKnob.ino einbinden: die Objekte sind static.

#include <Arduino.h>
#include <Wire.h>
#include <Arduino_GFX_Library.h>
#include <Adafruit_CST8XX.h>
#include <PCF8574.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include "Rotate.h"
#include "Zoom.h"

static constexpr uint16_t SCREEN_WIDTH = 480;
static constexpr uint16_t SCREEN_HEIGHT = 480;
static constexpr int I2C_SDA_PIN = 38;
static constexpr int I2C_SCL_PIN = 39;
static constexpr int SCREEN_BACKLIGHT_PIN = 6;
static constexpr int ONBOARD_LED_PIN = 43;
static constexpr int ENCODER_A_PIN = 42;
static constexpr int ENCODER_B_PIN = 4;
static constexpr int I2C_TOUCH_ADDR = 0x15;

// PCF8574 (0x21): P0 Touch-Reset, P2 Touch-INT, P3 LCD-Strom, P4 LCD-Reset, P5 Knopf
static PCF8574 boardPcf(0x21);
static Adafruit_CST8XX boardTouch;

static Arduino_DataBus *boardBus = new Arduino_SWSPI(
  GFX_NOT_DEFINED, 16 /* CS */, 2 /* SCK */, 1 /* SDA */, GFX_NOT_DEFINED);

static Arduino_ESP32RGBPanel *boardRgb = new Arduino_ESP32RGBPanel(
  40 /* DE */, 7 /* VSYNC */, 15 /* HSYNC */, 41 /* PCLK */,
  // Rot und Blau sind gegenüber Elecrows Beispiel getauscht: Mit dessen
  // Belegung erschien Rot als Blau und Blau als Orange.
  5, 45, 48, 47, 21 /* R0-R4 */,
  14, 13, 12, 11, 10, 9 /* G0-G5 */,
  46, 3, 8, 18, 17 /* B0-B4 */,
  1, 10, 4, 20 /* hsync: polarity, front porch, pulse, back porch */,
  1, 10, 4, 20 /* vsync: polarity, front porch, pulse, back porch */,
  0 /* pclk_active_neg */, 12000000 /* pclk Hz */,
  false, 0, 0, 480 * 20);

static Arduino_RGB_Display *boardGfx = new Arduino_RGB_Display(
  SCREEN_WIDTH, SCREEN_HEIGHT, boardRgb, 0, true, boardBus,
  GFX_NOT_DEFINED, st7701_type5_init_operations,
  sizeof(st7701_type5_init_operations));

static uint8_t *boardBuf = nullptr;
static lv_display_t *boardDisplay = nullptr;
static uint16_t *boardShadow = nullptr;   // gerades Bild, nur bei schräger Drehung
static uint16_t *boardBack = nullptr;     // gedrehtes Bild, bevor es auf den Schirm kommt
static bool boardAngled = false;
static Rotation boardRotation;

// 90-Grad-Schritte dreht die Grafikbibliothek ohne Verlust. Für andere Winkel wird
// das gerade Bild im PSRAM gehalten und umgerechnet, die Schrift wird etwas weicher.
inline void boardRotate(int degrees) {
  degrees = ((degrees % 360) + 360) % 360;
  boardAngled = degrees % 90 != 0;
  if (boardAngled && !boardShadow) {
    boardShadow = (uint16_t *)heap_caps_calloc(SCREEN_WIDTH * SCREEN_HEIGHT, 2, MALLOC_CAP_SPIRAM);
  }
  if (!boardShadow) boardAngled = false;
  if (boardAngled && !boardBack) {
    boardBack = (uint16_t *)heap_caps_calloc(SCREEN_WIDTH * SCREEN_HEIGHT, 2, MALLOC_CAP_SPIRAM);
  }
  boardRotation.set(degrees);
  boardGfx->setRotation(boardAngled ? 0 : degrees / 90);
}

inline void boardDrawAngled(const lv_area_t *a, const uint16_t *p, bool last) {
  static RotateBatch batch;
  const int w = a->x2 - a->x1 + 1;
  for (int y = a->y1; y <= a->y2; y++, p += w) {
    memcpy(boardShadow + y * SCREEN_WIDTH + a->x1, p, w * 2);
  }
  // Das Drehen dauert länger als ein Bild des Displays und wäre als Aufbau zu sehen.
  // Darum entsteht das Bild in boardBack, das Umkopieren geht schnell.
  uint16_t *fb = boardGfx->getFramebuffer();
  uint16_t *out = boardBack ? boardBack : fb;
  batch.add(boardShadow, out, boardRotation, a->x1, a->y1, a->x2, a->y2);
  if (!last) return;
  batch.draw(boardShadow, out, boardRotation);
  if (batch.rowMax >= batch.rowMin) {
    const size_t from = batch.rowMin * SCREEN_WIDTH, bytes = (batch.rowMax - batch.rowMin + 1) * SCREEN_WIDTH * 2;
    if (out != fb) memcpy(fb + from, out + from, bytes);
    Cache_WriteBack_Addr((uint32_t)(fb + from), bytes);
  }
  batch = RotateBatch();
}

inline int boardZoomRun(const ZoomImage &image, const ZoomPlace &from, const ZoomPlace &to, uint32_t ms) {
  static ZoomSpans spans;
  uint16_t *fb = boardGfx->getFramebuffer();
  spans.all();   // das erste Bild räumt den ganzen Schirm
  const uint32_t start = millis();
  int frames = 0;
  for (float t = 0; ; ) {
    const float e = 1 - (1 - t) * (1 - t);   // zum Ende hin langsamer
    int rowMin, rowMax;
    zoomDraw(fb, image, boardRotation, zoomBetween(from, to, e), spans, rowMin, rowMax);
    if (rowMax >= rowMin) {
      Cache_WriteBack_Addr((uint32_t)(fb + rowMin * SCREEN_WIDTH), (rowMax - rowMin + 1) * SCREEN_WIDTH * 2);
    }
    frames++;
    if (t >= 1) return frames;
    delay(1);
    t = min((millis() - start) / (float)ms, 1.0f);
  }
}

inline void boardPowerOn() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  boardPcf.pinMode(P0, OUTPUT);
  boardPcf.pinMode(P2, OUTPUT);
  boardPcf.pinMode(P3, OUTPUT);
  boardPcf.pinMode(P4, OUTPUT);
  boardPcf.pinMode(P5, INPUT_PULLUP);
  boardPcf.begin();

  // Einschalt- und Reset-Reihenfolge wie bei Elecrow
  boardPcf.digitalWrite(P3, HIGH);
  delay(50);
  boardPcf.digitalWrite(P4, LOW);
  delay(100);
  boardPcf.digitalWrite(P4, HIGH);
  delay(100);
  boardPcf.digitalWrite(P0, LOW);
  delay(100);
  boardPcf.digitalWrite(P0, HIGH);
  delay(100);
  boardPcf.digitalWrite(P2, HIGH);

  pinMode(SCREEN_BACKLIGHT_PIN, OUTPUT);
  ledcAttach(SCREEN_BACKLIGHT_PIN, 5000, 8);
  ledcWrite(SCREEN_BACKLIGHT_PIN, 204);
  pinMode(ONBOARD_LED_PIN, OUTPUT);
  digitalWrite(ONBOARD_LED_PIN, LOW);
}

inline void boardDisplayBegin() {
  boardGfx->begin();
  boardBus->beginWrite();
  boardBus->writeCommand(0x36);  // Ausrichtung
  boardBus->write(0x08);
  boardBus->endWrite();
  boardGfx->fillScreen(0x0000);
  boardTouch.begin(&Wire, I2C_TOUCH_ADDR);
}

inline void boardLvglBegin() {
  lv_init();
  lv_tick_set_cb(millis);

  // Im internen Speicher: Ein volles Bild dauert damit etwa halb so lange wie
  // mit Puffern im PSRAM (gemessen 61 statt 110 ms). Ein zweiter Puffer bringt
  // nichts, weil das Übertragen nicht im Hintergrund läuft.
  const size_t bytes = sizeof(uint16_t) * SCREEN_WIDTH * 20;
  boardBuf = (uint8_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!boardBuf) boardBuf = (uint8_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);

  boardDisplay = lv_display_create(SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_display_set_color_format(boardDisplay, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(boardDisplay, boardBuf, nullptr, bytes,
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(boardDisplay,
    [](lv_display_t *d, const lv_area_t *a, uint8_t *p) {
      if (boardAngled) boardDrawAngled(a, (uint16_t *)p, lv_display_flush_is_last(d));
      else boardGfx->draw16bitRGBBitmap(a->x1, a->y1, (uint16_t *)p,
                                        a->x2 - a->x1 + 1, a->y2 - a->y1 + 1);
      lv_display_flush_ready(d);
    });
}

inline bool boardTouchRead(uint16_t &x, uint16_t &y) {
  if (!boardTouch.touched()) return false;
  CST_TS_Point p = boardTouch.getPoint(0);
  if (!p.z) return false;   // Finger zwischen beiden Abfragen abgehoben
  x = constrain(p.x, 0, SCREEN_WIDTH - 1);
  y = constrain(p.y, 0, SCREEN_HEIGHT - 1);
  return true;
}

inline void boardBegin() {
  boardPowerOn();
  boardDisplayBegin();
  boardLvglBegin();
}
