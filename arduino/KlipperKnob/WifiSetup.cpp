#include "WifiSetup.h"
#include "config.h"

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>

#ifndef DEVICE_NAME          // KlipperTablet setzt hier seinen eigenen Namen
#define DEVICE_NAME "KlipperKnob"
#endif

namespace {

constexpr int MAX_NETWORKS = 15;
// Automatisch geöffnetes Einrichtungs-WLAN: ohne Benutzung nach dieser Zeit
// neu starten und das gespeicherte WLAN erneut versuchen (z. B. Router war aus).
constexpr uint32_t AUTO_PORTAL_IDLE_MS = 3UL * 60UL * 1000UL;

WebServer *server = nullptr;
DNSServer *dns = nullptr;
bool active = false;
bool automaticStart = false;
uint32_t lastRequestAt = 0;
uint32_t restartAt = 0;
char apName[32] = "";

String networks[MAX_NETWORKS];
int networkCount = 0;

String htmlEscape(const String &s) {
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

void scanNetworks() {
  networkCount = 0;
  int n = WiFi.scanNetworks();
  for (int i = 0; i < n && networkCount < MAX_NETWORKS; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    bool dup = false;
    for (int j = 0; j < networkCount; j++) dup |= networks[j] == ssid;
    if (!dup) networks[networkCount++] = ssid;  // nach Signalstärke sortiert
  }
  WiFi.scanDelete();
}

const char *PAGE_HEAD =
  "<!DOCTYPE html><html lang='de'><head><meta charset='utf-8'>"
  "<meta name='viewport' content='width=device-width,initial-scale=1'>"
  "<title>" DEVICE_NAME " WLAN</title><style>"
  "body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:24px;max-width:480px}"
  "h1{font-size:1.4em}label.n{display:block;padding:12px;margin:6px 0;background:#222;border-radius:10px}"
  "input[type=text],input[type=password]{width:100%;box-sizing:border-box;padding:12px;font-size:1em;"
  "border-radius:10px;border:1px solid #444;background:#1b1b1b;color:#eee;margin:6px 0 14px}"
  "button{width:100%;padding:14px;font-size:1.05em;border:0;border-radius:10px;background:#2f9bff;color:#fff}"
  "a{color:#2f9bff}.hint{color:#999;font-size:.9em}</style></head><body>";

void handleRoot() {
  lastRequestAt = millis();
  String page = PAGE_HEAD;
  page += "<h1>" DEVICE_NAME " einrichten</h1><form method='post' action='/save'>";
  page += "<p>WLAN auswählen:</p>";
  for (int i = 0; i < networkCount; i++) {
    String e = htmlEscape(networks[i]);
    page += "<label class='n'><input type='radio' name='ssid' value='" + e + "'";
    if (i == 0) page += " checked";
    page += "> " + e + "</label>";
  }
  if (networkCount == 0) page += "<p class='hint'>Keine Netze gefunden.</p>";
  page += "<p><a href='/scan'>Netze neu suchen</a></p>";
  page += "<p>Oder Name von Hand eingeben (verstecktes WLAN):</p>"
          "<input type='text' name='manual' autocomplete='off' autocapitalize='none'>"
          "<p>Passwort:</p><input type='password' name='pass'>"
          "<button type='submit'>Speichern und verbinden</button></form>"
          "<p class='hint'>Das Display startet danach neu und verbindet sich mit dem gewählten WLAN.</p>"
          "</body></html>";
  server->send(200, "text/html; charset=utf-8", page);
}

void handleScan() {
  lastRequestAt = millis();
  scanNetworks();
  server->sendHeader("Location", "/", true);
  server->send(302, "text/plain", "");
}

void handleSave() {
  lastRequestAt = millis();
  String ssid = server->arg("manual");
  ssid.trim();
  if (ssid.isEmpty()) ssid = server->arg("ssid");
  String pass = server->arg("pass");

  if (ssid.isEmpty()) {
    server->send(400, "text/html; charset=utf-8",
                 String(PAGE_HEAD) + "<h1>Kein WLAN gewählt</h1><p><a href='/'>Zurück</a></p></body></html>");
    return;
  }

  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();

  server->send(200, "text/html; charset=utf-8",
               String(PAGE_HEAD) + "<h1>Gespeichert</h1><p>Das Display verbindet sich jetzt mit <b>" +
               htmlEscape(ssid) + "</b> und startet neu. Du kannst dieses Fenster schließen.</p></body></html>");
  restartAt = millis() + 2000;  // Antwort erst noch ausliefern
}

// Handys prüfen beim Verbinden eine feste Adresse. Die Umleitung lässt sie
// die Einrichtungsseite automatisch öffnen.
void handleRedirect() {
  lastRequestAt = millis();
  server->sendHeader("Location", "http://192.168.4.1/", true);
  server->send(302, "text/plain", "");
}

}  // namespace

bool wifiLoadCredentials(String &ssid, String &pass) {
  Preferences p;
  p.begin("wifi", true);
  ssid = p.getString("ssid", "");
  pass = p.getString("pass", "");
  p.end();
  if (!ssid.isEmpty()) return true;

  // Ersatzweise aus config.h, wenn dort nicht mehr der Platzhalter steht
  if (strlen(WIFI_SSID) > 0 && strcmp(WIFI_SSID, "DEIN_WLAN") != 0) {
    ssid = WIFI_SSID;
    pass = WIFI_PASSWORD;
    return true;
  }
  return false;
}

void portalStart(bool automatic) {
  if (active) return;
  automaticStart = automatic;

  // Laufende Verbindungsversuche stoppen, sonst wechselt das WLAN-Modul
  // ständig den Kanal und das Einrichtungs-WLAN bricht ab.
  WiFi.disconnect(false, false);
  WiFi.mode(WIFI_AP_STA);
  scanNetworks();

  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(apName, sizeof(apName), DEVICE_NAME "-%02X%02X", mac[4], mac[5]);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(apName);

  dns = new DNSServer();
  dns->start(53, "*", IPAddress(192, 168, 4, 1));

  server = new WebServer(80);
  server->on("/", HTTP_GET, handleRoot);
  server->on("/scan", HTTP_GET, handleScan);
  server->on("/save", HTTP_POST, handleSave);
  server->onNotFound(handleRedirect);
  server->begin();

  active = true;
  lastRequestAt = millis();
}

bool portalActive() { return active; }

const char *portalApName() { return apName; }

void portalLoop() {
  if (!active) return;
  dns->processNextRequest();
  server->handleClient();

  if (restartAt && (int32_t)(millis() - restartAt) > 0) ESP.restart();
  if (automaticStart && millis() - lastRequestAt > AUTO_PORTAL_IDLE_MS) ESP.restart();
}
