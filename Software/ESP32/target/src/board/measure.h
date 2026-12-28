// Records the four microphone outputs. Core 1 does nothing else.
#pragma once
#include "../core/analysis.h"

struct Recording
{
  uint32_t number;
  uint32_t start_ms;        // millis() at the first edge
  uint8_t  tag;             // the tag that was set at the first edge
  uint16_t n;
  const Change* changes;    // pin order, all pins low before the first change
};

struct MeasureStats
{
  uint32_t longest_gap_us;  // longest time nobody looked at the pins while armed
  uint32_t late;            // recordings whose first edge fell in such a gap
  uint32_t longest_look_ns; // longest time between two looks at the pins in the last recording
};

void measure_begin(int first_pin, bool pull_down);
void measure_tag(uint8_t tag);

const Recording* measure_wait(uint32_t timeout_ms);   // nullptr on timeout
void measure_release();                               // done with the recording; armed again after 300 ms of quiet

bool measure_pause(uint32_t timeout_ms);              // true once core 1 has stopped looking
void measure_resume();

bool measure_armed();
uint8_t measure_stuck();                              // pins that were not quiet for more than 3 s
uint8_t measure_pins();                               // level now
MeasureStats measure_stats();
