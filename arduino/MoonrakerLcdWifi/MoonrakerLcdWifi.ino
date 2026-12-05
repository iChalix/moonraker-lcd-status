/*
  MoonrakerLcdWifi - Moonraker-LCD im WLAN (ESP8266)

  Ein Wemos D1 Mini / D1 Mini Pro steuert LCD und Drehgeber direkt und spricht
  mit dem Dienst auf dem Pi ueber WLAN dasselbe Protokoll wie der Nano-Sketch
  ueber USB. Er sucht im Netz nach Druckern (Dienste mit "port = listen://"),
  zeigt eine Auswahl und verbindet sich mit dem gewaehlten.

  Verdrahtung:

    LCD (PCF8574)   VCC -> 5V    GND -> G    SDA -> D2 (GPIO4)   SCL -> D1 (GPIO5)
    Drehgeber       +   -> 3V3   GND -> G    CLK -> D5 (GPIO14)  DT  -> D6 (GPIO12)
                                             SW  -> D7 (GPIO13)
    D0 (GPIO16) ist dauerhaft HIGH: 3,3 V fuer die LV-Seite eines Pegelwandlers.

  Pegel: Die PCF8574-Platine zieht SDA/SCL meist mit 4,7k auf 5 V. Sauber ist
  ein Pegelwandler (LV1/LV2 an D2/D1, HV1/HV2 an SDA/SCL, HV an 5V, LV an D0)
  oder die beiden Pullups der Platine durch 4,7k nach 3,3 V zu ersetzen.
  Den Drehgeber an 3V3, nicht an 5V. D3, D4 und D8 frei lassen (Startpins).

  Erster Start: Ohne gespeichertes WLAN oeffnet der ESP das Netz
  "MoonrakerLCD-xxxxxx". Damit verbinden, die Seite 192.168.4.1 oeffnet sich
  (sonst im Browser aufrufen), WLAN waehlen, Passwort eingeben, speichern.

  Bauen und flashen ohne IDE (auch Apple Silicon): scripts/esp.sh build / flash
  Arduino-IDE: Board "LOLIN(WEMOS) D1 mini Pro" bzw. "... D1 mini (clone)",
  ESP8266-Core 3.x. Keine Zusatzbibliotheken noetig. Protokoll: docs/protokoll.md
  Meldungen zur Fehlersuche: USB-Seriell mit 115200 Baud.
*/

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <WiFiUdp.h>
#include <EEPROM.h>
#include <Wire.h>

// ------------------------------------------------------------ Einstellungen

#define LCD_COLS 20
#define LCD_ROWS 4
// 0 = I2C-Adresse selbst suchen (0x20-0x27, 0x38-0x3F), sonst fest, z. B. 0x27
#define LCD_ADDRESS 0
#define I2C_CLOCK 100000

#define PIN_SDA 4         // D2
#define PIN_SCL 5         // D1
#define PIN_LV_POWER 16   // D0, -1 = nicht schalten
#define ENCODER_CLK 14    // D5
#define ENCODER_DT 12     // D6
#define ENCODER_SW 13     // D7
// Flanken pro Rastung: 0 = selbst erkennen, sonst fest 4 oder 2
#define ENCODER_STEPS 0
#define ENCODER_REVERSE 0  // 1 = Drehrichtung in der Druckerauswahl umkehren

#define DISCOVERY_PORT 7131     // UDP, Rundfrage an die Dienste
#define LOCAL_UDP_PORT 7132     // hier kommen die Antworten an
#define SEARCH_INTERVAL 3000UL  // so oft fragen, solange die Auswahl offen ist
#define PRINTER_TIMEOUT 10000UL // ohne Antwort verschwindet ein Drucker
#define MAX_PRINTERS 8
#define WIFI_TIMEOUT 30000UL    // so lange beim Start aufs WLAN warten
#define RECONNECT_TIME 15000UL  // Verbindung weg: so lange neu versuchen
#define HOST_TIMEOUT 30000UL    // ohne Nachricht vom Dienst wird das Display dunkel
#define CHOOSER_DARK 30000UL    // Auswahl ohne Bedienung: danach dunkel, 0 = immer hell

#define FIRMWARE_VERSION "esp-1.1.0"
#define PROTOCOL_VERSION "1"
#define LOG_BAUD 115200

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
#define T_CLICK_SETUP "Klick: einrichten"

// ---------------------------------------------------------------- Konstanten

#define BUTTON_DEBOUNCE 30UL
#define BUTTON_LONG 800UL
#define ROTATE_REPORT 30UL
#define ENCODER_REST 500UL
#define LCD_RETRY 2000UL

// PCF8574: P0=RS P1=RW P2=E P3=Beleuchtung P4..P7=D4..D7
#define PCF_RS 0x01
#define PCF_E 0x04
#define PCF_BL 0x08

#define LOG(...) Serial.printf(__VA_ARGS__)

// ------------------------------------------------------------ Zustand

enum Mode { MODE_WIFI, MODE_SETUP, MODE_CHOOSE, MODE_SESSION, MODE_LOST };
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

int cursor = 0;               // Auswahl: Index in der Liste (Drucker + "WLAN einrichten")
int top = 0;                  // erste sichtbare Zeile der Liste
unsigned long lastSearch = 0, modeSince = 0, lastAttempt = 0;
unsigned long lostSince = 0;  // seit wann die Verbindung zum Drucker fehlt
unsigned long lastInput = 0;  // letzte Bedienung, fuer CHOOSER_DARK
IPAddress targetIp;
uint16_t targetPort = 0;
char targetName[21] = "";
char apName[24];
bool setupManual = false;     // ueber das Menue geoeffnet, nicht wegen fehlendem WLAN

// -------------------------------------------------------------------- LCD

uint8_t lcdAddress = 0;    // 0 = kein Display gefunden
bool backlight = true;     // Wunsch des Dienstes
bool asleep = false;       // dunkel: Dienst schweigt oder Auswahl unbedient
unsigned long lcdRetryAt = 0;

uint8_t want[LCD_ROWS][LCD_COLS];  // Sollinhalt (Codes wie im Protokoll)
uint32_t dirty[LCD_ROWS];          // Bit je Spalte: muss neu geschrieben werden
uint8_t glyphs[8][8];
uint8_t glyphDirty = 0;
int8_t hwRow = -1, hwCol = -1;     // wo der Schreibzeiger des LCD steht

uint8_t lightBit() { return (backlight && !asleep) ? PCF_BL : 0; }

bool probe(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

bool pcfWrite(uint8_t value) {
  Wire.beginTransmission(lcdAddress);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

void lcdLost() {
  if (lcdAddress) LOG("LCD an 0x%02X antwortet nicht mehr\n", lcdAddress);
  lcdAddress = 0;
  lcdRetryAt = millis() + LCD_RETRY;
}

void queueNibble(uint8_t high, uint8_t rs) {
  uint8_t base = (high & 0xF0) | rs | lightBit();
  Wire.write(base);
  Wire.write((uint8_t)(base | PCF_E));
  Wire.write(base);
}

void lcdSend(uint8_t value, uint8_t rs) {
  if (!lcdAddress) return;
  Wire.beginTransmission(lcdAddress);
  queueNibble(value, rs);
  queueNibble((uint8_t)(value << 4), rs);
  if (Wire.endTransmission() != 0) lcdLost();
}

void lcdCommand(uint8_t value) { lcdSend(value, 0); }

void lcdNibble(uint8_t high) {
  if (!lcdAddress) return;
  Wire.beginTransmission(lcdAddress);
  queueNibble(high, 0);
  if (Wire.endTransmission() != 0) lcdLost();
}

void markAllDirty() {
  for (uint8_t r = 0; r < LCD_ROWS; r++) dirty[r] = (1UL << LCD_COLS) - 1;
  glyphDirty = 0xFF;
  hwRow = hwCol = -1;
}

// Initialisierung aus jedem Zustand heraus, ohne den Inhalt zu loeschen
void lcdInit() {
  lcdNibble(0x30); delay(5);
  lcdNibble(0x30); delay(1);
  lcdNibble(0x30); delay(1);
  lcdNibble(0x20); delay(1);
  lcdCommand(0x28);                  // 4 Bit, 2 Zeilen (gilt auch fuer 4), 5x8
  lcdCommand(asleep ? 0x08 : 0x0C);  // Display an/aus, kein Cursor
  lcdCommand(0x06);                  // Zeiger wandert nach rechts
  markAllDirty();
}

void lcdSearch() {
  if (LCD_ADDRESS) {
    if (probe(LCD_ADDRESS)) lcdAddress = LCD_ADDRESS;
  } else {
    for (uint8_t i = 0; i < 16 && !lcdAddress; i++) {
      uint8_t address = i < 8 ? 0x27 - i : 0x3F - (i - 8);
      if (probe(address)) lcdAddress = address;
    }
  }
  if (lcdAddress) {
    LOG("LCD an 0x%02X\n", lcdAddress);
    delay(50);
    lcdInit();
  } else {
    lcdRetryAt = millis() + LCD_RETRY;
  }
}

// Pro Aufruf hoechstens ein Zeichen schreiben: loop() bleibt schnell
void lcdStep() {
  if (!lcdAddress) {
    if ((long)(millis() - lcdRetryAt) >= 0) lcdSearch();
    return;
  }
  if (glyphDirty) {
    for (uint8_t n = 0; n < 8; n++) {
      if (!(glyphDirty & (1 << n))) continue;
      lcdCommand(0x40 | (n << 3));
      for (uint8_t i = 0; i < 8; i++) lcdSend(glyphs[n][i], PCF_RS);
      if (lcdAddress) glyphDirty &= ~(1 << n);
      hwRow = hwCol = -1;
      return;
    }
  }
  for (uint8_t r = 0; r < LCD_ROWS; r++) {
    if (!dirty[r]) continue;
    for (uint8_t c = 0; c < LCD_COLS; c++) {
      if (!(dirty[r] & (1UL << c))) continue;
      if (hwRow != r || hwCol != c) {
        static const uint8_t base[4] = {0x00, 0x40, LCD_COLS, 0x40 + LCD_COLS};
        lcdCommand(0x80 | (base[r] + c));
      }
      uint8_t code = want[r][c];
      if (code >= 0x80 && code <= 0x87) code -= 0x80;  // eigene Zeichen 0-7
      lcdSend(code, PCF_RS);
      if (!lcdAddress) return;
      dirty[r] &= ~(1UL << c);
      hwRow = r;
      hwCol = c + 1;
      if (hwCol >= LCD_COLS) hwRow = hwCol = -1;
      return;
    }
  }
}

bool lcdBusy() {
  if (!lcdAddress) return false;
  if (glyphDirty) return true;
  for (uint8_t r = 0; r < LCD_ROWS; r++) {
    if (dirty[r]) return true;
  }
  return false;
}

// Alles ausstehende schreiben, z. B. bevor etwas blockiert
void lcdFlush() {
  unsigned long start = millis();
  while (lcdBusy() && millis() - start < 500) {
    lcdStep();
    yield();
  }
}

// Warten, ohne das Display anzuhalten
void waitMs(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    lcdStep();
    yield();
  }
}

void setCell(uint8_t row, uint8_t col, uint8_t code) {
  if (want[row][col] == code) return;
  want[row][col] = code;
  dirty[row] |= 1UL << col;
}

void setRow(uint8_t row, const char *text, uint8_t length) {
  for (uint8_t c = 0; c < LCD_COLS; c++) {
    setCell(row, c, c < length ? (uint8_t)text[c] : ' ');
  }
}

void clearRows() {
  for (uint8_t r = 0; r < LCD_ROWS; r++) setRow(r, "", 0);
}

void setAsleep(bool value) {
  if (asleep == value) return;
  asleep = value;
  lcdCommand(asleep ? 0x08 : 0x0C);
}

void setBacklight(bool value) {
  backlight = value;
  if (lcdAddress && !pcfWrite(lightBit())) lcdLost();
}

// ------------------------------------------------------------ eigene Anzeige

void showRow(uint8_t row, const char *text) {
  if (row >= LCD_ROWS) return;
  char line[LCD_COLS];
  size_t length = strnlen(text, LCD_COLS);
  for (size_t i = 0; i < length; i++) {
    uint8_t c = (uint8_t)text[i];
    line[i] = (c < 0x20 || c > 0x7D) ? '?' : (char)c;
  }
  setRow(row, line, length);
}

void showScreen(const char *a, const char *b = "", const char *c = "", const char *d = "") {
  const char *lines[4] = {a, b, c, d};
  for (uint8_t i = 0; i < LCD_ROWS && i < 4; i++) showRow(i, lines[i]);
}

// Text links, Zusatz rechtsbuendig in einer Zeile
void composeRow(char *out, char mark, const char *left, const char *right) {
  memset(out, ' ', LCD_COLS);
  out[LCD_COLS] = 0;
  out[0] = mark;
  size_t rightLength = strnlen(right, LCD_COLS - 2);
  size_t room = LCD_COLS - 1 - (rightLength ? rightLength + 1 : 0);
  size_t leftLength = strnlen(left, room);
  memcpy(out + 1, left, leftLength);
  memcpy(out + LCD_COLS - rightLength, right, rightLength);
}

// Nach einer Sitzung: hell, leer, keine Wuensche des Dienstes mehr
void localScreen() {
  setAsleep(false);
  setBacklight(true);
  clearRows();
}

// --------------------------------------------------------------- Protokoll

const char HEX_DIGITS[] = "0123456789ABCDEF";

uint8_t checksum(const char *payload, size_t length) {
  uint8_t sum = 0;
  for (size_t i = 0; i < length; i++) sum ^= (uint8_t)payload[i];
  return sum;
}

int8_t hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

// Nachricht an den Dienst, als ein TCP-Paket
void sendMessage(const char *payload) {
  if (mode != MODE_SESSION || !client.connected()) return;
  char out[48];
  size_t length = strnlen(payload, sizeof(out) - 4);
  uint8_t sum = checksum(payload, length);
  memcpy(out, payload, length);
  out[length] = '*';
  out[length + 1] = HEX_DIGITS[sum >> 4];
  out[length + 2] = HEX_DIGITS[sum & 15];
  out[length + 3] = '\n';
  client.write((const uint8_t *)out, length + 4);
}

void sendIdent() {
  char text[40];
  char address[3] = {HEX_DIGITS[lcdAddress >> 4], HEX_DIGITS[lcdAddress & 15], 0};
  // MLS = Kennung, daran erkennt der Dienst das Display
  snprintf(text, sizeof(text), "IMLS %s %s %d %d %s", PROTOCOL_VERSION, FIRMWARE_VERSION,
           LCD_COLS, LCD_ROWS, address);
  sendMessage(text);
}

bool handleGlyph(const char *text, uint8_t length) {
  if (length != 17 || text[0] < '0' || text[0] > '7') return false;
  uint8_t pattern[8];
  for (uint8_t i = 0; i < 8; i++) {
    int8_t high = hexValue(text[1 + i * 2]);
    int8_t low = hexValue(text[2 + i * 2]);
    if (high < 0 || low < 0) return false;
    pattern[i] = ((high << 4) | low) & 0x1F;
  }
  uint8_t n = text[0] - '0';
  memcpy(glyphs[n], pattern, 8);
  glyphDirty |= 1 << n;
  return true;
}

bool handleCommand(const char *text, uint8_t length) {
  switch (text[0]) {
    case 'L':  // Zeile: L<Zeile><Text>
      if (length < 2 || text[1] < '0' || text[1] >= '0' + LCD_ROWS) return false;
      setRow(text[1] - '0', text + 2, length - 2);
      return true;
    case 'G':  // eigenes Zeichen: G<0-7><16 Hex-Ziffern>
      return handleGlyph(text + 1, length - 1);
    case 'B':  // Beleuchtung: B0 / B1
      if (length != 2) return false;
      setBacklight(text[1] == '1');
      return true;
    case 'C':  // alles loeschen
      clearRows();
      return true;
    case 'Z':  // LCD neu initialisieren und alles neu schreiben
      if (lcdAddress) lcdInit();
      return true;
    case 'P':  // Lebenszeichen
      return true;
  }
  return false;
}

#define BUFFER_SIZE 40
char buffer[BUFFER_SIZE];
uint8_t bufferLength = 0;
bool bufferOverflow = false;
unsigned long lastHost = 0;

void enterChooser();

void handleLine() {
  if (bufferOverflow || bufferLength < 4 || buffer[bufferLength - 3] != '*') {
    sendMessage("NF");  // Format
    return;
  }
  int8_t high = hexValue(buffer[bufferLength - 2]);
  int8_t low = hexValue(buffer[bufferLength - 1]);
  uint8_t length = bufferLength - 3;
  if (high < 0 || low < 0 || checksum(buffer, length) != (uint8_t)((high << 4) | low)) {
    sendMessage("NC");  // Pruefsumme
    return;
  }
  lastHost = millis();
  if (asleep) {
    setAsleep(false);
    setBacklight(backlight);
  }
  if (buffer[0] == '?') {
    sendIdent();
    return;
  }
  if (buffer[0] == 'X' && length == 1) {  // Dienst gibt das Display frei, keine Quittung
    LOG("Dienst gibt das Display frei\n");
    enterChooser();
    return;
  }
  buffer[length] = 0;
  sendMessage(handleCommand(buffer, length) ? "K" : "NU");  // unbekannt/ungueltig
}

// Hoechstens eine Zeile je Aufruf, dazwischen schreibt lcdStep()
void sessionStep() {
  while (client.available()) {
    char c = client.read();
    if (c == '\r') continue;
    if (c == '\n') {
      bool line = bufferLength || bufferOverflow;
      if (line) handleLine();
      bufferLength = 0;
      bufferOverflow = false;
      if (line) return;
      continue;
    }
    if (bufferLength < BUFFER_SIZE - 1) buffer[bufferLength++] = c;
    else bufferOverflow = true;
  }
}

// --------------------------------------------------------------- Drehgeber

volatile int8_t encoderDetents = 0;
volatile int8_t encoderAccu = 0;
volatile uint8_t encoderState = 3;
volatile bool encoderHalf = ENCODER_STEPS == 2;  // 2 Flanken pro Rastung
volatile unsigned long encoderChanged = 0;

// Bis zur Raststellung aufgelaufene Flanken als Rastung werten
void IRAM_ATTR encoderCount() {
  int8_t need = encoderHalf ? 1 : 2;
  if (encoderAccu >= need) encoderDetents++;
  else if (encoderAccu <= -need) encoderDetents--;
  encoderAccu = 0;
}

// Zustandstabelle: Kontaktprellen hebt sich auf, gezaehlt wird erst in der
// Raststellung. Verlorene Flanken koennen sich so nicht aufsummieren.
void IRAM_ATTR encoderISR() {
  static const int8_t table[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t now = (GPIP(ENCODER_CLK) << 1) | GPIP(ENCODER_DT);
  if (now == encoderState) return;
  encoderAccu += table[(encoderState << 2) | now];
  encoderState = now;
  encoderChanged = millis();
  if (now == 3 || (encoderHalf && now == 0)) encoderCount();
}

// Ruht der Drehgeber laenger mit CLK und DT LOW, hat er 2 Flanken pro Rastung
void encoderDetect() {
#if ENCODER_STEPS == 0
  if (encoderHalf) return;
  noInterrupts();
  if (encoderState == 0 && millis() - encoderChanged >= ENCODER_REST) {
    encoderHalf = true;
    encoderCount();
  }
  interrupts();
#endif
}

int encoderTake() {
  static unsigned long last = 0;
  encoderDetect();
  if (millis() - last < ROTATE_REPORT) return 0;
  noInterrupts();
  int8_t detents = encoderDetents;
  encoderDetents = 0;
  interrupts();
  if (detents) last = millis();
  return detents;
}

// 'S' = kurzer Klick (beim Loslassen), 'H' = lang gehalten, 0 = nichts
char buttonTake() {
  static bool pressed = false, raw = false, longSent = false;
  static unsigned long changed = 0, since = 0;
  bool now = digitalRead(ENCODER_SW) == LOW;
  if (now != raw) {
    raw = now;
    changed = millis();
  }
  if (raw != pressed && millis() - changed >= BUTTON_DEBOUNCE) {
    pressed = raw;
    if (pressed) {
      since = millis();
      longSent = false;
    } else if (!longSent) {
      return 'S';
    }
  }
  if (pressed && !longSent && millis() - since >= BUTTON_LONG) {
    longSent = true;
    return 'H';
  }
  return 0;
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
  LOG("WLAN \"%s\" gespeichert, Neustart\n", settings.ssid);
  showScreen(T_WIFI_SETUP, T_SAVED);
  lcdFlush();
  waitMs(1000);
  ESP.restart();
}

void startSetup(bool manual) {
  LOG("Einrichtung: Netz %s%s\n", apName, manual ? " (von Hand)" : "");
  if (client.connected()) client.stop();
  setupManual = manual;
  mode = MODE_SETUP;
  modeSince = millis();
  WiFi.disconnect();
  // weiter mit dem gespeicherten WLAN versuchen: ist es wieder da, geht es ohne Einrichtung weiter
  WiFi.mode(settings.ssid[0] ? WIFI_AP_STA : WIFI_AP);
  if (settings.ssid[0]) WiFi.begin(settings.ssid, settings.password);
  WiFi.softAP(apName);
  dns.start(53, "*", WiFi.softAPIP());
  web.begin();
  localScreen();
  showScreen(T_WIFI_SETUP, T_SETUP_NET, apName, T_SETUP_PAGE);
}

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);  // sonst bis zu 100 ms Verzoegerung je Quittung
  WiFi.hostname(apName);
  WiFi.begin(settings.ssid, settings.password);
  mode = MODE_WIFI;
  modeSince = millis();
  localScreen();
  showScreen(T_WIFI_CONNECT, settings.ssid, "", T_CLICK_SETUP);
}

void leaveSetup() {
  if (!settings.ssid[0]) return;
  web.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  connectWifi();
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
      LOG("Drucker %s auf %s:%u\n", fields[4], ip.toString().c_str(), port);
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
  char line[LCD_COLS + 1];
  showRow(0, printerCount ? T_TITLE : (millis() - modeSince < 2 * SEARCH_INTERVAL ? T_SEARCH : T_NONE));
  int visible = LCD_ROWS - 1;
  if (cursor < top) top = cursor;
  if (cursor >= top + visible) top = cursor - visible + 1;
  for (int r = 0; r < visible; r++) {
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
  mode = MODE_CHOOSE;
  modeSince = lastInput = millis();
  localScreen();
  search();
  drawChooser();
}

bool connectTarget() {
  client.stop();
  client.setTimeout(2000);
  if (!client.connect(targetIp, targetPort)) return false;
  client.setNoDelay(true);
  client.keepAlive(10, 5, 3);
  LOG("verbunden mit %s (%s:%u)\n", targetName, targetIp.toString().c_str(), targetPort);
  bufferLength = 0;
  bufferOverflow = false;
  backlight = true;
  lastHost = millis();
  mode = MODE_SESSION;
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
    waitMs(1000);
    return;
  }
  targetIp = p.ip;
  targetPort = p.port;
  strcpy(targetName, p.name);
  lostSince = millis();
  showScreen(T_CONNECTING, targetName);
  lcdFlush();
  if (!connectTarget()) {
    LOG("keine Verbindung zu %s\n", targetName);
    showScreen(T_FAILED, targetName);
    waitMs(1500);
    enterChooser();
  }
}

// ------------------------------------------------------------ Bedienung

void handleInput(char kind, int steps) {
  lastInput = millis();
  if (mode == MODE_CHOOSE && asleep) {  // nur wecken, nichts auswaehlen
    LOG("Auswahl wieder hell\n");
    setAsleep(false);
    setBacklight(backlight);
    search();
    return;
  }
  if (mode == MODE_SESSION) {
    char text[8];
    if (kind == 'R') snprintf(text, sizeof(text), "R%d", steps);
    else snprintf(text, sizeof(text), "%c", kind);
    sendMessage(text);
    return;
  }
  switch (mode) {
    case MODE_WIFI:
      if (kind == 'S') startSetup(true);  // falsches WLAN: von Hand einrichten
      break;
    case MODE_SETUP:
      if (kind == 'S') leaveSetup();       // Klick: Einrichtung abbrechen
      break;
    case MODE_CHOOSE:
      if (kind == 'R') {
        if (ENCODER_REVERSE) steps = -steps;
        cursor = constrain(cursor + steps, 0, entryCount() - 1);
        drawChooser();
      } else if (kind == 'S') {
        choose();
      } else if (kind == 'H') {
        search();
      }
      break;
    case MODE_LOST:
      if (kind == 'S') enterChooser();     // Klick: gleich zur Auswahl
      break;
    default:
      break;
  }
}

void pollInput() {
  int steps = encoderTake();
  if (steps) handleInput('R', steps);
  char button = buttonTake();
  if (button) handleInput(button, 0);
}

// ------------------------------------------------------------ main

void setup() {
  Serial.begin(LOG_BAUD);
  LOG("\nMoonraker-LCD WLAN " FIRMWARE_VERSION "\n");
#if PIN_LV_POWER >= 0
  pinMode(PIN_LV_POWER, OUTPUT);
  digitalWrite(PIN_LV_POWER, HIGH);
  delay(20);
#endif

  pinMode(ENCODER_CLK, INPUT_PULLUP);
  pinMode(ENCODER_DT, INPUT_PULLUP);
  pinMode(ENCODER_SW, INPUT_PULLUP);
  encoderState = (GPIP(ENCODER_CLK) << 1) | GPIP(ENCODER_DT);
  encoderChanged = millis();
  attachInterrupt(digitalPinToInterrupt(ENCODER_CLK), encoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENCODER_DT), encoderISR, CHANGE);

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(I2C_CLOCK);
  memset(want, ' ', sizeof(want));
  showScreen("Moonraker LCD WLAN", FIRMWARE_VERSION);
  lcdSearch();
  if (!lcdAddress) LOG("kein LCD am I2C-Bus (SDA D2, SCL D1)\n");

  snprintf(apName, sizeof(apName), "MoonrakerLCD-%06X", ESP.getChipId());
  loadSettings();
  WiFi.persistent(false);
  web.on("/", handleRoot);
  web.on("/save", HTTP_POST, handleSave);
  web.onNotFound([]() {
    web.sendHeader("Location", "http://192.168.4.1/", true);
    web.send(302, "text/plain", "");
  });
  udp.begin(LOCAL_UDP_PORT);
  lcdFlush();

  if (!settings.ssid[0]) {
    startSetup(false);
    return;
  }
  LOG("WLAN \"%s\"\n", settings.ssid);
  connectWifi();
}

void loop() {
  pollInput();
  switch (mode) {
    case MODE_WIFI:
      if (WiFi.status() == WL_CONNECTED) {
        LOG("im WLAN als %s\n", WiFi.localIP().toString().c_str());
        enterChooser();
      } else if (millis() - modeSince >= WIFI_TIMEOUT) {
        startSetup(false);
      }
      break;

    case MODE_SETUP:
      dns.processNextRequest();
      web.handleClient();
      // gespeichertes WLAN wieder da und niemand richtet ein: weiter zur Auswahl
      if (!setupManual && WiFi.status() == WL_CONNECTED && WiFi.softAPgetStationNum() == 0 &&
          millis() - modeSince > 10000) {
        leaveSetup();
      }
      break;

    case MODE_CHOOSE:
      receiveAnswers();
      if (millis() - lastSearch >= SEARCH_INTERVAL) {
        dropOldPrinters();
        if (cursor >= entryCount()) cursor = entryCount() - 1;
        search();
      }
      drawChooser();
      // kein Drucker gewaehlt: nach CHOOSER_DARK ohne Bedienung dunkel
      if (CHOOSER_DARK && !asleep && millis() - lastInput >= CHOOSER_DARK) {
        LOG("Auswahl dunkel\n");
        setAsleep(true);
        setBacklight(backlight);  // schaltet die Beleuchtung aus, der Wunsch bleibt
      }
      break;

    case MODE_SESSION:
      if (!client.connected() && !client.available()) {
        LOG("Verbindung zu %s verloren\n", targetName);
        // sofort wieder getrennt (z. B. abgewiesen) zaehlt zur alten Wartezeit
        if (millis() - modeSince > 5000) lostSince = millis();
        mode = MODE_LOST;
        modeSince = lastAttempt = millis();
        localScreen();
        showScreen(T_LOST, targetName);
        break;
      }
      sessionStep();
      if (mode == MODE_SESSION && !asleep && millis() - lastHost >= HOST_TIMEOUT) {
        setAsleep(true);
        setBacklight(backlight);  // schaltet die Beleuchtung aus, der Wunsch bleibt
      }
      break;

    case MODE_LOST:
      if (millis() - lastAttempt >= 1000) {
        lcdFlush();
        lastAttempt = millis();
        if (WiFi.status() == WL_CONNECTED && connectTarget()) break;
      }
      if (millis() - lostSince >= RECONNECT_TIME) enterChooser();
      break;
  }
  lcdStep();
  yield();
}
