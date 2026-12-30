#pragma once
// Schlafmodus. Der INT-Anschluss des GT911 liegt am Portbaustein und nicht am ESP32, eine
// Berührung kann den Deep Sleep daher nicht beenden. Stattdessen startet das Tablet neu,
// lässt WLAN, Bild und Licht aus und schläft im Light Sleep. Alle 100 ms fragt es den Touch ab.

#include <driver/gpio.h>
#include <esp_sleep.h>
#include "Board70.h"

static constexpr uint32_t SLEEP_MAGIC = 0x5C41AF70;
RTC_NOINIT_ATTR static uint32_t sleepFlag;   // übersteht den Neustart

inline void boardSleep() {
  boardBacklight(0);
  boardFb = nullptr;
  if (boardPanel) esp_lcd_panel_del(boardPanel);   // läuft die Bildausgabe weiter, bleibt der Neustart hängen
  boardPanel = nullptr;
  sleepFlag = SLEEP_MAGIC;
  Serial.println("Schlafmodus");
  Serial.flush();
  esp_restart();
}

// Ganz am Anfang von setup() aufrufen. Kehrt nach einer Berührung zurück, true = hat geschlafen.
inline bool boardSleepUntilTouch() {
  const bool wanted = sleepFlag == SLEEP_MAGIC;
  sleepFlag = 0;
  if (!wanted) return false;
  for (int pin : {BACKLIGHT_PIN, LED_PIN}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  boardTouchBegin();
  if (!boardTouchAddr) return false;      // sonst wäre es nicht mehr zu wecken
  for (int pin : {BACKLIGHT_PIN, LED_PIN, I2C_SDA_PIN, I2C_SCL_PIN}) gpio_sleep_sel_dis((gpio_num_t)pin);
  setCpuFrequencyMhz(80);
  for (int i = 0; i < 25; i++) {          // Meldungen aus dem Neustart verwerfen
    boardTouchPoll();
    delay(20);
  }
  const uint32_t start = millis();
  Serial.flush();
  // Auch das Loslassen weckt, damit kurzes Antippen zwischen zwei Abfragen nicht verloren geht
  do {
    esp_sleep_enable_timer_wakeup(100 * 1000);
    esp_light_sleep_start();
  } while (!boardTouchPoll());
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
  setCpuFrequencyMhz(240);
  Serial.printf("Aufgewacht nach %u s\n", (unsigned)((millis() - start) / 1000));
  return true;
}
