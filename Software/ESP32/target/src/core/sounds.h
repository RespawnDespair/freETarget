// When two targets next to each other placed a sound, to tell afterwards whose shot it was. No input or output here.
// Times go over the network in the clock of the leader; the second one works out the difference. All others are the uptime in ms of this target.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

class Sounds
{
public:
  static const int64_t SAME_MS = 60;          // sound over some metres, a first microphone that fires early, and the error of the clock
  static const int64_t HALF_MS = 30;          // an answer that took twice this long says too little about the clock
  static const size_t  LAST = 4;

  void mine(int64_t at);                      // this target placed a sound
  bool theirs(int64_t at) const;              // the other one did, at that moment
  void forget();                              // a new start: nothing is known about the other

  void leads() { known_ = true; offset_ = 0; }
  void clock(int64_t asked, int64_t answered, int64_t leader);     // the second: the leader's clock said this somewhere in between
  bool known() const { return known_; }
  std::vector<int64_t> tell() const;
  void told(const std::vector<int64_t>& times);

private:
  std::vector<int64_t> mine_, theirs_;        // theirs in the clock of the leader
  bool    known_ = false;
  int64_t offset_ = 0, error_ = 0, set_ = 0;  // the clock of the leader minus ours, how far off at most, and since when
};
