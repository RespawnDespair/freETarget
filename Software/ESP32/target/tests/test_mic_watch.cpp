#include "check.h"
#include "core/mic_watch.h"

static Verdict heard(uint8_t mask)
{
  Verdict v;
  v.heard = v.first = mask;
  v.outcome = (mask & (mask - 1)) ? Outcome::None : Outcome::Ignored;
  for (int i = 0; i != 4; i++)
  {
    v.pulses[i] = (mask >> i & 1) ? 100 + i : 0;
  }
  return v;
}

TEST(silent_after_three)
{
  MicWatch w;
  w.add(heard(0b1101)), w.add(heard(0b1101));
  CHECK(w.silent() == 0);
  w.add(heard(0b1101));
  CHECK(w.silent() == 0b0010);
  CHECK(w.mic[1].missing == 3 && w.mic[0].missing == 0);
  w.add(heard(0b1111));
  CHECK(w.silent() == 0);
}

TEST(a_good_shot_in_between)
{
  MicWatch w;
  w.add(heard(0b1101)), w.add(heard(0b1101)), w.add(heard(0b1111)), w.add(heard(0b1101));
  CHECK(w.silent() == 0);
}

TEST(another_one_missing)
{
  MicWatch w;
  w.add(heard(0b1101)), w.add(heard(0b1101)), w.add(heard(0b1110));
  CHECK(w.silent() == 0);
}

TEST(alone)
{
  MicWatch w;
  w.add(heard(0b0100)), w.add(heard(0b0100)), w.add(heard(0b0100));
  CHECK(w.mic[2].alone == 3 && w.mic[0].missing == 0 && w.silent() == 0);
  CHECK(w.mic[2].last_pulses == 102 && w.mic[0].last_pulses == 0);
  w.add(heard(0b0011));                       // two microphones: not three against one
  CHECK(w.mic[2].missing == 1 && w.silent() == 0);
}

TEST(soft_sounds_are_no_missed_shots)
{
  MicWatch w;
  Verdict  v = heard(0b1101);
  v.outcome = Outcome::Ignored, v.nearest = 2;
  w.add(v), w.add(v), w.add(v);
  CHECK(w.soft == 3 && w.nearest == 2 && w.silent() == 0 && w.mic[1].missing == 0 && w.mic[0].last_pulses == 100);
  w.add(heard(0b1101));
  CHECK(w.soft == 3 && w.nearest == -1);
}

RUN_TESTS()
