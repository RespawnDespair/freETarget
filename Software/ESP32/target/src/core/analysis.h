// Judges one recording of the KY-037 (waves.h does the INMP441): which sound was the impact, where was it, and do the four microphones agree?
// C++ version of Software/ESP32/shot_test/shot_analysis.py, which stays the reference.
// Axes seen from the front, mm from the centre: x to the right, y up.
#pragma once
#include <cstddef>
#include <cstdint>

struct Change { float t_us; uint8_t state; };   // bit 0 N, 1 E, 2 S, 3 W

struct Frame
{
  float sensor_mm;      // microphone to opposite microphone
  float z_mm;           // card to microphone plane
  float opening_mm;     // full width, or diameter if round
  bool  round;
  float mic_mm[4] = {0, 0, 0, 0};       // N E S W: own distance from the centre; 0: half of sensor_mm
};

enum class Outcome : uint8_t { Ignored, Hit, Corrected, Uncertain, None };
enum class Reason : uint8_t { Ok, MissingMic, TooSensitive, Outside, Disagree, Both };          // Both: the target next to this one placed a sound at the same moment

struct Verdict
{
  Outcome  outcome = Outcome::Ignored;
  Reason   reason = Reason::Ok;
  double   x = 0, y = 0, residual = 0;
  uint8_t  heard = 0;           // microphones that heard anything
  uint8_t  first = 0;           // microphones within 1.1 ms of the first sound
  int8_t   early_mic = -1;      // the one that was corrected
  int8_t   nearest = -1;        // INMP441: the one that heard it first
  uint16_t pulses[4] = {0, 0, 0, 0};    // INMP441: how loud it was, in dB
};

Verdict judge(const Change* changes, size_t n, uint8_t before, const Frame& frame, double temp_c);

// Pin order to N E S W. order[i] names the corner of pin i, e.g. "ENSW".
uint8_t remap(uint8_t pin_state, const char* order);
