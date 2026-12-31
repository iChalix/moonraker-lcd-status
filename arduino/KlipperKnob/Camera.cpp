#include "Camera.h"
#include "config.h"

#include <HTTPClient.h>
#include <esp_heap_caps.h>
#include <esp_jpeg_dec.h>

namespace {

constexpr size_t MAX_JPEG = 512 * 1024;
constexpr int MAX_PIXELS = 1280 * 960;
#ifdef CAMERA_W
constexpr int FRAME_PIXELS = CAMERA_W * CAMERA_H;
#else
constexpr int FRAME_PIXELS = CAM_SIZE * CAM_SIZE;
#endif

SemaphoreHandle_t mutex = nullptr;
TaskHandle_t task = nullptr;

// vom Mutex geschützt
CameraConfig wanted;
int wantedZoom = CAM_ZOOM_DEFAULT;
bool active = false;
uint32_t session = 0;         // zählt bei jedem Öffnen hoch
int front = 0;                // dieses Bild zeigt die Oberfläche
bool fresh = false;           // das andere ist fertig und wartet
char error[48] = "";

uint16_t *frames[2] = {};

// nur im Kamera-Task
uint8_t *jpeg = nullptr;
uint8_t *pixels = nullptr;    // entpacktes Kamerabild
int pixelsSize = 0;

struct Lock {
  Lock() { xSemaphoreTake(mutex, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mutex); }
};

// Ein Bild laden. HTTP/1.0, damit die Antwort nie in Stücken kommt.
int fetch(const char *url, char *err, size_t errLen) {
  HTTPClient http;
  http.useHTTP10(true);
  http.setConnectTimeout(2000);
  http.setTimeout(3000);
  if (!http.begin(url)) {
    strlcpy(err, "Adresse ungueltig", errLen);
    return 0;
  }
  const int code = http.GET();
  if (code != 200) {
    if (code > 0) snprintf(err, errLen, "Kamera meldet HTTP %d", code);
    else strlcpy(err, "Kamera antwortet nicht", errLen);
    http.end();
    return 0;
  }

  const int size = http.getSize();  // -1 = bis zum Ende der Verbindung
  if (size > (int)MAX_JPEG) {
    strlcpy(err, "Bild zu gross", errLen);
    http.end();
    return 0;
  }
  NetworkClient *s = http.getStreamPtr();
  const size_t want = size > 0 ? size : MAX_JPEG;
  size_t got = 0;
  uint32_t last = millis();
  while (got < want && millis() - last < 3000) {
    const int n = s->available();
    if (n > 0) {
      const int r = s->read(jpeg + got, min((size_t)n, want - got));
      if (r > 0) {
        got += r;
        last = millis();
      }
    } else if (!s->connected()) {
      break;
    } else {
      vTaskDelay(1);
    }
  }
  http.end();
  if (got < 4 || (size > 0 && got < (size_t)size)) {
    strlcpy(err, "Bild unvollstaendig", errLen);
    return 0;
  }
  return got;
}

bool decode(int len, int &w, int &h, char *err, size_t errLen) {
  jpeg_dec_config_t cfg = DEFAULT_JPEG_DEC_CONFIG();
  cfg.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
  jpeg_dec_handle_t dec = nullptr;
  if (jpeg_dec_open(&cfg, &dec) != JPEG_ERR_OK) {
    strlcpy(err, "Zu wenig Speicher", errLen);
    return false;
  }
  jpeg_dec_io_t io = {};
  io.inbuf = jpeg;
  io.inbuf_len = len;
  jpeg_dec_header_info_t info = {};
  int out = 0;
  bool ok = false;
  if (jpeg_dec_parse_header(dec, &io, &info) != JPEG_ERR_OK ||
      jpeg_dec_get_outbuf_len(dec, &out) != JPEG_ERR_OK || out <= 0) {
    strlcpy(err, "Kein lesbares JPEG", errLen);
  } else if ((int)info.width * info.height > MAX_PIXELS) {
    strlcpy(err, "Bild zu gross, max. 1280x960", errLen);
  } else {
    if (out > pixelsSize) {
      heap_caps_free(pixels);
      pixels = (uint8_t *)heap_caps_aligned_alloc(16, out, MALLOC_CAP_SPIRAM);
      pixelsSize = pixels ? out : 0;
    }
    io.outbuf = pixels;
    if (!pixels) strlcpy(err, "Zu wenig Speicher", errLen);
    else if (jpeg_dec_process(dec, &io) != JPEG_ERR_OK) strlcpy(err, "Bild beschaedigt", errLen);
    else ok = true;
  }
  jpeg_dec_close(dec);
  w = info.width;
  h = info.height;
  return ok;
}

void cameraTask(void *) {
  for (;;) {
    CameraConfig cfg;
    uint32_t mine;
    bool run, busy;
    {
      Lock l;
      cfg = wanted;
      mine = session;
      run = active;
      busy = fresh;
    }
    if (!run) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    if (busy) {  // die Oberfläche hat das letzte Bild noch nicht geholt
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }

    const uint32_t start = millis();
    char err[48] = "";
    int w = 0, h = 0;
    const int len = fetch(cfg.url, err, sizeof(err));
    const bool ok = len > 0 && decode(len, w, h, err, sizeof(err));

    int zoom, back;
    {
      Lock l;
      zoom = wantedZoom;
      back = 1 - front;
    }
#ifdef CAMERA_W
    (void)zoom;
    if (ok) cameraFit((const uint16_t *)pixels, w, h, frames[back], CAMERA_W, CAMERA_H, cfg);
#else
    if (ok) cameraDraw((const uint16_t *)pixels, w, h, frames[back], cfg, zoom);
#endif
    {
      Lock l;
      if (mine != session || !active) continue;  // inzwischen geschlossen
      if (ok) fresh = true;
      strlcpy(error, err, sizeof(error));
    }
    // den Pi nicht unnötig belasten
    const uint32_t pause = ok ? CAMERA_INTERVAL_MS : 1000, took = millis() - start;
    vTaskDelay(pdMS_TO_TICKS(took < pause ? pause - took : 1));
  }
}

bool prepare() {
  if (task) return true;
  if (!mutex) mutex = xSemaphoreCreateMutex();
  for (uint16_t *&f : frames) {
    if (!f) f = (uint16_t *)heap_caps_malloc(FRAME_PIXELS * 2, MALLOC_CAP_SPIRAM);
  }
  if (!jpeg) jpeg = (uint8_t *)heap_caps_malloc(MAX_JPEG, MALLOC_CAP_SPIRAM);
  if (!mutex || !frames[0] || !frames[1] || !jpeg) return false;
  // Core 0, die Oberfläche läuft auf Core 1
  return xTaskCreatePinnedToCore(cameraTask, "camera", 10240, nullptr, 1, &task, 0) == pdPASS;
}

}  // namespace

void cameraOpen(const CameraConfig &config, int zoom) {
  if (!prepare()) return;
  {
    Lock l;
    wanted = config;
    wantedZoom = zoom;
    active = true;
    fresh = false;
    session++;
    error[0] = '\0';
  }
  xTaskNotifyGive(task);
}

void cameraZoom(int zoom) {
  if (!task) return;
  Lock l;
  wantedZoom = zoom;
}

void cameraClose() {
  if (!task) return;
  Lock l;
  active = false;
  fresh = false;
}

const uint16_t *cameraFrame() {
  if (!task) return nullptr;
  Lock l;
  if (!fresh) return nullptr;
  fresh = false;
  front = 1 - front;
  return frames[front];
}

void cameraError(char *out, size_t len) {
  if (!task) {
    strlcpy(out, "Zu wenig Speicher", len);
    return;
  }
  Lock l;
  strlcpy(out, error, len);
}
