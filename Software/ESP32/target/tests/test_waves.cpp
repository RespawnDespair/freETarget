#include "check.h"
#include "core/recording.h"
#include "ArduinoJson.h"
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

static const Frame TEST_FRAME{260, 8.5, 130, false};

static std::vector<uint8_t> bytes(const std::string& s)
{
  static const std::string digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::vector<uint8_t> out;
  uint32_t part = 0;
  int      bits = 0;
  for (char c : s)
  {
    if ( c == '=' ) break;
    part = part << 6 | (uint32_t)digits.find(c);
    if ( (bits += 6) >= 8 ) out.push_back((uint8_t)(part >> (bits -= 8)));
  }
  return out;
}

struct Shot
{
  JsonDocument d;
  std::vector<uint8_t> raw;
  const Sample4* wave() const { return (const Sample4*)raw.data(); }
  size_t n() const { return raw.size() / sizeof(Sample4); }
  bool shot() const { return !d["soft"].as<bool>() && !d["disturbance"].as<bool>(); }
};

static std::vector<Shot>& shots()
{
  static std::vector<Shot> all;
  if ( all.empty() )
  {
    std::ifstream file("waves.jsonl");
    std::string   line;
    while ( std::getline(file, line) )
    {
      Shot s;
      deserializeJson(s.d, line);
      s.raw = bytes(s.d["wave"]);
      all.push_back(std::move(s));
    }
  }
  return all;
}
static Verdict judged(const Shot& s) { return judge_wave(s.wave(), s.n(), "NESW", TEST_FRAME, 4); }

TEST(matches_python)
{
  int real = 0;
  for (Shot& s : shots())
  {
    Verdict v = judged(s);
    int before = failures();
    CHECK((v.outcome != Outcome::Ignored) == s.shot());
    if ( s.shot() )
    {
      real++;
      // Not equal: an overloaded microphone also gives tones close to the highest that fit in 48 kHz, and the two versions fill in
      // between the samples in another way. That is 1 us at most.
      CHECK_NEAR(v.x, s.d["x"].as<double>(), s.d["hole"].isNull() ? 0.6 : 0.3);
      CHECK_NEAR(v.y, s.d["y"].as<double>(), 0.3);
      CHECK_NEAR(v.residual, s.d["residual"].as<double>(), 0.3);
      CHECK(v.early_mic == (s.d["moved"].isNull() ? -1 : s.d["moved"].as<int>()));
      CHECK((v.outcome == Outcome::Corrected) == !s.d["moved"].isNull());
    }
    if ( failures() != before ) printf("  %s:%d\n", s.d["file"].as<const char*>(), s.d["line"].as<int>());
  }
  CHECK(shots().size() == 30 && real == 24);
}

TEST(places_against_the_holes)
{
  int holes = 0, close = 0;
  for (Shot& s : shots())
  {
    if ( !s.d["hole"].is<JsonArray>() ) continue;
    Verdict v = judged(s);
    double  off = std::hypot(v.x - s.d["hole"][0].as<double>(), v.y - s.d["hole"][1].as<double>());
    CHECK(off < 3 && v.reason == Reason::Ok);
    holes++, close += off < 1.5;
  }
  CHECK(holes == 20 && close >= 16);
  printf("  %d of %d within 1.5 mm of the hole\n", close, holes);
}

TEST(ricochet_beside_the_card)
{
  for (Shot& s : shots())
  {
    if ( (s.d["file"] == "shots_20270102e") && (s.d["line"] == 2) )
    {
      for (double part : {1., .98, .96, .94, .92})       // a little less loud: the same shot, other points on the slopes
      {
        std::vector<int16_t> less(s.n() * 4);
        for (size_t i = 0; i != less.size(); i++) less[i] = (int16_t)(part * ((const int16_t*)s.raw.data())[i]);
        Verdict v = judge_wave((const Sample4*)less.data(), s.n(), "NESW", TEST_FRAME, 4);
        CHECK(v.outcome == Outcome::None && v.reason == Reason::Outside);
      }
    }
  }
}

TEST(soft_sounds)
{
  for (Shot& s : shots())
  {
    if ( s.shot() ) continue;
    Verdict v = judged(s);
    int     heard = __builtin_popcount(v.heard);
    CHECK(v.outcome == Outcome::Ignored && (heard < 3) == s.d["disturbance"].as<bool>());
    CHECK(v.nearest >= 0 && v.pulses[v.nearest] > 92 && v.pulses[v.nearest] <= 120);
  }
}

TEST(order_of_the_inputs)
{
  const Shot& s = shots()[6];
  std::vector<int16_t> other(s.n() * 4);
  for (size_t i = 0; i != s.n(); i++)
  {
    const int to[4] = {1, 0, 2, 3};                     // N and E swapped
    for (int m = 0; m != 4; m++) other[4 * i + to[m]] = s.wave()[i][m];
  }
  Verdict a = judged(s), b = judge_wave((const Sample4*)other.data(), s.n(), "ENSW", TEST_FRAME, 4);
  CHECK(a.outcome == Outcome::Hit && std::hypot(a.x - b.x, a.y - b.y) < 0.02 && a.nearest == b.nearest && !memcmp(a.pulses, b.pulses, sizeof(a.pulses)));
}

TEST(one_microphone_without_sound)
{
  Shot s = shots()[5];
  for (int dead = 0; dead != 4; dead++)
  {
    std::vector<uint8_t> raw = s.raw;
    for (size_t i = 0; i != s.n(); i++) ((Sample4*)raw.data())[i][dead] = 0;
    Verdict v = judge_wave((const Sample4*)raw.data(), s.n(), "NESW", TEST_FRAME, 4);
    CHECK(v.outcome == Outcome::None && v.reason == Reason::MissingMic && v.heard == (15 ^ (1 << dead)));
  }
}

TEST(slipped_pairs_give_no_place)
{
  const Shot& s = shots()[6];
  Verdict v = judge_wave(s.wave(), s.n(), "NESW", TEST_FRAME, 4, true);
  CHECK(v.outcome == Outcome::None && v.reason == Reason::Disagree && v.heard == 15 && v.x == 0 && v.y == 0);
  const Shot& soft = shots()[14];
  CHECK(soft.d["soft"] == true && judge_wave(soft.wave(), soft.n(), "NESW", TEST_FRAME, 4, true).outcome == Outcome::Ignored);
}

TEST(odd_input)
{
  Sample4 quiet[2000] = {};
  CHECK(judge_wave(quiet, 2000, "NESW", TEST_FRAME, 4).outcome == Outcome::Ignored);
  CHECK(judge_wave(quiet, 0, "NESW", TEST_FRAME, 4).outcome == Outcome::Ignored);
  CHECK(judge_wave(quiet, 10, "NESW", TEST_FRAME, 4).outcome == Outcome::Ignored);
  for (auto& q : quiet) for (int16_t& v : q) v = INT16_MIN;
  judge_wave(quiet, 2000, "NESW", TEST_FRAME, 4);
  for (size_t at : {0u, 5u, 1000u, 1990u, 1999u})      // the bang at the very edge of the recording
  {
    Sample4 w[2000] = {};
    for (size_t i = at; i != 2000 && i < at + 40; i++) for (int16_t& v : w[i]) v = (i & 4) ? INT16_MAX : INT16_MIN;
    judge_wave(w, 2000, "NESW", TEST_FRAME, 4);
    Part p = loudest_part(w, 2000);
    CHECK(p.from + p.n <= 2000 && p.from <= at);
  }
}

TEST(recording_keeps_enough)
{
  for (Shot& s : shots())
  {
    if ( !s.shot() ) continue;
    std::string  line = recording_json(s.wave(), s.n(), "NESW", 1798900000000);
    JsonDocument d;
    CHECK(!deserializeJson(d, line) && line.find('\n') == std::string::npos && line.size() < 16000);
    CHECK(d["kind"] == "wave" && d["mic"] == "INMP441" && d["rate"] == 48000 && d["mapping"] == "NESW" && d["time"].as<std::string>().size() == 20);
    std::vector<uint8_t> raw = bytes(d["wave"]);
    Verdict a = judged(s), b = judge_wave((const Sample4*)raw.data(), raw.size() / 8, "NESW", TEST_FRAME, 4);
    CHECK(raw.size() == 1440 * 8 && a.outcome == b.outcome && a.reason == b.reason);
    CHECK_NEAR(a.x, b.x, 0.05);
    CHECK_NEAR(a.y, b.y, 0.05);
    size_t from = 960 - d["before"].as<int>();
    CHECK(!memcmp(raw.data(), s.wave() + from, raw.size()));
  }
}

RUN_TESTS()
