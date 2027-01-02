#include "mic_watch.h"

void MicWatch::add(const Verdict& v)
{
  bool alone = v.heard && ((v.heard & (v.heard - 1)) == 0);
  bool count = alone || (v.outcome != Outcome::Ignored);      // a soft sound does not have to reach all four

  nearest = v.nearest;
  soft += !count && (v.heard & (v.heard - 1)) && (__builtin_popcount(v.heard) > 2);

  for (int i = 0; i != 4; i++)
  {
    bool here = v.heard >> i & 1;
    mic[i].last_pulses = v.pulses[i];
    if ( !count )
    {
      continue;
    }
    if ( alone )
    {
      mic[i].alone += here;
      continue;
    }
    mic[i].missing += v.heard && !here;
    row_[i] = (v.heard == (0x0F ^ (1 << i))) ? row_[i] + 1 : 0;
  }
}

uint8_t MicWatch::silent() const
{
  uint8_t mask = 0;
  for (int i = 0; i != 4; i++)
  {
    mask |= (row_[i] >= 3) << i;
  }
  return mask;
}
