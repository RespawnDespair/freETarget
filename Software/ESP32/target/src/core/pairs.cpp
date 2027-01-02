#include "pairs.h"
#include <algorithm>

static const uint32_t COMPARE = 256;
static const int32_t  MAX_OFFSET = 600;
static const int32_t  TRIGGER = 1305;            // 92 dB peak; 32768 is 120 dB
static const int      SHIFT = 4;                 // under some 480 Hz it is wind, and does not count

uint32_t Pairs::ready() const
{
  uint32_t a = count[0], b = count[1] - offset;
  return ((int32_t)(a - b) < 0) ? a : b;
}

int32_t Pairs::find_offset(uint32_t end) const
{
  int32_t  found = NO_OFFSET;
  uint32_t start = end - COMPARE, changes = 0;

  for (uint32_t i = 1; i != COMPARE; i++)
  {
    changes += ring[0][(start + i) % RING] != ring[0][(start + i - 1) % RING];
  }
  if ( changes < COMPARE / 4 )
  {
    return NO_OFFSET;                            // nothing on this wire: it would fit anywhere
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

void Pairs::copy(uint32_t from, uint32_t n, Sample4* out) const
{
  for (uint32_t i = 0; i != n; i++)
  {
    for (int m = 0; m != 4; m++)
    {
      out[i][m] = sample(m, from + i);
    }
  }
}

void Scan::begin(const Pairs& p, uint32_t at)
{
  next = at;
  settle_ = WAVE_BEFORE;
  for (int m = 0; m != 4; m++)
  {
    low_[m] = (int32_t)p.sample(m, at - 1) * 256;
  }
}

bool Scan::second(uint8_t& dead)
{
  if ( n_ < (uint32_t)WAVE_HZ )
  {
    return false;
  }
  dead = 0;
  for (int m = 0; m != 4; m++)
  {
    dead |= (least_[m] == most_[m]) << m;
    least_[m] = INT16_MAX, most_[m] = INT16_MIN;
  }
  n_ = 0;
  return true;
}

uint8_t Scan::loud(const Pairs& p, uint32_t end)
{
  while ( next != end )
  {
    uint8_t mask = 0;
    for (int m = 0; m != 4; m++)
    {
      int32_t x = p.sample(m, next);
      low_[m] += (x * 256 - low_[m]) >> SHIFT;
      int32_t high = x - low_[m] / 256;
      mask |= ((high > TRIGGER) || (high < -TRIGGER)) << m;
      least_[m] = std::min<int16_t>(least_[m], x);
      most_[m] = std::max<int16_t>(most_[m], x);
    }
    next++;
    n_++;
    if ( settle_ )
    {
      settle_--;
    }
    else if ( mask )
    {
      return mask;
    }
  }
  return 0;
}
