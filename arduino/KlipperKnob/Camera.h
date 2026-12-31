#pragma once
#include <Arduino.h>
#include "CameraView.h"

// Holt laufend Einzelbilder der Webcam, solange sie geöffnet ist. Laden und
// Entpacken laufen in einem eigenen Task.
void cameraOpen(const CameraConfig &config, int zoom);
void cameraZoom(int zoom);
void cameraClose();

// Neues fertiges Bild (RGB565) oder nullptr. Größe CAM_SIZE x CAM_SIZE, auf einem
// rechteckigen Display CAMERA_W x CAMERA_H aus config.h, dort ohne Zoom. Es bleibt
// gültig, bis der nächste Aufruf wieder ein Bild liefert.
const uint16_t *cameraFrame();

// Warum gerade kein Bild kommt, "" = alles in Ordnung
void cameraError(char *out, size_t len);
