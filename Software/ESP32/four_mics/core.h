/*
 * core.h
 *
 * The part of four_mics that does not touch the hardware, so that tests/host.cpp can run it.
 *
 * Four INMP441 come in as two pairs, each over its own I2S controller with its own interrupt.
 * Both run on the same clock, but the second may have started a few samples later. One sample is
 * 7 mm of sound, so that difference must be known exactly: find_offset() compares the two while
 * both listen to the same data wire. They must then be equal to the last bit.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

#define HZ         48000
#define RING       8192                 // Samples kept, 171 ms; a power of two
#define BEFORE     960                  // 20 ms before the trigger
#define AFTER      2880                 // 60 ms after it: at 10 m the blast is some 30 ms ahead of the pellet
#define LENGTH     (BEFORE + AFTER)
#define TRIGGER    1305                 // 92 dB peak; 32768 is 120 dB
#define SHIFT      4                    // Low tones do not trigger: under some 480 Hz it is wind
#define COMPARE    256
#define MAX_OFFSET 600
#define NO_OFFSET  INT32_MIN

static uint32_t          ring[2][RING];      // Left in the top half, right in the bottom half
static volatile uint32_t count[2];
static volatile bool     fine;               // Keep the lowest bits instead of the highest, to compare silence
static int32_t           offset;             // Sample n of pair 0 is sample n + offset of pair 1
static int16_t           shot[LENGTH][4];

// Runs in the interrupt, so it must become part of a function in IRAM. The 24 bits of a sample are at the top of the 32
__attribute__((always_inline)) static inline void store(int pair, const uint32_t *in, uint32_t n)
{
  uint32_t at = count[pair];

  for (uint32_t i = 0; i != n; i++, at++)
  {
    uint32_t left = in[2 * i], right = in[2 * i + 1];
    ring[pair][at % RING] = fine ? ((left << 8) & 0xFFFF0000) | ((right >> 8) & 0xFFFF)
                                 : (left & 0xFFFF0000) | (right >> 16);
  }
  count[pair] = at;
}

static inline int16_t sample(int mic, uint32_t n)
{
  uint32_t both = (mic < 2) ? ring[0][n % RING] : ring[1][(n + offset) % RING];
  return (int16_t)((mic & 1) ? both : both >> 16);
}

// The newest sample that both pairs have, plus one
static inline uint32_t ready(void)
{
  uint32_t a = count[0], b = count[1] - offset;
  return ((int32_t)(a - b) < 0) ? a : b;
}

// The COMPARE samples of pair 0 that end at end, looked up in pair 1
static inline int32_t find_offset(uint32_t end)
{
  int32_t  found = NO_OFFSET;
  uint32_t start = end - COMPARE;
  int      changes = 0;

  for (uint32_t i = 1; i != COMPARE; i++)
  {
    changes += ring[0][(start + i) % RING] != ring[0][(start + i - 1) % RING];
  }
  if ( changes < COMPARE / 4 )
  {
    return NO_OFFSET;                    // Nothing on this wire: it would fit anywhere
  }
  for (int32_t lag = -MAX_OFFSET; lag <= MAX_OFFSET; lag++)
  {
    uint32_t i = 0;
    while ( (i != COMPARE) && (ring[0][(start + i) % RING] == ring[1][(start + i + lag) % RING]) )
    {
      i++;
    }
    if ( i == COMPARE )
    {
      if ( found != NO_OFFSET )
      {
        return NO_OFFSET;
      }
      found = lag;
    }
  }
  return found;
}

struct Scan
{
  uint32_t next;                         // First sample not looked at yet
  uint32_t quiet;                        // No trigger until this many samples have passed
  int32_t  low[4];
  int64_t  power[4];
  int16_t  least[4], most[4];
  uint32_t n;
};

static inline void scan_begin(Scan &s, uint32_t at)
{
  s = Scan();
  s.next  = at;
  s.quiet = BEFORE;
  for (int m = 0; m != 4; m++)
  {
    s.low[m] = (int32_t)sample(m, at) * 256;
    s.least[m] = INT16_MAX;
    s.most[m]  = INT16_MIN;
  }
}

// True when something loud came by; s.next is then the sample after it
static inline bool scan(Scan &s, uint32_t end)
{
  while ( s.next != end )
  {
    bool loud = false;
    for (int m = 0; m != 4; m++)
    {
      int32_t x = sample(m, s.next);
      s.low[m] += (x * 256 - s.low[m]) >> SHIFT;
      int32_t high = x - s.low[m] / 256;
      loud |= (high > TRIGGER) || (high < -TRIGGER);
      s.power[m] += (int64_t)high * high;
      if ( x < s.least[m] ) s.least[m] = x;
      if ( x > s.most[m] )  s.most[m]  = x;
    }
    s.next++;
    s.n++;
    if ( s.quiet )
    {
      s.quiet--;
    }
    else if ( loud )
    {
      return true;
    }
  }
  return false;
}

// Mean square times 100, or -1 for a wire on which nothing ever changes
static inline long level(const Scan &s, int m)
{
  return ((s.n == 0) || (s.least[m] == s.most[m])) ? -1 : (long)(s.power[m] * 100 / s.n);
}

static inline void level_reset(Scan &s)
{
  s.n = 0;
  for (int m = 0; m != 4; m++)
  {
    s.power[m] = 0;
    s.least[m] = INT16_MAX;
    s.most[m]  = INT16_MIN;
  }
}

static inline void copy_shot(uint32_t hit)
{
  for (uint32_t i = 0; i != LENGTH; i++)
  {
    for (int m = 0; m != 4; m++)
    {
      shot[i][m] = sample(m, hit - BEFORE + i);
    }
  }
}

// Line number row of the shot in hex, 16 samples of four microphones; returns the sum of what is in it
#define ROW 16
static inline uint32_t hex_row(uint32_t row, char *out)
{
  static const char digit[] = "0123456789ABCDEF";
  uint32_t sum = 0;

  for (uint32_t i = row * ROW; i != (row + 1) * ROW; i++)
  {
    for (int m = 0; m != 4; m++)
    {
      uint16_t v = (uint16_t)shot[i][m];
      sum += v;
      for (int shift = 12; shift >= 0; shift -= 4)
      {
        *out++ = digit[(v >> shift) & 15];
      }
    }
  }
  *out = 0;
  return sum;
}
