#pragma once
#include <Arduino.h>

// Firmware-Update über das WLAN. Nur solange die Update-Ansicht offen ist, läuft ein kleiner
// Webserver. Er nimmt eine .bin-Datei an, wenn der am Display gezeigte Code stimmt.
// Die laufende Firmware bleibt unangetastet, bis die neue vollständig geprüft ist.
// Saving = schreibt in den Flash. Dabei kommt das Display nicht an seinen Bildspeicher und
// flackert, darum schaltet die Oberfläche das Bild so lange dunkel.
enum class UpdateStep : uint8_t { Waiting, Receiving, Saving, Done, Blocked };
struct UpdateState {
  UpdateStep step = UpdateStep::Waiting;
  int percent = 0;
  char code[7] = "";
  char error[64] = "";              // warum der letzte Versuch nicht geklappt hat
};

void updateOpen();                  // neuer Code, Webserver an
void updateClose();                 // Webserver aus; eine laufende Übertragung wird abgebrochen
UpdateState updateState();
void updateConfirmBoot(bool online);   // aus loop(): neue Firmware als gut melden
