// KlipperKnob – Drehknopf-Bedienung für Klipper/Moonraker
// Hardware: Elecrow CrowPanel 2.1" ESP32-S3 Rotary Display (480x480)
//
// Bedienung:
//   Drehen         Auswahl / Wert ändern
//   Drücken        Öffnen / Bestätigen (Tippen auf den Bildschirm wirkt genauso)
//   Lang drücken   Zurück / Abbrechen
//
// Einstellungen (WLAN, Moonraker-Adresse, Temperaturen) stehen in config.h.

#include "config.h"
#include "Board21.h"
#include "Moonraker.h"
#include "Ui.h"
#include "Leds.h"
#include "WifiUpdate.h"

// ---------------------------------------------------------------
// Drehgeber per Interrupt, damit beim Zeichnen keine Rastung verloren geht
// ---------------------------------------------------------------
static portMUX_TYPE encMux = portMUX_INITIALIZER_UNLOCKED;
static volatile int32_t encRaw = 0;         // gültige Flanken seit der letzten Raststellung
static volatile int32_t encDetents = 0;     // erkannte, noch nicht abgeholte Rastungen
static volatile uint8_t encLast = 0;
static volatile uint32_t encIsrCount = 0;   // nur für die Diagnose

// Gültige Übergänge zwischen altem und neuem A/B-Zustand
static const int8_t ENC_TABLE[16] = {
  0, -1, 1, 0,
  1, 0, 0, -1,
  -1, 0, 0, 1,
  0, 1, -1, 0
};

void ARDUINO_ISR_ATTR onEncoder() {
  uint8_t s = (digitalRead(ENCODER_A_PIN) << 1) | digitalRead(ENCODER_B_PIN);
  portENTER_CRITICAL_ISR(&encMux);
  encRaw += ENC_TABLE[(encLast << 2) | s];
  encLast = s;
  encIsrCount = encIsrCount + 1;

  // Gemessen am 2,1"-Board: Der Knopf rastet bei A=B=1 und bei A=B=0 ein,
  // also 2 Flanken pro Rastung. Gezählt wird erst in einer Raststellung.
  // Prellen oder ein halber Dreh hin und zurück ergeben so keine Rastung,
  // und verlorene Flanken summieren sich nicht auf.
  bool rest = ENCODER_FLANKS == 2 ? (s == 0b11 || s == 0b00) : s == 0b11;
  if (rest) {
    int need = ENCODER_FLANKS == 2 ? 2 : 3;  // bei 4 Flanken eine verpasste tolerieren
    if (encRaw >= need) encDetents = encDetents + 1;
    else if (encRaw <= -need) encDetents = encDetents - 1;
    encRaw = 0;
  }
  portEXIT_CRITICAL_ISR(&encMux);
}

static int takeDetents() {
  portENTER_CRITICAL(&encMux);
  int d = encDetents;
  encDetents = 0;
  portEXIT_CRITICAL(&encMux);
  // Auf diesem Board liefert der Uhrzeigersinn negative Schritte.
  return ENCODER_REVERSE ? d : -d;
}

// ---------------------------------------------------------------
// Knopf (PCF8574 P5) und Touch: kurz = Druck, lang = zurück
// ---------------------------------------------------------------
// Läuft in einem eigenen Task: Zeichnet das Display gerade ein ganzes Bild,
// ginge ein kurzer Druck sonst verloren. Nur dieser Task nutzt den I2C-Bus.
enum class PressKind : uint8_t { Short, Long, Tap };
struct Press {
  PressKind kind;
  int16_t x, y;      // nur bei Tap: Stelle auf dem Glas, ohne Bilddrehung
};
constexpr int TAP_MOVE = 40;   // so viele Pixel darf der Finger dabei wandern
static QueueHandle_t pressQueue = nullptr;

static void samplePress() {
  static bool raw = false, stable = false, longFired = false;
  static uint32_t changedAt = 0, pressedAt = 0;
  static bool byTouch = false, moved = false;
  static int16_t tapX = 0, tapY = 0;

  uint32_t now = millis();
  bool knob = boardPcf.digitalRead(P5, true) == LOW;
  uint16_t x = 0, y = 0;
  bool touch = boardTouchRead(x, y);
  bool down = knob || touch;

  if (down && !raw && !stable) {   // hier beginnt der Druck
    byTouch = touch && !knob;
    moved = false;
    tapX = x;
    tapY = y;
  }
  if (knob) byTouch = false;       // der Knopf geht vor
  else if (byTouch && touch && (abs(x - tapX) > TAP_MOVE || abs(y - tapY) > TAP_MOVE)) moved = true;

  if (down != raw) {
    raw = down;
    changedAt = now;
  }
  if (raw != stable && now - changedAt >= 30) {  // entprellen
    stable = raw;
    if (stable) {
      pressedAt = now;
      longFired = false;
    } else if (!longFired) {
      const Press p = {byTouch ? PressKind::Tap : PressKind::Short, tapX, tapY};
      if (!byTouch || !moved) xQueueSend(pressQueue, &p, 0);
    }
  }
  if (stable && !longFired && now - pressedAt >= LONG_PRESS_MS) {
    longFired = true;
    const Press p = {PressKind::Long, 0, 0};
    if (!byTouch || !moved) xQueueSend(pressQueue, &p, 0);
  }
}

static void pressTask(void *) {
  for (;;) {
    samplePress();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static void handlePress() {
  Press p;
  while (xQueueReceive(pressQueue, &p, 0) == pdTRUE) {
    if (p.kind == PressKind::Long) {
      uiLongPress();
    } else if (p.kind == PressKind::Short) {
      uiPress();
    } else {
      int x = p.x, y = p.y;
      rotatePoint(boardRotation, x, y);
      if (TOUCH_DEBUG) Serial.printf("TAP glas=%d,%d bild=%d,%d\n", p.x, p.y, x, y);
      uiTap(x, y);
    }
  }
}

void boardSetBrightness(int percent) {
  ledcWrite(SCREEN_BACKLIGHT_PIN, constrain(percent, 0, 100) * 255 / 100);
}

// Berührungen rechnet handlePress() mit derselben Drehung zurück.
void boardZoom(const ZoomImage &image, const ZoomPlace &from, const ZoomPlace &to, uint32_t ms) {
  const uint32_t t = millis();
  const int n = boardZoomRun(image, from, to, ms);
  if (ZOOM_DEBUG) Serial.printf("ZOOM %d Bilder in %lu ms\n", n, (unsigned long)(millis() - t));
}

void boardSetRotation(int degrees) {
  boardRotate(degrees);
}

// ---------------------------------------------------------------
// Gehäuselicht (WS2812B)
// ---------------------------------------------------------------
static LedFade ledFade;
static int ledCount = 0;       // eingestellte Anzahl
static int ledHighest = 0;     // größte Anzahl seit dem Start, so weit wird gesendet
static bool ledMark = false;
static bool ledDirty = false;  // Anzahl geändert: sofort senden

// Der Pin wird erst belegt, wenn es einen Streifen gibt
static bool ledBegin() {
  static bool tried = false, ready = false;
  if (tried || ledCount == 0) return ready;
  tried = true;
  // Alle vier Speicherblöcke: Der Treiber muss seltener nachladen, das
  // verträgt sich besser mit dem Display. Sonst nutzt niemand RMT.
  ready = rmtInit(LED_PIN, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_4, 10000000);
  if (!ready) Serial.println("Gehaeuselicht: RMT nicht verfuegbar");
  return ready;
}

static void ledSend(LedColor color) {
  static rmt_data_t data[LED_COUNT_MAX * 24];
  for (int i = 0; i < ledHighest * 24; i++) {
    const LedColor c = ledAt(i / 24, ledCount, ledMark, color);
    const uint32_t grb = ((uint32_t)c.g << 16) | ((uint32_t)c.r << 8) | c.b;
    const bool one = (grb >> (23 - i % 24)) & 1;
    data[i].level0 = 1;
    data[i].duration0 = one ? 8 : 4;   // je 0,1 us
    data[i].level1 = 0;
    data[i].duration1 = one ? 4 : 8;
  }
  rmtWrite(LED_PIN, data, ledHighest * 24, 20);
}

// Nur bei Änderungen senden, dazu alle 2 s: So verschwindet eine gestörte
// Übertragung von selbst.
static void ledLoop() {
  static LedColor shown;
  static uint32_t sentAt = 0;
  if (!ledBegin()) return;
  const uint32_t now = millis();
  if (now - sentAt < 20) return;
  const LedColor c = ledFade.at(now);
  if (!ledDirty && c == shown && now - sentAt < 2000) return;
  ledDirty = false;
  shown = c;
  sentAt = now;
  ledSend(c);
}

void boardSetLedCount(int count, bool mark) {
  ledCount = constrain(count, 0, LED_COUNT_MAX);
  ledHighest = max(ledHighest, ledCount);
  ledMark = mark;
  ledDirty = true;
}

void boardSetLeds(uint32_t rgb, int percent) {
  ledFade.to(ledColor(rgb, percent, ledCount, LED_MAX_MA), millis());
}

void setup() {
  Serial.begin(115200);
  boardBegin();

  pinMode(ENCODER_A_PIN, INPUT);
  pinMode(ENCODER_B_PIN, INPUT);
  encLast = (digitalRead(ENCODER_A_PIN) << 1) | digitalRead(ENCODER_B_PIN);
  attachInterrupt(digitalPinToInterrupt(ENCODER_A_PIN), onEncoder, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENCODER_B_PIN), onEncoder, CHANGE);

  uiBegin();
  moonrakerBegin();

  // höhere Priorität als loop(), damit das Zeichnen die Abfrage nicht aufhält
  pressQueue = xQueueCreate(8, sizeof(Press));
  xTaskCreatePinnedToCore(pressTask, "press", 4096, nullptr, 2, nullptr, 1);
}

void loop() {
#if ENCODER_DEBUG
  // Diagnose: Interrupts, Rohschritte und erkannte Rastungen ausgeben
  static uint32_t dbgIsr = 0, dbgAt = 0;
  if (millis() - dbgAt >= 100) {
    dbgAt = millis();
    portENTER_CRITICAL(&encMux);
    int32_t raw = encRaw;
    uint32_t isr = encIsrCount;
    portEXIT_CRITICAL(&encMux);
    if (isr != dbgIsr) {
      Serial.printf("ENC isr=%lu (+%lu) raw=%ld A=%d B=%d\n", (unsigned long)isr,
                    (unsigned long)(isr - dbgIsr), (long)raw,
                    digitalRead(ENCODER_A_PIN), digitalRead(ENCODER_B_PIN));
      dbgIsr = isr;
    }
  }
#endif

  int d = takeDetents();
  if (d) {
    if (ENCODER_DEBUG) Serial.printf("ENC detents=%d\n", d);
    uiRotate(d);
  }

  handlePress();

  static uint32_t lastStatus = 0;
  if (millis() - lastStatus >= 200) {
    lastStatus = millis();
    const PrinterStatus st = moonrakerStatus();
    uiUpdate(st);
    updateConfirmBoot(st.wifiOk || st.setupMode);
  }

#if ZOOM_DEBUG
  // Messung mit einem Testbild, damit niemand tippen muss
  static uint32_t zoomBench = 0;
  if (millis() - zoomBench > 4000) {
    zoomBench = millis();
    const int W = 128, H = 72;
    uint16_t *px = (uint16_t *)heap_caps_malloc(W * H * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (px) {
      for (int i = 0; i < W * H; i++) px[i] = (uint16_t)(i * 2654435761u >> 16);
      Serial.printf("ZOOM intern frei %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
      boardZoom({px, W, H, 0}, {-64, -96, 128}, {0, 0, 376}, 320);
      boardZoom({px, W, H, 0}, {0, 0, 376}, {-64, -96, 128}, 320);
      heap_caps_free(px);
    }
    const uint32_t t = millis();
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(nullptr);
    Serial.printf("ZOOM ganzer Bildschirm %lu ms\n", (unsigned long)(millis() - t));
  }
#endif

  uiLoop();
  ledLoop();
  lv_timer_handler();
  delay(3);
}
