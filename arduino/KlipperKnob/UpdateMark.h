#pragma once
// Kennung in der Firmware-Datei. Nur Dateien mit dieser Kennung nimmt das WLAN-Update an,
// sonst ließe sich zum Beispiel die Firmware des Tablets auf den Knopf spielen.

#include <stddef.h>
#include <stdint.h>

// Das erste Zeichen darf danach nicht noch einmal vorkommen (siehe feed)
static constexpr char UPDATE_MARK[] = "@KlipperKnob:CrowPanel-2.1;";

class MarkFinder {
 public:
  void reset() { pos_ = 0; }
  bool found() const { return !UPDATE_MARK[pos_]; }
  // Die Datei kommt in Stücken, die Kennung kann über zwei davon gehen
  void feed(const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len && !found(); i++) {
      if (data[i] == (uint8_t)UPDATE_MARK[pos_]) pos_++;
      else pos_ = data[i] == (uint8_t)UPDATE_MARK[0] ? 1 : 0;
    }
  }

 private:
  size_t pos_ = 0;
};
