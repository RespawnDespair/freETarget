/*
 * target.ino
 *
 * Acoustic air-rifle target on an ESP32-S3: four KY-037 microphones, its own WiFi and a phone page.
 * Core 1 only measures (src/board/measure.cpp); everything else runs on core 0.
 *
 * Design: docs/superpowers/specs/2026-12-28-target-firmware-design.md
 */
#include "src/board/measure.h"
#include "src/board/playback.h"

static void main_task(void*)
{
  // Started here, so its interrupts run on core 0: core 1 has them off most of the time and would lose data.
#ifdef PLAYBACK
  Serial.setRxBufferSize(8192);
  Serial.begin(921600);
  Serial.setRxFIFOFull(32);
#else
  Serial.begin(115200);
#endif
#ifdef PLAYBACK
  playback_run();
#endif
  vTaskDelete(NULL);
}

void setup(void)
{
  xTaskCreatePinnedToCore(main_task, "main", 12288, NULL, 2, NULL, 0);
}

void loop(void)
{
  vTaskDelete(NULL);        // core 1 belongs to the measuring task
}
