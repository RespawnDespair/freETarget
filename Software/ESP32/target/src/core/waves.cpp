#include "waves.h"
#include "geometry.h"
#include <iterator>
#include <vector>

namespace {

constexpr int    MS = WAVE_HZ / 1000;
constexpr int    UP = 16;                        // points between two samples
constexpr int    TAPS = 32;
constexpr double SHOT_DB = 118;                  // a pellet overloads all four: 24 shots gave at least 119 dB everywhere, other sounds at most 114.5 at the softest
constexpr double HEARD_DB = 85;                  // below this a microphone heard nothing; a wire that moves is heard by one or two
constexpr float  TRIGGER = 1305;                 // 92 dB
constexpr float  FULL = 32768;
constexpr float  LEVELS[] = {.35f, .40f, .45f, .50f, .55f};
constexpr float  MIDDLE = .45f;
constexpr int    WINDOW = 4 * MS;                // where the start of the impact is looked for
constexpr int    POINTS = WINDOW * UP;
constexpr double POINT_US = 1e6 / WAVE_HZ / UP;

using Waves = std::vector<float>;                // the four after each other, each n long

// Without the low tones, as wind and the card itself make them. The same for all four, so it does not move one against another.
Waves without_wind(const Sample4* wave, size_t n)
{
  const float k = std::tan((float)M_PI * 480 / WAVE_HZ), keep = (1 - k) / (1 + k), gain = 1 / (1 + k);
  Waves out(4 * n);
  for (int m = 0; m != 4; m++)
  {
    size_t first = std::min<size_t>(n, 200);
    float  before = 0, y = 0;
    for (size_t i = 0; i != first; i++)
    {
      before += (float)wave[i][m] / first;
    }
    for (size_t i = 0; i != n; i++)
    {
      float x = wave[i][m];
      y = keep * y + gain * (x - before);
      before = x;
      out[m * n + i] = y;
    }
  }
  return out;
}

// The middle of the loudest half millisecond.
size_t loudest_moment(const Waves& w, size_t n)
{
  auto power = [&](size_t i) {
    double p = 0;
    for (int m = 0; m != 4; m++)
    {
      p += (double)w[m * n + i] * w[m * n + i];
    }
    return p;
  };
  const size_t half = MS / 4;
  double now = 0, best = -1;
  size_t at = 0;
  for (size_t i = 0; i != n + half; i++)
  {
    now += (i < n) ? power(i) : 0;
    now -= (i >= 2 * half) ? power(i - 2 * half) : 0;
    if ( (i >= half) && (now > best) )
    {
      best = now, at = i - half;
    }
  }
  return at;
}

// One microphone from sample `from` on, with UP points per sample.
void finer(const float* x, size_t n, size_t from, float* out)
{
  static float table[UP][TAPS];
  static bool  filled = false;
  if ( !filled )
  {
    for (int p = 0; p != UP; p++)
    {
      for (int i = 0; i != TAPS; i++)
      {
        double d = i - (TAPS / 2 - 1) - (double)p / UP, a = M_PI * d;
        double window = .5 + .5 * std::cos(a / (TAPS / 2));
        table[p][i] = (float)((d == 0 ? 1 : std::sin(a) / a) * window);
      }
    }
    filled = true;
  }
  for (int j = 0; j != POINTS; j++)
  {
    const float* t = table[j % UP];
    int   first = (int)from + j / UP - (TAPS / 2 - 1);
    float sum = 0;
    for (int i = 0; i != TAPS; i++)
    {
      int at = first + i;
      sum += ((at >= 0) && (at < (int)n)) ? t[i] * x[at] : 0;
    }
    out[j] = sum;
  }
}

// The first point below the level, from `from` on and, when told so, only where the wave comes from above it. -1: none.
int below(const float* x, float level, int from = 0, bool crossing = false)
{
  for (int j = from; j < POINTS; j++)
  {
    if ( (x[j] < -level * FULL) && (!crossing || (j && !(x[j - 1] < -level * FULL))) )
    {
      return j;
    }
  }
  return -1;
}

double middle(std::vector<double> v)
{
  std::sort(v.begin(), v.end());
  size_t n = v.size();
  return (v[(n - 1) / 2] + v[n / 2]) / 2;
}

struct Found { Fit fit; double t[4]; };

// A pellet overloads the microphones, and some 5 ms of softer sound comes before it. Its start is the first time the wave goes down
// past about half of the full scale. Five levels are tried. When one is wrong the four disagree, so the middle of those that agree is taken.
bool impact(const float* x, const Geometry& g, Found& best, int& early)
{
  std::vector<Found> found;
  for (float level : LEVELS)
  {
    Found f;
    bool  all = true;
    for (int m = 0; all && (m != 4); m++)
    {
      const float* w = x + m * POINTS;
      int i = below(w, level);
      all = i >= 0;
      i = std::max(i, 1);
      f.t[m] = (i - (w[i] + level * FULL) / std::min(w[i] - w[i - 1], -1e-3f)) * POINT_US;
    }
    if ( all )
    {
      f.fit = g.locate(f.t);
      found.push_back(f);
    }
  }
  if ( found.empty() )
  {
    return false;
  }
  std::vector<Found> agree;
  for (double most : {GOOD_MM, FAIR_MM})
  {
    if ( agree.empty() )
    {
      std::copy_if(found.begin(), found.end(), std::back_inserter(agree), [&](const Found& f) { return f.fit.residual <= most; });
    }
  }
  if ( agree.empty() )
  {
    agree.push_back(*std::min_element(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.fit.residual < b.fit.residual; }));
  }
  std::vector<double> xs, ys;
  for (const Found& f : agree)
  {
    xs.push_back(f.fit.x), ys.push_back(f.fit.y);
  }
  double mx = middle(xs), my = middle(ys);
  auto   off = [&](const Found& f) { return std::hypot(f.fit.x - mx, f.fit.y - my); };
  best = *std::min_element(agree.begin(), agree.end(), [&](const Found& a, const Found& b) { return off(a) < off(b); });
  if ( best.fit.residual <= GOOD_MM )
  {
    return true;
  }

  // At no level the four agree. One microphone can take a loud wave just before the impact. Its next wave counts only if that makes the
  // four agree, and for one microphone only: with more freedom some wrong place nearly always fits.
  int   first[4], fits = 0;
  Found later;
  for (int m = 0; m != 4; m++)
  {
    first[m] = below(x + m * POINTS, MIDDLE);
    if ( first[m] < 0 )
    {
      return true;
    }
  }
  for (int m = 0; m != 4; m++)
  {
    int next = below(x + m * POINTS, MIDDLE, first[m] + 1, true);
    if ( next < 0 )
    {
      continue;
    }
    Found f;
    for (int i = 0; i != 4; i++)
    {
      f.t[i] = ((i == m) ? next : first[i]) * POINT_US;
    }
    f.fit = g.locate(f.t);
    if ( f.fit.residual <= GOOD_MM )
    {
      fits++, later = f, early = m;
    }
  }
  if ( fits == 1 )
  {
    best = later;
  }
  else
  {
    early = -1;
  }
  return true;
}

double decibel(int peak) { return 20 * std::log10(std::max(peak, 1) / (double)FULL) + 120; }

} // namespace

Part loudest_part(const Sample4* wave, size_t n)
{
  size_t top = n ? loudest_moment(without_wind(wave, n), n) : 0, from = (top > 20 * MS) ? top - 20 * MS : 0;
  return {from, std::min<size_t>(30 * MS, n - from)};
}

Verdict judge_wave(const Sample4* wave, size_t n, const char* order, const Frame& frame, double temp_c, bool slipped)
{
  static const char names[] = "NESW";
  Verdict v;
  int     input[4] = {0, 1, 2, 3};               // of each corner
  double  peak[4];
  uint8_t loud = 0;

  for (int m = 0; m != 4; m++)
  {
    for (int i = 0; i != 4; i++)
    {
      input[m] = (order[i] == names[m]) ? i : input[m];
    }
    int most = 0;
    for (size_t i = 0; i != n; i++)
    {
      most = std::max(most, std::abs((int)wave[i][input[m]]));
    }
    peak[m] = decibel(most);
    v.pulses[m] = (uint16_t)std::lround(peak[m]);
    v.heard |= (peak[m] > HEARD_DB) << m;
    loud |= (peak[m] >= SHOT_DB) << m;
  }
  v.first = v.heard;
  if ( n < 6 * MS )
  {
    return v;
  }

  Waves w = without_wind(wave, n);
  size_t start = n;
  for (int m = 0; m != 4; m++)
  {
    const float* x = &w[input[m] * n];
    size_t i = std::find_if(x, x + n, [](float s) { return std::fabs(s) > TRIGGER; }) - x;
    if ( i < start )
    {
      start = i, v.nearest = (int8_t)m;
    }
  }
  if ( (loud != 15) && (__builtin_popcount(v.heard) == 3) && (loud == v.heard) )
  {
    v.outcome = Outcome::None;                   // a shot, but one microphone is silent
    v.reason = Reason::MissingMic;
  }
  if ( loud != 15 )
  {
    return v;
  }
  if ( slipped )
  {
    v.outcome = Outcome::None;
    v.reason = Reason::Disagree;
    return v;
  }

  size_t top = loudest_moment(w, n), from = (top > 15 * MS) ? top - 15 * MS : 0, begin = from;
  auto   down = [&](size_t i) { return std::min({w[i], w[n + i], w[2 * n + i], w[3 * n + i]}) < -FULL / 2; };
  for (size_t i = from; i != std::min(n, top + 3 * MS); i++)
  {
    if ( down(i) )
    {
      begin = i;
      break;
    }
  }
  begin = std::min((begin > (size_t)MS) ? begin - MS : 0, n - 6 * MS) + MS / 2;
  std::vector<float> fine(4 * POINTS);
  for (int m = 0; m != 4; m++)
  {
    finer(&w[input[m] * n], n, begin, &fine[m * POINTS]);
  }
  Geometry g(frame, temp_c);
  Found    f;
  int      early = -1;
  if ( !impact(fine.data(), g, f, early) )
  {
    v.outcome = Outcome::None;
    v.reason = Reason::Disagree;
    return v;
  }
  g.decide(f.fit, v);
  v.nearest = (int8_t)(std::min_element(f.t, f.t + 4) - f.t);
  if ( early >= 0 )
  {
    v.early_mic = (int8_t)early;
    v.outcome = (v.outcome == Outcome::Hit) ? Outcome::Corrected : v.outcome;
  }
  return v;
}
