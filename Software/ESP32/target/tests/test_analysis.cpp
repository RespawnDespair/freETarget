#include "check.h"
#include "core/analysis.h"
#include "ArduinoJson.h"
#include <cstring>
#include <fstream>
#include <map>
#include <string>

static const Frame TEST_FRAME{260, 13, 130, false};
static const Frame BOX{300, 13, 140, true};

// Changes as four clean sounds of 20 pulses would give them, for a pellet at (x, y).
static std::vector<Change> shot_at(double x, double y, const Frame& f, double temp_c)
{
  double c = (331.3 + 0.606 * temp_c) / 1000;
  double mx[4] = {-1, 1, 1, -1}, my[4] = {1, 1, -1, -1}, t[4], first = 1e9;
  for (int i = 0; i != 4; i++)
  {
    double a = (f.mic_mm[i] ? f.mic_mm[i] : f.sensor_mm / 2) / std::sqrt(2.0);
    mx[i] *= a, my[i] *= a;
    t[i] = std::sqrt((x - mx[i]) * (x - mx[i]) + (y - my[i]) * (y - my[i]) + f.z_mm * f.z_mm) / c;
    first = std::fmin(first, t[i]);
  }
  std::map<double, int> flips;
  for (int i = 0; i != 4; i++)
  {
    for (int p = 0; p != 20; p++)
    {
      flips[t[i] - first + p * 100] ^= 1 << i;
      flips[t[i] - first + p * 100 + 50] ^= 1 << i;
    }
  }
  std::vector<Change> out;
  uint8_t state = 0;
  for (auto& [when, bits] : flips)
  {
    state ^= bits;
    out.push_back({(float)when, state});
  }
  return out;
}

static Verdict judged(double x, double y, const Frame& f)
{
  auto c = shot_at(x, y, f, 6);
  return judge(c.data(), c.size(), 0, f, 6);
}

static const char* text(Outcome o)
{
  const char* names[] = {"ignored", "hit", "corrected", "uncertain", "none"};
  return names[(int)o];
}

static const char* text(Reason r)
{
  const char* names[] = {"ok", "missing_mic", "too_sensitive", "outside", "disagree"};
  return names[(int)r];
}

TEST(matches_python)
{
  std::ifstream expected("expected.jsonl");
  std::string line;
  int compared = 0;
  while ( std::getline(expected, line) )
  {
    JsonDocument e;
    CHECK(!deserializeJson(e, line));
    std::ifstream file(std::string("recordings/") + e["file"].as<const char*>());
    std::string raw;
    for (int i = 0; i != e["line"].as<int>(); i++)
    {
      std::getline(file, raw);
    }
    JsonDocument shot;
    CHECK(!deserializeJson(shot, raw));
    const char* order = e["mapping"];
    std::vector<Change> changes;
    for (JsonArray c : shot["changes"].as<JsonArray>())
    {
      changes.push_back({c[0].as<float>(), remap(c[1].as<uint8_t>(), order)});
    }
    Verdict v = judge(changes.data(), changes.size(), remap(shot["before"].as<uint8_t>(), order), TEST_FRAME, 6);
    bool same = !strcmp(text(v.outcome), e["outcome"]) && !strcmp(text(v.reason), e["reason"]);
    if ( !same )
    {
      printf("  %s:%d gives %s/%s, expected %s/%s\n", e["file"].as<const char*>(), e["line"].as<int>(), text(v.outcome), text(v.reason),
             e["outcome"].as<const char*>(), e["reason"].as<const char*>());
    }
    CHECK(same);
    if ( v.outcome == Outcome::Hit || v.outcome == Outcome::Corrected || v.outcome == Outcome::Uncertain )
    {
      CHECK_NEAR(v.x, e["x"].as<double>(), 0.1);
      CHECK_NEAR(v.y, e["y"].as<double>(), 0.1);
      CHECK_NEAR(v.residual, e["residual"].as<double>(), 0.1);
    }
    compared++;
  }
  printf("  %d recordings compared\n", compared);
  CHECK(compared > 200);
}

TEST(outside_is_never_a_hit)
{
  Verdict v = judged(90, 0, TEST_FRAME);
  CHECK(v.outcome == Outcome::None);
  CHECK(v.reason == Reason::Outside);
}

TEST(round_opening)
{
  CHECK(judged(60, 0, BOX).outcome == Outcome::Hit);
  CHECK(judged(60, 60, BOX).reason == Reason::Outside);
}

TEST(box_geometry)
{
  Verdict v = judged(-20, 30, BOX);
  CHECK(v.outcome == Outcome::Hit);
  CHECK_NEAR(v.x, -20, 0.1);
  CHECK_NEAR(v.y, 30, 0.1);
  CHECK(v.heard == 0x0F);
  CHECK(v.first == 0x0F);
  CHECK(v.early_mic == -1);
  CHECK(v.pulses[0] == 20);
}

TEST(own_distance_per_microphone)
{
  Frame real = TEST_FRAME;
  float mm[4] = {127, 131, 129, 124.5};                         // four different ones: a swap of two corners would show
  std::copy(mm, mm + 4, real.mic_mm);
  for (auto [x, y] : {std::pair{0.0, 0.0}, {-20.0, 30.0}, {45.0, -40.0}})
  {
    auto c = shot_at(x, y, real, 6);
    Verdict known = judge(c.data(), c.size(), 0, real, 6), unknown = judge(c.data(), c.size(), 0, TEST_FRAME, 6);
    CHECK(known.outcome == Outcome::Hit);
    CHECK_NEAR(known.x, x, 0.1);
    CHECK_NEAR(known.y, y, 0.1);
    CHECK_NEAR(known.residual, 0, 0.1);
    CHECK(std::hypot(unknown.x - x, unknown.y - y) > 1);        // the same recording without the measurements
    for (int i = 0; i != 4; i++)
    {
      Frame swapped = real;
      std::swap(swapped.mic_mm[i], swapped.mic_mm[(i + 1) % 4]);
      Verdict v = judge(c.data(), c.size(), 0, swapped, 6);
      CHECK(std::hypot(v.x - x, v.y - y) > 0.5 || v.residual > 0.5);
    }
  }
}

TEST(one_microphone_measured)
{
  Frame real = TEST_FRAME;
  real.mic_mm[2] = 126;
  auto c = shot_at(10, 5, real, 6);
  Verdict v = judge(c.data(), c.size(), 0, real, 6);
  CHECK_NEAR(v.x, 10, 0.1);
  CHECK_NEAR(v.y, 5, 0.1);
  v = judge(c.data(), c.size(), 0, TEST_FRAME, 6);
  CHECK(v.x > 11 && v.y < 4);                                   // S, bottom right, is nearer than expected: the shot seems to lie that way
}

TEST(remap_pins)
{
  CHECK(remap(0b0001, "ENSW") == 0b0010);
  CHECK(remap(0b0010, "ENSW") == 0b0001);
  CHECK(remap(0b1100, "ENSW") == 0b1100);
}

TEST(nothing_recorded)
{
  CHECK(judge(nullptr, 0, 0, TEST_FRAME, 6).outcome == Outcome::Ignored);
}

RUN_TESTS()
