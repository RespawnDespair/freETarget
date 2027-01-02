// The sound of four INMP441, the last 171 ms of it. They come in as two pairs, each over its own I2S controller with its own interrupt.
// Both run on one clock, but the second may have started some samples later. One sample is 7 mm of sound, so that difference must be
// known exactly: find_offset() compares the two while both listen to the same data wire. They must then be equal to the last bit.
// From Software/ESP32/four_mics, where it was shot with. No hardware here, so it is tested on a computer.
#pragma once
#include "waves.h"

constexpr uint32_t WAVE_BEFORE = 20 * WAVE_HZ / 1000;    // before the sound that sets it off
constexpr uint32_t WAVE_AFTER  = 60 * WAVE_HZ / 1000;    // at 10 m the bang of the rifle is some 30 ms ahead of the pellet
constexpr uint32_t WAVE_LENGTH = WAVE_BEFORE + WAVE_AFTER;

struct Pairs
{
  static constexpr uint32_t RING = 8192;                 // a power of two
  static constexpr int32_t  NO_OFFSET = INT32_MIN;

  uint32_t          ring[2][RING];                       // left in the top half, right in the bottom half
  volatile uint32_t count[2];
  volatile bool     fine;                                // keep the lowest bits instead of the highest, to compare silence
  int32_t           offset;                              // sample n of pair 0 is sample n + offset of pair 1

  // Runs in the interrupt, so it must become part of a function in internal memory. The 24 bits of a sample are at the top of the 32.
  __attribute__((always_inline)) inline void store(int pair, const uint32_t* in, uint32_t n)
  {
    uint32_t at = count[pair];
    for (uint32_t i = 0; i != n; i++, at++)
    {
      uint32_t left = in[2 * i], right = in[2 * i + 1];
      ring[pair][at % RING] = fine ? ((left << 8) & 0xFFFF0000) | ((right >> 8) & 0xFFFF) : (left & 0xFFFF0000) | (right >> 16);
    }
    count[pair] = at;
  }

  int16_t sample(int mic, uint32_t n) const
  {
    uint32_t both = (mic < 2) ? ring[0][n % RING] : ring[1][(n + offset) % RING];
    return (int16_t)((mic & 1) ? both : both >> 16);
  }

  uint32_t ready() const;                                // the newest sample that both have, plus one
  int32_t  find_offset(uint32_t end) const;              // from the samples of pair 0 that end at end
  void     copy(uint32_t from, uint32_t n, Sample4* out) const;
};

// Goes through the samples and says which microphones hear something loud.
class Scan
{
public:
  uint32_t next = 0;                                     // first sample not looked at yet
  void    begin(const Pairs&, uint32_t at);
  uint8_t loud(const Pairs&, uint32_t end);              // up to end, or until something is loud: then next is the sample after it
  bool    second(uint8_t& dead);                         // true once a second: on which wires did nothing change in that second?

private:
  uint32_t settle_ = 0, n_ = 0;
  int32_t  low_[4];
  int16_t  least_[4] = {INT16_MAX, INT16_MAX, INT16_MAX, INT16_MAX}, most_[4] = {INT16_MIN, INT16_MIN, INT16_MIN, INT16_MIN};
};
