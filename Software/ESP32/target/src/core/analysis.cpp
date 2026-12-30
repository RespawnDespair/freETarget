#include "analysis.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr double GAP_US = 400, SPREAD_US = 1100;
constexpr int    MIN_PULSES = 8;
constexpr double GOOD_MM = 1.5, FAIR_MM = 4.0, MARGIN_MM = 10;
constexpr double EARLY_US = 300;
constexpr size_t EARLY_PULSES = 4;
constexpr double SAME_PLACE_MM = 5;

using Starts = std::vector<double>;

struct Fit { double x, y, residual; };
struct Burst { double t; int mic; int count; };
struct Sound { double t; int edges; };

struct Geometry
{
  double mx[4], my[4], z, half, c;
  bool   round;

  Geometry(const Frame& f, double temp_c)
    : z(f.z_mm), half(f.opening_mm / 2.0), c((331.3 + 0.606 * temp_c) / 1000.0), round(f.round)
  {
    const int right[4] = {-1, 1, 1, -1}, up[4] = {1, 1, -1, -1};
    for (int i = 0; i != 4; i++)
    {
      double a = ((f.mic_mm[i] > 0) ? f.mic_mm[i] : f.sensor_mm / 2.0) / std::sqrt(2.0);
      mx[i] = right[i] * a;
      my[i] = up[i] * a;
    }
  }

  bool inside(double x, double y, double margin) const
  {
    double r = round ? std::hypot(x, y) : std::max(std::fabs(x), std::fabs(y));
    return r <= half + margin;
  }

  double cost(const double* d, double x, double y) const
  {
    double e[4], mean = 0, sum = 0;
    for (int i = 0; i != 4; i++)
    {
      double dx = x - mx[i], dy = y - my[i];
      e[i] = d[i] - std::sqrt(dx * dx + dy * dy + z * z);
      mean += e[i] / 4;
    }
    for (double v : e)
    {
      sum += (v - mean) * (v - mean);
    }
    return sum;
  }

  // Least squares by a shrinking search around the best point so far.
  Fit locate(const double* t) const
  {
    double d[4];
    for (int i = 0; i != 4; i++)
    {
      d[i] = t[i] * c;
    }
    double x = 0, y = 0, step = 64, best = cost(d, 0, 0);
    while ( step > 0.01 )
    {
      double b = INFINITY, bx = 0, by = 0;
      for (int i = -1; i <= 1; i++)
      {
        for (int j = -1; j <= 1; j++)
        {
          double v = cost(d, x + i * step, y + j * step);
          if ( v < b )
          {
            b = v, bx = x + i * step, by = y + j * step;
          }
        }
      }
      if ( (b < best - 1e-12) && (std::max(std::fabs(bx), std::fabs(by)) < 400) )
      {
        best = b, x = bx, y = by;
      }
      else
      {
        step /= 2;
      }
    }
    return {x, y, std::sqrt(best / 4)};
  }
};

// Unbroken series of pulses, grouped into sounds. Returns the loudest one.
Sound loudest(const Starts* p)
{
  std::vector<Burst> bursts;
  for (int m = 0; m != 4; m++)
  {
    for (size_t i = 0; i != p[m].size(); )
    {
      size_t j = i + 1;
      while ( (j != p[m].size()) && (p[m][j] - p[m][j - 1] <= GAP_US) )
      {
        j++;
      }
      if ( j - i >= MIN_PULSES )
      {
        bursts.push_back({p[m][i], m, (int)(j - i)});
      }
      i = j;
    }
  }
  std::sort(bursts.begin(), bursts.end(), [](const Burst& a, const Burst& b) { return a.t < b.t; });

  Sound best{0, 0}, now{0, 0};
  for (const Burst& b : bursts)
  {
    if ( now.edges && (b.t - now.t <= SPREAD_US) )
    {
      now.edges += b.count;
    }
    else
    {
      now = {b.t, b.count};
    }
    if ( now.edges > best.edges )
    {
      best = now;
    }
  }
  return best;
}

// One microphone may have fired early on a weak sound; one of its next pulses is then the real one.
// Only trusted if every consistent solution points at the same place.
bool repair(const Starts* p, const Geometry& g, Fit& best, int& early)
{
  struct Option { Fit fit; int mic; };
  Option options[4 * EARLY_PULSES];
  size_t n = 0;

  for (int m = 0; m != 4; m++)
  {
    for (size_t i = 1; (i <= EARLY_PULSES) && (i < p[m].size()) && (p[m][i] - p[m][0] <= EARLY_US); i++)
    {
      double t[4] = {p[0][0], p[1][0], p[2][0], p[3][0]};
      t[m] = p[m][i];
      Fit f = g.locate(t);
      if ( (f.residual <= GOOD_MM) && g.inside(f.x, f.y, 0) )
      {
        options[n++] = {f, m};
      }
    }
  }
  if ( n == 0 )
  {
    return false;
  }
  const Option* o = std::min_element(options, options + n, [](const Option& a, const Option& b) { return a.fit.residual < b.fit.residual; });
  for (size_t i = 0; i != n; i++)
  {
    if ( std::hypot(options[i].fit.x - o->fit.x, options[i].fit.y - o->fit.y) > SAME_PLACE_MM )
    {
      return false;
    }
  }
  best = o->fit;
  early = o->mic;
  return true;
}

} // namespace

Verdict judge(const Change* changes, size_t n, uint8_t before, const Frame& frame, double temp_c)
{
  Verdict v;
  Starts  p[4];
  double  start = INFINITY;

  for (int m = 0; m != 4; m++)
  {
    uint8_t idle = before >> m & 1, level = idle;
    for (size_t i = 0; i != n; i++)
    {
      uint8_t now = changes[i].state >> m & 1;
      if ( (now != level) && (now != idle) )
      {
        p[m].push_back(changes[i].t_us);
      }
      level = now;
    }
    v.pulses[m] = (uint16_t)p[m].size();
    if ( !p[m].empty() )
    {
      v.heard |= 1 << m;
      start = std::min(start, p[m][0]);
    }
  }
  for (int m = 0; m != 4; m++)
  {
    if ( !p[m].empty() && (p[m][0] - start <= SPREAD_US) )
    {
      v.first |= 1 << m;
    }
  }
  if ( (v.heard & (v.heard - 1)) == 0 )         // nothing, or one microphone only
  {
    return v;
  }

  v.outcome = Outcome::None;
  v.reason = Reason::MissingMic;
  if ( v.first == 0x0F )
  {
    Geometry g(frame, temp_c);
    double   t[4] = {p[0][0], p[1][0], p[2][0], p[3][0]};
    Fit      f = g.locate(t);
    int      early = -1;

    if ( !g.inside(f.x, f.y, MARGIN_MM) )
    {
      v.reason = Reason::Outside;
    }
    else if ( f.residual > FAIR_MM )
    {
      v.reason = Reason::Disagree;
    }
    else
    {
      v.reason = Reason::Ok;
      v.outcome = (f.residual <= GOOD_MM) ? Outcome::Hit : Outcome::Uncertain;
    }
    if ( (f.residual > GOOD_MM) && repair(p, g, f, early) )
    {
      v.reason = Reason::Ok;
      v.outcome = Outcome::Corrected;
      v.early_mic = (int8_t)early;
    }
    v.x = f.x, v.y = f.y, v.residual = f.residual;
  }

  Sound loud = loudest(p);
  if ( loud.edges && (loud.t - start > SPREAD_US) )
  {
    v.outcome = Outcome::None;
    v.reason = Reason::TooSensitive;
  }
  return v;
}

uint8_t remap(uint8_t pin_state, const char* order)
{
  static const char names[] = "NESW";
  uint8_t out = 0;
  for (int i = 0; i != 4; i++)
  {
    for (int m = 0; m != 4; m++)
    {
      if ( order[i] == names[m] )
      {
        out |= (pin_state >> i & 1) << m;
      }
    }
  }
  return out;
}
