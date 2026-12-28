// Test build only: the complete target, but instead of microphones it hears recordings that are sent over
// serial. They are played on GPIO 10 to 13 and measured on the same pins.
#pragma once
#include "measure.h"

#define PLAYBACK_PIN 10
void playback_begin();                                // after measure_begin; takes over the serial port
void playback_report(const Recording*, uint32_t shown_after_ms);     // before the recording is released
