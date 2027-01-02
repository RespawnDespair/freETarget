// Judges the sound of one shot as four INMP441 microphones recorded it: was it a shot, where was it, and do the four agree?
// C++ version of Software/ESP32/four_mics/waves.py, which stays the reference.
#pragma once
#include "analysis.h"

constexpr int WAVE_HZ = 48000;
using Sample4 = int16_t[4];             // one moment, in the order of the inputs

// order[i] names the corner of input i, e.g. "NESW".
// slipped: the two pairs did not run together, so there was a sound but it has no place.
Verdict judge_wave(const Sample4* wave, size_t n, const char* order, const Frame& frame, double temp_c, bool slipped = false);

// The part worth keeping: 20 ms before the loudest moment until 10 ms after it. Judging that part gives the same answer.
struct Part { size_t from, n; };
Part loudest_part(const Sample4* wave, size_t n);
