// Keeps count per microphone, to find one that is broken, loose or badly tuned.
#pragma once
#include "analysis.h"

class MicWatch
{
public:
  struct Count { uint32_t alone = 0, missing = 0; uint16_t last_pulses = 0; } mic[4];
  uint32_t soft = 0;                      // INMP441: sounds that at least three heard, too soft for a shot
  int      nearest = -1;                  // INMP441: heard the last sound first
  void add(const Verdict&);
  uint8_t silent() const;                 // missed three sounds in a row that the other three heard
private:
  int row_[4] = {0, 0, 0, 0};
};
