/*
 * target.ino
 *
 * Acoustic air-rifle target on an ESP32-S3: four INMP441 microphones (or KY-037, see build.sh), its own WiFi and a phone page.
 * Core 1 only measures (src/board/measure.h); everything else runs on core 0.
 *
 * Design: docs/superpowers/specs/2026-12-28-target-firmware-design.md
 */
#include "src/board/app.h"

static void main_task(void*)
{
  // Started here, so its interrupts run on core 0: core 1 only measures, and with the KY-037 it has them off most of the time.
#ifdef PLAYBACK
  Serial.setRxBufferSize(8192);
  Serial.begin(921600);
  Serial.setRxFIFOFull(32);
#else
  Serial.begin(115200);
#endif
  app_run();
}

void setup(void)
{
  xTaskCreatePinnedToCore(main_task, "main", 12288, NULL, 2, NULL, 0);
}

void loop(void)
{
  vTaskDelete(NULL);        // core 1 belongs to the measuring task
}
