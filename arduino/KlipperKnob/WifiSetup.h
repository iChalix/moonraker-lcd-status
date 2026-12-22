#pragma once
#include <Arduino.h>

// WLAN-Einrichtung über den Browser.
// Ohne gespeichertes WLAN öffnet das Display ein eigenes, offenes WLAN
// "KlipperKnob-XXXX". Wer sich damit verbindet, bekommt eine Seite, auf der
// er sein Heimnetz und das Passwort einträgt. Danach startet das Display neu.
// Alle Funktionen laufen im Netzwerk-Task.

// Gespeicherte Zugangsdaten laden. Ohne gespeicherte Daten gelten
// WIFI_SSID/WIFI_PASSWORD aus config.h, sofern dort etwas eingetragen ist.
bool wifiLoadCredentials(String &ssid, String &pass);

void portalStart(bool automatic);   // automatic: weil WLAN nicht erreichbar war
bool portalActive();
void portalLoop();                  // regelmäßig aufrufen, solange aktiv
const char *portalApName();
