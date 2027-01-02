// The listening part for the INMP441 as it runs on the board, with real shots from waves.jsonl coming in over two pretended I2S controllers.
#include "check.h"
#include "stub/Arduino.h"
#include "../src/board/measure_i2s.cpp"
#include "ArduinoJson.h"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

static const Frame TEST_FRAME{260, 8.5, 130, false};

struct Shot { std::vector<int16_t> wave; double x, y; };

static const std::vector<Shot>& shots()                  // the good ones
{
  static std::vector<Shot> all;
  std::ifstream file(all.empty() ? "waves.jsonl" : "");
  std::string   line;
  while ( all.empty() || file )
  {
    if ( !std::getline(file, line) ) break;
    JsonDocument d;
    deserializeJson(d, line);
    if ( !d["hole"].is<JsonArray>() ) continue;
    static const std::string digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<uint8_t> raw;
    uint32_t part = 0;
    int      bits = 0;
    for (const char* c = d["wave"]; *c && (*c != '='); c++)
    {
      part = part << 6 | (uint32_t)digits.find(*c);
      if ( (bits += 6) >= 8 ) raw.push_back((uint8_t)(part >> (bits -= 8)));
    }
    Shot s{std::vector<int16_t>(raw.size() / 2), d["x"], d["y"]};
    memcpy(s.wave.data(), raw.data(), raw.size());
    all.push_back(s);
  }
  return all;
}

// Silence has some noise in the lowest bits, by which the pairs are compared.
struct Sound
{
  std::vector<int32_t> v;
  explicit Sound(double seconds)
  {
    srand(1);
    v.resize((size_t)(seconds * WAVE_HZ) * 4);
    for (int32_t& x : v) x = rand() % 4001 - 2000;
  }
  Sound& shot(double at, const Shot& s, double loud = 1)
  {
    size_t from = (size_t)(at * WAVE_HZ) * 4;
    for (size_t i = 0; i != s.wave.size(); i++) v[from + i] = (int32_t)(loud * s.wave[i]) * 256 + (v[from + i] & 0xFF);
    return *this;
  }
  Sound& silent(int mic, double from = 0, double to = 1e9)
  {
    for (size_t i = (size_t)(from * WAVE_HZ); i < std::min(v.size() / 4, (size_t)(to * WAVE_HZ)); i++) v[4 * i + mic] = 0;
    return *this;
  }
  Sound& noise(int mic, double from, double to)
  {
    for (size_t i = (size_t)(from * WAVE_HZ); i < (size_t)(to * WAVE_HZ); i++) v[4 * i + mic] = (rand() % 2 ? 1 : -1) * 2000000;
    return *this;
  }
};

struct Heard { Verdict v; bool slipped; uint8_t tag; uint32_t start_ms, at_ms; };

// Runs the measuring task until the sound is finished. each_ms: what else the other core does.
static std::vector<Heard> run(const Sound& s, long late = 0, long drop = -1, std::function<void()> each_ms = nullptr)
{
  std::vector<Heard> out;
  board = Board();
  board.sound = s.v, board.late = late, board.drop = drop;
  memset((void*)&pairs, 0, sizeof(pairs));
  scan = Scan();
  pause_wanted = armed = synced = false;
  tag_now = stuck = dead = 0, failed = 0;
  measure_begin();
  board.every_ms = [&] {
    if ( each_ms ) each_ms();
    if ( ready->given )
    {
      const Recording* r = measure_wait(0);
      out.push_back({judge_wave(r->wave, r->n, "NESW", TEST_FRAME, 4), r->slipped, r->tag, r->start_ms, millis()});
      measure_release();
    }
  };
  try { started_task(NULL); }
  catch ( Over ) {}
  return out;
}
static bool at(const Heard& h, const Shot& s) { return std::hypot(h.v.x - s.x, h.v.y - s.y) < 0.6 && !h.slipped && h.v.reason == Reason::Ok; }

TEST(every_shot_finds_its_place)
{
  const std::vector<Shot>& all = shots();
  CHECK(all.size() == 20);
  long late[] = {0, 1, 7, 333, -5};
  for (int part = 0; part != 5; part++)
  {
    Sound s(1.5 + 4 * 1.5);
    for (int i = 0; i != 4; i++) s.shot(1.5 + 1.5 * i, all[4 * part + i]);
    std::vector<Heard> h = run(s, late[part]);
    CHECK(h.size() == 4 && pairs.offset == -late[part]);
    for (size_t i = 0; i != h.size(); i++)
    {
      CHECK(at(h[i], all[4 * part + i]));
      CHECK(std::abs((int)h[i].start_ms - (1520 + 1500 * (int)i)) < 30 && h[i].at_ms - h[i].start_ms < 200);
    }
  }
  CHECK(started_core == 1 && measure_dead() == 0 && measure_stuck() == 0);
}

TEST(a_lost_block_is_noticed)
{
  Sound s(5);
  s.shot(1.5, shots()[0]).shot(3, shots()[1]);
  std::vector<Heard> h = run(s, 7, 60000);               // between start and the first shot
  CHECK(h.size() == 2 && h[0].slipped && at(h[1], shots()[1]));
}

TEST(wires_without_a_signal)
{
  Sound s(5);
  std::vector<Heard> h = run(s.shot(3, shots()[0]).silent(2));
  CHECK(measure_dead() == 0b0100 && h.size() == 1 && h[0].v.reason == Reason::MissingMic);
  h = run(Sound(6).shot(3, shots()[0]).silent(0).silent(1));       // nothing to compare the pairs by
  CHECK(measure_dead() == 0b0011 && !measure_armed() && h.empty());
  run(Sound(6).silent(1, 3, 4.9));                       // a loose wire comes back
  CHECK(measure_dead() == 0 && measure_armed());
  uint8_t seen = 0;
  run(Sound(6).silent(1, 3, 5.5), 0, -1, [&] { seen |= measure_dead(); });
  CHECK(seen == 0b0010);
}

TEST(nothing_is_recorded_in_a_pause)
{
  Sound s(6);
  s.shot(2, shots()[0]).shot(4, shots()[1]);
  bool stopped = false;
  std::vector<Heard> h = run(s, 0, -1, [&] {
    if ( millis() == 1500 ) pause_wanted = true;
    if ( paused && paused->given ) { paused->given = 0; stopped = true; CHECK(!measure_armed()); }
    if ( millis() == 2500 ) { CHECK(stopped); measure_tag(5); measure_resume(); }
  });
  CHECK(h.size() == 1 && at(h[0], shots()[1]) && h[0].tag == 5);
}

TEST(a_microphone_that_keeps_making_noise)
{
  uint8_t seen = 0;
  Sound   s(9);
  std::vector<Heard> h = run(s.noise(3, 1, 6).shot(7.5, shots()[2]), 0, -1, [&] { seen |= measure_stuck(); });
  CHECK(seen == 0b1000 && measure_stuck() == 0 && at(h.back(), shots()[2]));
}

RUN_TESTS()
