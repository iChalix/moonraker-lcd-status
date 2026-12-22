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
static void handlePress() {
  static uint32_t lastSample = 0;
  static bool raw = false, stable = false, longFired = false;
  static uint32_t changedAt = 0, pressedAt = 0;

  uint32_t now = millis();
  if (now - lastSample < 10) return;
  lastSample = now;

  bool knob = boardPcf.digitalRead(P5, true) == LOW;
  uint16_t x, y;
  bool touch = boardTouchRead(x, y);
  bool down = knob || touch;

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
      uiPress();
    }
  }
  if (stable && !longFired && now - pressedAt >= LONG_PRESS_MS) {
    longFired = true;
    uiLongPress();
  }
}

void boardSetBrightness(int percent) {
  ledcWrite(SCREEN_BACKLIGHT_PIN, constrain(percent, 0, 100) * 255 / 100);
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
    uiUpdate(moonrakerStatus());
  }

  uiLoop();
  lv_timer_handler();
  delay(3);
}
