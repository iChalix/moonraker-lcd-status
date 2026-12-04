/*
  MoonrakerLcdBridge - WLAN-Bruecke fuer das Moonraker-LCD (ESP8266)

  Der ESP8266 (z. B. Wemos D1 Mini / D1 Mini Pro) sitzt neben dem Nano mit dem
  unveraenderten Sketch MoonrakerLcdStatus. Er sucht im WLAN nach Druckern
  (Dienste mit "port = listen://"), zeigt eine Auswahl auf dem LCD und reicht
  nach der Wahl alle Bytes 1:1 zwischen Dienst und Nano durch.

  Verdrahtung (Nano 5 V, ESP 3,3 V):

    ESP D4 (GPIO2, TX)  -> Nano D0 (RX)                 direkt
    ESP D7 (GPIO13, RX) <- Nano D1 (TX)                 ueber Spannungsteiler:
                           Nano D1 -- 1k --+-- ESP D7
                                           |
                                           2k
                                           |
                                          GND
    ESP 5V              <- Nano 5V
    ESP G               -- Nano GND

  NICHT D8 (GPIO15) nehmen: Der Pin muss beim Start LOW sein, der RX-Pin des
  Nano wird aber von seinem CH340 auf HIGH gezogen - der ESP startet dann nicht.
  Zum Flashen des Nano die Leitung an D0 abziehen.

  Erster Start: Ohne gespeichertes WLAN oeffnet der ESP das Netz
  "MoonrakerLCD-xxxxxx". Damit verbinden, die Seite 192.168.4.1 oeffnet sich
  (sonst im Browser aufrufen), WLAN waehlen, Passwort eingeben, speichern.

  Bauen und flashen ohne IDE (auch Apple Silicon): scripts/esp.sh build / flash
  Arduino-IDE: Board "LOLIN(WEMOS) D1 mini Pro" bzw. "... D1 mini (clone)",
  ESP8266-Core 3.x. Keine Zusatzbibliotheken noetig. Protokoll: docs/protokoll.md
*/

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <WiFiUdp.h>
#include <EEPROM.h>

// ------------------------------------------------------------ Einstellungen

#define SERIAL_BAUD 57600
#define DISCOVERY_PORT 7131     // UDP, Rundfrage an die Dienste
#define LOCAL_UDP_PORT 7132     // hier kommen die Antworten an
#define SEARCH_INTERVAL 3000UL  // so oft fragen, solange die Auswahl offen ist
#define PRINTER_TIMEOUT 10000UL // ohne Antwort verschwindet ein Drucker
#define MAX_PRINTERS 8
#define WIFI_TIMEOUT 30000UL    // so lange beim Start aufs WLAN warten
#define RECONNECT_TIME 15000UL  // Verbindung weg: so lange neu versuchen
#define PING_INTERVAL 10000UL   // der Nano schaltet nach 30 s ohne Nachricht ab
#define ENCODER_REVERSE 0       // 1 = Drehrichtung umkehren
#define FIRMWARE_VERSION "1.0.0"

// Texte (nur ASCII, das LCD kennt keine Umlaute im Standard-Zeichensatz)
#define T_TITLE "Drucker waehlen"
#define T_SEARCH "Suche Drucker"
#define T_NONE "keiner gefunden"
#define T_BUSY "belegt"
#define T_WIFI_SETUP "WLAN einrichten"
#define T_WIFI_CONNECT "WLAN verbinden"
#define T_CONNECTING "Verbinde mit"
#define T_LOST "Verbindung weg"
#define T_FAILED "keine Verbindung"
#define T_SETUP_NET "Netz:"
#define T_SETUP_PAGE "Seite 192.168.4.1"
#define T_SAVED "gespeichert"

// ------------------------------------------------------------ Zustand

enum Mode { MODE_WIFI, MODE_SETUP, MODE_CHOOSE, MODE_BRIDGE, MODE_LOST };
Mode mode = MODE_WIFI;

struct Settings {
  uint32_t magic;
  char ssid[33];
  char password[65];
};
const uint32_t SETTINGS_MAGIC = 0x4D4C4331;  // "MLC1"
Settings settings;

struct Printer {
  IPAddress ip;
  uint16_t port;
  bool busy;
  char name[21];
  char status[21];
  unsigned long seen;
};
Printer printers[MAX_PRINTERS];
uint8_t printerCount = 0;

ESP8266WebServer web(80);
DNSServer dns;
WiFiUDP udp;
WiFiClient client;

uint8_t cols = 20, rows = 4;
bool nanoFound = false;
char shown[4][21];          // was der Nano gerade zeigt
int cursor = 0;              // Auswahl: Index in der Liste (Drucker + "WLAN einrichten")
int top = 0;                 // erste sichtbare Zeile der Liste
unsigned long lastSearch = 0, lastNanoSend = 0, modeSince = 0;
unsigned long lostSince = 0;  // seit wann die Verbindung zum Drucker fehlt
IPAddress targetIp;
uint16_t targetPort = 0;
char targetName[21] = "";
char apName[24];
bool setupManual = false;  // ueber das Menue geoeffnet, nicht wegen fehlendem WLAN

// ------------------------------------------------------------ Nano: Protokoll

const char HEX_DIGITS[] = "0123456789ABCDEF";

uint8_t checksum(const char *payload, size_t length) {
  uint8_t sum = 0;
  for (size_t i = 0; i < length; i++) sum ^= (uint8_t)payload[i];
  return sum;
}

// Zeile vom Nano; ausserhalb der Durchreiche fuer die Auswahl
char nanoLine[48];
uint8_t nanoLength = 0;

// Drehgeber-Meldungen, die waehrend einer Quittung ankommen, erst danach verarbeiten
#define EVENT_QUEUE 8
char events[EVENT_QUEUE][12];
uint8_t eventCount = 0;

void parseIdent(const char *payload);

void queueEvent(const char *payload) {
  if (payload[0] == 'I') {  // Nano neu gestartet: Groesse merken, Anzeige neu aufbauen
    parseIdent(payload);
    payload = "I";
  }
  if (eventCount < EVENT_QUEUE && strlen(payload) < sizeof(events[0])) strcpy(events[eventCount++], payload);
}

// Liest eine Zeile vom Nano. true = gueltige Nachricht in "payload".
bool readNano(char *payload, size_t size) {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') {
      if (nanoLength < sizeof(nanoLine) - 1) nanoLine[nanoLength++] = c;
      continue;
    }
    nanoLine[nanoLength] = 0;
    uint8_t length = nanoLength;
    nanoLength = 0;
    if (length < 4 || nanoLine[length - 3] != '*') continue;
    size_t plain = length - 3;
    char hex[3] = {nanoLine[length - 2], nanoLine[length - 1], 0};
    if (strtol(hex, nullptr, 16) != checksum(nanoLine, plain) || plain >= size) continue;
    memcpy(payload, nanoLine, plain);
    payload[plain] = 0;
    return true;
  }
  return false;
}

void writeNano(const char *payload) {
  size_t length = strlen(payload);
  uint8_t sum = checksum(payload, length);
  Serial1.write((const uint8_t *)payload, length);
  Serial1.write('*');
  Serial1.write(HEX_DIGITS[sum >> 4]);
  Serial1.write(HEX_DIGITS[sum & 15]);
  Serial1.write('\n');
  lastNanoSend = millis();
}

void parseIdent(const char *payload) {
  // IMLS <Protokoll> <Sketch> <Spalten> <Zeilen> <I2C>
  int protocol, c, r;
  char sketch[12];
  if (sscanf(payload, "IMLS %d %11s %d %d", &protocol, sketch, &c, &r) == 4 && c >= 8 && c <= 20 &&
      r >= 1 && r <= 4) {
    cols = c;
    rows = r;
    nanoFound = true;
  }
}

// Befehl senden und auf die Quittung warten. Drehgeber-Meldungen dazwischen
// kommen in die Warteschlange, damit keine verloren geht.
bool sendNano(const char *payload) {
  char reply[40];
  for (uint8_t attempt = 0; attempt < 3; attempt++) {
    writeNano(payload);
    unsigned long start = millis();
    while (millis() - start < 300) {
      if (readNano(reply, sizeof(reply))) {
        if (reply[0] == 'K') return true;
        if (reply[0] == 'N') break;
        if (reply[0] == 'I' && payload[0] == '?') {
          parseIdent(reply);
          return true;
        }
        queueEvent(reply);
      }
      yield();
    }
  }
  return false;
}

void forgetScreen() {
  for (uint8_t i = 0; i < 4; i++) shown[i][0] = 1;  // passt zu keinem Text
}

void showRow(uint8_t row, const char *text) {
  if (row >= rows) return;
  char line[21];
  size_t length = strnlen(text, cols);
  memcpy(line, text, length);
  memset(line + length, ' ', cols - length);
  line[cols] = 0;
  for (uint8_t i = 0; i < cols; i++) {
    if ((uint8_t)line[i] < 0x20 || (uint8_t)line[i] > 0x7D) line[i] = '?';
  }
  if (strcmp(line, shown[row]) == 0) return;
  char payload[26];
  snprintf(payload, sizeof(payload), "L%u%s", (unsigned)row, line);
  if (sendNano(payload)) strcpy(shown[row], line);
}

void showScreen(const char *a, const char *b = "", const char *c = "", const char *d = "") {
  const char *lines[4] = {a, b, c, d};
  for (uint8_t i = 0; i < rows; i++) showRow(i, lines[i]);
}

// Text links, Zusatz rechtsbuendig in einer Zeile
void composeRow(char *out, char mark, const char *left, const char *right) {
  memset(out, ' ', cols);
  out[cols] = 0;
  out[0] = mark;
  size_t rightLength = strnlen(right, cols - 2);
  size_t room = cols - 1 - (rightLength ? rightLength + 1 : 0);
  size_t leftLength = strnlen(left, room);
  memcpy(out + 1, left, leftLength);
  memcpy(out + cols - rightLength, right, rightLength);
}

void startNanoScreen() {
  forgetScreen();
  sendNano("C");
  sendNano("B1");
}

void pingNano() {
  if (millis() - lastNanoSend >= PING_INTERVAL) sendNano("P");
}

// ------------------------------------------------------------ Einstellungen

void loadSettings() {
  EEPROM.begin(sizeof(Settings));
  EEPROM.get(0, settings);
  if (settings.magic != SETTINGS_MAGIC) {
    memset(&settings, 0, sizeof(settings));
  }
  settings.ssid[32] = 0;
  settings.password[64] = 0;
}

void saveSettings() {
  settings.magic = SETTINGS_MAGIC;
  EEPROM.put(0, settings);
  EEPROM.commit();
}

// ------------------------------------------------------------ Einrichtung

String htmlEscape(const String &text) {
  String out;
  for (char c : text) {
    if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '&') out += "&amp;";
    else if (c == '"') out += "&quot;";
    else out += c;
  }
  return out;
}

void handleRoot() {
  int count = WiFi.scanNetworks();
  String page = F("<!DOCTYPE html><html><head><meta charset='utf-8'>"
                  "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                  "<title>Moonraker-LCD</title><style>body{font-family:sans-serif;margin:1.5em;max-width:28em}"
                  "input,select,button{font-size:1.1em;width:100%;margin:.3em 0 1em;padding:.3em}</style>"
                  "</head><body><h2>Moonraker-LCD: WLAN</h2><form method='post' action='/save'>"
                  "<label>Netz</label><select name='ssid'>");
  for (int i = 0; i < count; i++) {
    String ssid = htmlEscape(WiFi.SSID(i));
    page += "<option value=\"" + ssid + "\">" + ssid + " (" + WiFi.RSSI(i) + " dBm)</option>";
  }
  page += F("</select><label>oder Name von Hand</label><input name='manual' maxlength='32'>"
            "<label>Passwort</label><input name='password' type='password' maxlength='64'>"
            "<button type='submit'>Speichern und neu starten</button></form>");
  page += F("<p>Firmware " FIRMWARE_VERSION "</p></body></html>");
  web.send(200, "text/html", page);
}

void handleSave() {
  String ssid = web.arg("manual");
  if (ssid.length() == 0) ssid = web.arg("ssid");
  String password = web.arg("password");
  if (ssid.length() == 0 || ssid.length() > 32 || password.length() > 64) {
    web.send(400, "text/plain", "Netzname fehlt oder ist zu lang");
    return;
  }
  strncpy(settings.ssid, ssid.c_str(), sizeof(settings.ssid) - 1);
  strncpy(settings.password, password.c_str(), sizeof(settings.password) - 1);
  saveSettings();
  web.send(200, "text/html",
           F("<!DOCTYPE html><html><body><h2>Gespeichert</h2>"
             "<p>Der ESP startet neu und verbindet sich mit dem WLAN.</p></body></html>"));
  showScreen(T_WIFI_SETUP, T_SAVED);
  delay(1000);
  ESP.restart();
}

void startSetup(bool manual) {
  setupManual = manual;
  mode = MODE_SETUP;
  modeSince = millis();
  WiFi.disconnect();
  // weiter mit dem gespeicherten WLAN versuchen: ist es wieder da, geht es ohne Einrichtung weiter
  WiFi.mode(settings.ssid[0] ? WIFI_AP_STA : WIFI_AP);
  if (settings.ssid[0]) WiFi.begin(settings.ssid, settings.password);
  WiFi.softAP(apName);
  dns.start(53, "*", WiFi.softAPIP());
  web.on("/", handleRoot);
  web.on("/save", HTTP_POST, handleSave);
  web.onNotFound([]() {
    web.sendHeader("Location", "http://192.168.4.1/", true);
    web.send(302, "text/plain", "");
  });
  web.begin();
  showScreen(T_WIFI_SETUP, T_SETUP_NET, apName, T_SETUP_PAGE);
}

void stopSetup() {
  web.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
}

// ------------------------------------------------------------ Drucker suchen

void search() {
  lastSearch = millis();
  udp.beginPacket(WiFi.broadcastIP(), DISCOVERY_PORT);
  udp.write((const uint8_t *)"MLCD?", 5);
  udp.endPacket();
}

// MLCD|1|<Port>|<belegt>|<Name>|<Zustand>
void receiveAnswers() {
  char packet[96];
  int size;
  while ((size = udp.parsePacket()) > 0) {
    int length = udp.read(packet, sizeof(packet) - 1);
    if (length <= 0) continue;
    packet[length] = 0;
    char *fields[6];
    uint8_t n = 0;
    char *rest = packet;
    while (n < 6) {
      fields[n++] = rest;
      char *bar = strchr(rest, '|');
      if (!bar) break;
      *bar = 0;
      rest = bar + 1;
    }
    if (n != 6 || strcmp(fields[0], "MLCD") != 0 || atoi(fields[1]) != 1) continue;
    IPAddress ip = udp.remoteIP();
    uint16_t port = atoi(fields[2]);
    Printer *entry = nullptr;
    for (uint8_t i = 0; i < printerCount; i++) {
      if (printers[i].ip == ip && printers[i].port == port) entry = &printers[i];
    }
    if (!entry) {
      if (printerCount >= MAX_PRINTERS) continue;
      entry = &printers[printerCount++];
      entry->ip = ip;
      entry->port = port;
    }
    entry->busy = fields[3][0] == '1';
    strncpy(entry->name, fields[4], sizeof(entry->name) - 1);
    entry->name[sizeof(entry->name) - 1] = 0;
    strncpy(entry->status, fields[5], sizeof(entry->status) - 1);
    entry->status[sizeof(entry->status) - 1] = 0;
    entry->seen = millis();
  }
}

void dropOldPrinters() {
  uint8_t kept = 0;
  for (uint8_t i = 0; i < printerCount; i++) {
    if (millis() - printers[i].seen < PRINTER_TIMEOUT) printers[kept++] = printers[i];
  }
  printerCount = kept;
  // nach Namen sortieren, damit die Liste nicht springt
  for (uint8_t i = 1; i < printerCount; i++) {
    for (uint8_t j = i; j > 0 && strcasecmp(printers[j - 1].name, printers[j].name) > 0; j--) {
      Printer swap = printers[j];
      printers[j] = printers[j - 1];
      printers[j - 1] = swap;
    }
  }
}

// ------------------------------------------------------------ Auswahl

int entryCount() { return printerCount + 1; }  // + "WLAN einrichten"

void drawChooser() {
  char line[21];
  showRow(0, printerCount ? T_TITLE : (millis() - modeSince < 2 * SEARCH_INTERVAL ? T_SEARCH : T_NONE));
  int visible = rows - 1;
  if (visible < 1) visible = 1;
  if (cursor < top) top = cursor;
  if (cursor >= top + visible) top = cursor - visible + 1;
  for (int r = 0; r < visible && r + 1 < rows; r++) {
    int index = top + r;
    char mark = index == cursor ? '>' : ' ';
    if (index < printerCount) {
      composeRow(line, mark, printers[index].name, printers[index].busy ? T_BUSY : printers[index].status);
    } else if (index == printerCount) {
      composeRow(line, mark, T_WIFI_SETUP, "");
    } else {
      line[0] = 0;
    }
    showRow(r + 1, line);
  }
}

void enterChooser() {
  if (client.connected()) client.stop();
  eventCount = 0;
  mode = MODE_CHOOSE;
  modeSince = millis();
  // verspaetete Quittungen aus der Durchreiche verwerfen
  delay(50);
  while (Serial.available()) Serial.read();
  nanoLength = 0;
  startNanoScreen();
  search();
  drawChooser();
}

bool connectTarget() {
  client.stop();
  client.setNoDelay(true);
  client.setTimeout(3000);
  if (!client.connect(targetIp, targetPort)) return false;
  client.setNoDelay(true);
  client.keepAlive(10, 5, 3);
  while (Serial.available()) Serial.read();
  nanoLength = 0;
  mode = MODE_BRIDGE;
  modeSince = millis();
  return true;
}

void choose() {
  if (cursor == printerCount) {
    startSetup(true);
    return;
  }
  if (cursor > printerCount) return;
  Printer &p = printers[cursor];
  if (p.busy) {
    showRow(0, T_BUSY);
    delay(1000);
    drawChooser();
    return;
  }
  targetIp = p.ip;
  targetPort = p.port;
  strcpy(targetName, p.name);
  lostSince = millis();
  showScreen(T_CONNECTING, targetName);
  if (!connectTarget()) {
    showScreen(T_FAILED, targetName);
    delay(1500);
    enterChooser();
  }
}

void handleEvent(const char *payload) {
  if (mode != MODE_CHOOSE) return;
  if (payload[0] == 'R') {
    int steps = atoi(payload + 1);
    if (ENCODER_REVERSE) steps = -steps;
    cursor = constrain(cursor + steps, 0, entryCount() - 1);
    drawChooser();
  } else if (payload[0] == 'S') {
    choose();
  } else if (payload[0] == 'H') {
    search();
  } else if (payload[0] == 'I') {
    startNanoScreen();
    drawChooser();
  }
}

// ------------------------------------------------------------ Durchreiche

char netLine[48];
uint8_t netLength = 0;

// Dienst -> Nano zeilenweise, damit "X" (Drucker wechseln) erkannt wird
void bridgeFromNet() {
  while (client.available()) {
    char c = client.read();
    if (netLength < sizeof(netLine)) netLine[netLength++] = c;
    if (c != '\n') {
      if (netLength == sizeof(netLine)) {  // ueberlange Zeile: unveraendert weiter
        Serial1.write((const uint8_t *)netLine, netLength);
        netLength = 0;
      }
      continue;
    }
    if (netLength >= 5 && memcmp(netLine, "X*58", 4) == 0) {
      netLength = 0;
      enterChooser();
      return;
    }
    Serial1.write((const uint8_t *)netLine, netLength);
    netLength = 0;
  }
}

// Nano -> Dienst unveraendert
void bridgeFromNano() {
  uint8_t chunk[64];
  size_t length = 0;
  while (Serial.available() && length < sizeof(chunk)) chunk[length++] = Serial.read();
  if (length) client.write(chunk, length);
}

// ------------------------------------------------------------ main

void setup() {
  // RX vom Nano auf GPIO13 (D7), TX zum Nano ueber UART1 auf GPIO2 (D4).
  // GPIO1/3 bleiben beim USB-Chip des ESP, GPIO15 bleibt frei (Startpin).
  Serial.begin(SERIAL_BAUD, SERIAL_8N1, SERIAL_RX_ONLY);
  Serial.swap();
  Serial1.begin(SERIAL_BAUD);

  snprintf(apName, sizeof(apName), "MoonrakerLCD-%06X", ESP.getChipId());
  loadSettings();
  forgetScreen();

  // der Nano startet gleichzeitig; bis zu 3 s auf ihn warten
  unsigned long start = millis();
  while (!nanoFound && millis() - start < 3000) {
    sendNano("?");
    delay(200);
  }
  startNanoScreen();

  udp.begin(LOCAL_UDP_PORT);
  if (!settings.ssid[0]) {
    startSetup(false);
    return;
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);  // sonst bis zu 100 ms Verzoegerung je Quittung
  WiFi.hostname(apName);
  WiFi.begin(settings.ssid, settings.password);
  mode = MODE_WIFI;
  modeSince = millis();
  showScreen(T_WIFI_CONNECT, settings.ssid);
}

void loop() {
  char payload[40];
  switch (mode) {
    case MODE_WIFI:
      if (WiFi.status() == WL_CONNECTED) {
        enterChooser();
      } else if (millis() - modeSince >= WIFI_TIMEOUT) {
        startSetup(false);
      }
      while (readNano(payload, sizeof(payload))) {
        if (payload[0] == 'I') parseIdent(payload);
      }
      pingNano();
      break;

    case MODE_SETUP: {
      dns.processNextRequest();
      web.handleClient();
      bool leave = false;
      while (readNano(payload, sizeof(payload))) {
        if (payload[0] == 'I') parseIdent(payload);
        if (payload[0] == 'S') leave = true;  // Klick: Einrichtung abbrechen
      }
      // gespeichertes WLAN wieder da und niemand richtet ein: weiter zur Auswahl
      if (!setupManual && WiFi.status() == WL_CONNECTED && WiFi.softAPgetStationNum() == 0 &&
          millis() - modeSince > 10000) {
        leave = true;
      }
      if (leave && settings.ssid[0]) {
        stopSetup();
        WiFi.setSleepMode(WIFI_NONE_SLEEP);
        WiFi.begin(settings.ssid, settings.password);
        mode = MODE_WIFI;
        modeSince = millis();
        showScreen(T_WIFI_CONNECT, settings.ssid);
      }
      pingNano();
      break;
    }

    case MODE_CHOOSE:
      while (readNano(payload, sizeof(payload))) queueEvent(payload);
      while (eventCount && mode == MODE_CHOOSE) {
        char event[12];
        strcpy(event, events[0]);
        eventCount--;
        memmove(events[0], events[1], eventCount * sizeof(events[0]));
        handleEvent(event);
      }
      if (mode != MODE_CHOOSE) break;
      receiveAnswers();
      if (millis() - lastSearch >= SEARCH_INTERVAL) {
        dropOldPrinters();
        if (cursor >= entryCount()) cursor = entryCount() - 1;
        search();
      }
      drawChooser();
      pingNano();
      break;

    case MODE_BRIDGE:
      if (!client.connected()) {
        // sofort wieder getrennt (z. B. abgewiesen) zaehlt zur alten Wartezeit
        if (millis() - modeSince > 5000) lostSince = millis();
        mode = MODE_LOST;
        modeSince = millis();
        startNanoScreen();
        showScreen(T_LOST, targetName);
        break;
      }
      bridgeFromNet();
      if (mode == MODE_BRIDGE) bridgeFromNano();
      break;

    case MODE_LOST:
      while (readNano(payload, sizeof(payload))) {
        if (payload[0] == 'S') {  // Klick: gleich zur Auswahl
          enterChooser();
          return;
        }
      }
      if (WiFi.status() == WL_CONNECTED && connectTarget()) break;
      if (millis() - lostSince >= RECONNECT_TIME) {
        enterChooser();
        break;
      }
      pingNano();
      delay(500);
      break;
  }
  yield();
}
