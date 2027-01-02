// Where a sound came from, by the differences in time between the four microphones. Shared by both kinds of microphone.
#pragma once
#include "analysis.h"
#include <algorithm>
#include <cmath>

constexpr double GOOD_MM = 1.5, FAIR_MM = 4.0, MARGIN_MM = 10;

struct Fit { double x, y, residual; };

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

  // Inside the opening, and do the four agree?
  void decide(const Fit& f, Verdict& v) const
  {
    bool in = inside(f.x, f.y, MARGIN_MM);
    v.x = f.x, v.y = f.y, v.residual = f.residual;
    v.reason = !in ? Reason::Outside : (f.residual > FAIR_MM) ? Reason::Disagree : Reason::Ok;
    v.outcome = (v.reason != Reason::Ok) ? Outcome::None : (f.residual <= GOOD_MM) ? Outcome::Hit : Outcome::Uncertain;
  }
};
