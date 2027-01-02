// Records the four microphones. Core 1 does nothing else. Two versions, chosen when building:
//   measure_i2s.cpp   INMP441, the standard: the sound itself, over I2S
//   measure.cpp       KY-037, with MIC_KY037: when each output switched
#pragma once
#include "../core/pairs.h"

struct Recording
{
  uint32_t number;
  uint32_t start_ms;        // millis() at the first edge, or when the sound became loud
  uint8_t  tag;             // the tag that was set at that moment
  uint16_t n;
#ifdef MIC_KY037
  const Change* changes;    // pin order, all pins low before the first change
#else
  const Sample4* wave;      // in the order of the inputs
  bool     slipped;         // the two pairs did not run together any more: the place means nothing
#endif
};

struct MeasureStats
{
  uint32_t longest_gap_us;  // longest time nobody looked at the pins while armed
  uint32_t late;            // recordings whose first edge fell in such a gap
  uint32_t longest_look_ns; // longest time between two looks at the pins in the last recording
};

#ifdef MIC_KY037
void measure_begin(int first_pin, bool pull_down);
#else
void measure_begin();
#endif
void measure_tag(uint8_t tag);

const Recording* measure_wait(uint32_t timeout_ms);   // nullptr on timeout
void measure_release();                               // done with the recording; armed again after 300 ms of quiet

bool measure_pause(uint32_t timeout_ms);              // true once core 1 has stopped looking
void measure_resume();

bool measure_armed();
uint8_t measure_stuck();                              // pins that were not quiet for more than 3 s
uint8_t measure_dead();                               // INMP441: wires without any signal
uint8_t measure_pins();                               // KY-037: level now
MeasureStats measure_stats();
