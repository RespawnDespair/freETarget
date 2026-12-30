#include "sounds.h"
#include <algorithm>
#include <cstdlib>

void Sounds::mine(int64_t at)
{
  mine_.push_back(at);
  if ( mine_.size() > LAST )
  {
    mine_.erase(mine_.begin());
  }
}

bool Sounds::theirs(int64_t at) const
{
  return known_ && std::any_of(theirs_.begin(), theirs_.end(), [&](int64_t t) { return std::llabs(t - offset_ - at) <= SAME_MS; });
}

void Sounds::forget()
{
  theirs_.clear();
  known_ = false;
}

void Sounds::clock(int64_t asked, int64_t answered, int64_t leader)
{
  int64_t half = (answered - asked + 1) / 2, offset = leader - (asked + answered) / 2;
  if ( (half < 0) || (half > HALF_MS) )
  {
    return;
  }
  int64_t error = error_ + (answered - set_) / 10000;              // two clocks run apart, by far less than this
  if ( !known_ || (half <= error) || (std::llabs(offset - offset_) > half + error) )       // better, or the leader has restarted
  {
    known_ = true, offset_ = offset, error_ = half, set_ = answered;
  }
}

std::vector<int64_t> Sounds::tell() const
{
  std::vector<int64_t> out;
  for (int64_t t : mine_)
  {
    if ( known_ && (t + offset_ > 0) )
    {
      out.push_back(t + offset_);
    }
  }
  return out;
}

void Sounds::told(const std::vector<int64_t>& times)
{
  theirs_.assign(times.begin(), times.begin() + std::min(times.size(), LAST));
}
