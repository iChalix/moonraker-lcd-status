#include "WifiUpdate.h"
#include "UpdateMark.h"

#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>

// Die neue Firmware gilt erst als gut, wenn sie läuft und das WLAN steht (updateConfirmBoot).
// Stürzt sie vorher ab, startet das Display wieder mit der alten.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

constexpr int MAX_WRONG = 5;             // falsche Codes, danach nimmt die Ansicht nichts mehr an
constexpr uint32_t CONFIRM_MS = 15000;
constexpr uint32_t DARK_MS = 400;        // so lange hat die Oberfläche, das Bild dunkel zu schalten

portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
UpdateState shared;
volatile bool wanted = false;
volatile uint32_t session = 0;           // zählt bei jedem Öffnen hoch
TaskHandle_t task = nullptr;

// Nur im Update-Task
WebServer server(80);
MarkFinder mark;
uint8_t *image = nullptr;                // die ganze Datei im PSRAM, nullptr = direkt in den Flash
int wrong = 0;
int answer = 500;
char reason[64] = "";

void setStep(UpdateStep step, int percent) {
  portENTER_CRITICAL(&mux);
  shared.step = step;
  shared.percent = percent;
  portEXIT_CRITICAL(&mux);
}

void freeImage() {
  heap_caps_free(image);
  image = nullptr;
}

void fail(int status, const char *why) {
  if (Update.isRunning()) Update.abort();
  freeImage();
  answer = status;
  strlcpy(reason, why, sizeof(reason));
  const UpdateStep step = wrong >= MAX_WRONG ? UpdateStep::Blocked : UpdateStep::Waiting;
  portENTER_CRITICAL(&mux);
  shared.step = step;
  shared.percent = 0;
  strlcpy(shared.error, why, sizeof(shared.error));
  portEXIT_CRITICAL(&mux);
}

const char PAGE[] = R"HTML(<!DOCTYPE html><html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>KlipperKnob Update</title><style>
body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:24px;max-width:480px}
h1{font-size:1.4em}input{width:100%;box-sizing:border-box;padding:12px;font-size:1em;border-radius:10px;
border:1px solid #444;background:#1b1b1b;color:#eee;margin:6px 0 14px}
button{width:100%;padding:14px;font-size:1.05em;border:0;border-radius:10px;background:#2f9bff;color:#fff}
button:disabled{background:#444}progress{width:100%;height:18px}.hint{color:#999;font-size:.9em}</style></head><body>
<h1>KlipperKnob aktualisieren</h1><form id="f"><label>Code vom Display
<input id="c" inputmode="numeric" maxlength="6" autocomplete="off" required></label>
<label>Firmware (KlipperKnob.ino.bin)<input id="d" type="file" accept=".bin" required></label>
<button id="b">Aufspielen</button></form><p id="m"></p><progress id="p" max="100" value="0" hidden></progress>
<p class="hint">Währenddessen Strom und WLAN nicht trennen. Danach startet das Display neu, die Einstellungen bleiben.</p>
<script>const $=i=>document.getElementById(i);$("f").onsubmit=e=>{e.preventDefault();const x=new XMLHttpRequest();
const end=t=>{$("m").textContent=t;$("b").disabled=false;$("p").hidden=true};
x.open("POST","/update");x.setRequestHeader("X-Code",$("c").value.trim());
x.setRequestHeader("Content-Type","application/octet-stream");
x.upload.onprogress=v=>{$("p").value=100*v.loaded/v.total};
x.onload=()=>end(x.responseText);x.onerror=()=>end("Verbindung abgebrochen. Was steht auf dem Display?");
$("b").disabled=true;$("p").hidden=false;$("m").textContent="Wird übertragen ...";x.send($("d").files[0])}</script>
</body></html>)HTML";

bool codeOk() {
  return server.header("X-Code") == shared.code;   // shared.code schreibt nur updateOpen()
}

// Die Datei aus dem PSRAM in den Flash schreiben
bool saveImage(size_t total) {
  setStep(UpdateStep::Saving, 100);
  delay(DARK_MS);
  if (!Update.begin(total)) return false;
  for (size_t at = 0; at < total;) {
    const size_t n = min(total - at, (size_t)4096);
    if (Update.write(image + at, n) != n) return false;
    at += n;
    delay(1);
  }
  return true;
}

// Der eigene Header sorgt nebenbei dafür, dass keine fremde Webseite hierher senden kann:
// Browser fragen dann erst nach, und darauf antwortet der Server nicht.
void handleData() {
  HTTPRaw &raw = server.raw();
  static size_t total = 0;
  static uint32_t sessionAt = 0;
  switch (raw.status) {
    case RAW_START:
      total = server.clientContentLength();
      sessionAt = session;
      answer = 0;
      mark.reset();
      if (wrong >= MAX_WRONG) return fail(403, "Gesperrt, neu oeffnen");
      if (!codeOk()) {
        wrong++;
        return fail(403, wrong >= MAX_WRONG ? "Zu viele falsche Codes" : "Falscher Code");
      }
      if (const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr); !p || total > p->size) {
        return fail(413, "Datei passt nicht");
      }
      freeImage();
      image = (uint8_t *)heap_caps_malloc(total, MALLOC_CAP_SPIRAM);
      portENTER_CRITICAL(&mux);
      shared.step = image ? UpdateStep::Receiving : UpdateStep::Saving;
      shared.percent = 0;
      shared.error[0] = '\0';
      portEXIT_CRITICAL(&mux);
      if (image) break;
      delay(DARK_MS);
      if (!Update.begin(total)) return fail(413, "Datei passt nicht");
      break;
    case RAW_WRITE:
      if (answer) return;                  // schon abgelehnt, den Rest nur noch abholen
      if (!wanted || session != sessionAt) return fail(409, "Am Display abgebrochen");
      mark.feed(raw.buf, raw.currentSize);
      if (image) {
        memcpy(image + raw.totalSize - raw.currentSize, raw.buf, raw.currentSize);
        setStep(UpdateStep::Receiving, (int)(100ULL * raw.totalSize / total));
      } else if (Update.write(raw.buf, raw.currentSize) != raw.currentSize) {
        return fail(400, "Keine gueltige Firmware");
      }
      break;
    case RAW_END:
      if (answer) return;
      if (!mark.found()) return fail(400, "Firmware fuer anderes Geraet");
      if (image && !saveImage(total)) return fail(400, "Keine gueltige Firmware");
      if (!Update.end()) return fail(400, "Datei ist beschaedigt");   // prüft auch die Prüfsumme
      freeImage();
      answer = 200;
      setStep(UpdateStep::Done, 100);
      break;
    case RAW_ABORTED:
      if (!answer) fail(400, "Uebertragung abgebrochen");
      break;
  }
}

void handleResult() {
  if (!server.hasRaw()) fail(400, "Keine Datei erhalten");
  server.sendHeader("Connection", "close");
  if (answer == 200) server.send(200, "text/plain; charset=utf-8", "Fertig, das Display startet neu.\n");
  else server.send(answer ? answer : 500, "text/plain; charset=utf-8", String("Nicht aufgespielt: ") + reason + "\n");
}

void updateTask(void *) {
  static const char *headers[] = {"X-Code"};
  server.collectHeaders(headers, 1);
  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/update", HTTP_POST, handleResult, handleData);
  bool running = false;
  uint32_t seen = 0;
  for (;;) {
    // Ohne WLAN den Port freigeben: Den braucht dann vielleicht die WLAN-Einrichtung
    const bool run = wanted && WiFi.status() == WL_CONNECTED;
    if (run && session != seen) {
      seen = session;
      wrong = 0;
    }
    if (run != running) {
      running = run;
      if (run) server.begin();
      else server.stop();
    }
    if (running) server.handleClient();
    if (answer == 200) {
      delay(1500);                         // Antwort noch ausliefern, das Display zeigt "Fertig"
      ESP.restart();
    }
    vTaskDelay(pdMS_TO_TICKS(running ? 5 : 100));
  }
}

}  // namespace

void updateOpen() {
  UpdateState s;
  snprintf(s.code, sizeof(s.code), "%06lu", (unsigned long)(esp_random() % 1000000));
  portENTER_CRITICAL(&mux);
  shared = s;
  session = session + 1;
  wanted = true;
  portEXIT_CRITICAL(&mux);
  if (!task) xTaskCreatePinnedToCore(updateTask, "update", 8192, nullptr, 1, &task, 0);
}

void updateClose() { wanted = false; }

UpdateState updateState() {
  portENTER_CRITICAL(&mux);
  const UpdateState s = shared;
  portEXIT_CRITICAL(&mux);
  return s;
}

void updateConfirmBoot(bool online) {
  static bool done = false;
  if (done || !online || millis() < CONFIRM_MS) return;
  done = true;
  esp_ota_mark_app_valid_cancel_rollback();   // nach einem Update per USB ohne Wirkung
}
