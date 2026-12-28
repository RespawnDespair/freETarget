// Test build only: plays a recording on GPIO 10 to 13 and measures it on the same pins.
#pragma once
#define PLAYBACK_PIN 10
void playback_run();        // never returns; call on core 0
