#include "check.h"
#include <sys/stat.h>
#include "core/store.h"
#include "core/json_codec.h"
#include "ArduinoJson.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;
static const std::string NAME = "Jan \"Piet\" <b>é😀";

static std::string folder()
{
  char name[] = "/tmp/target-store-XXXXXX";
  return mkdtemp(name);
}
static std::string read(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static void write(const std::string& p, const std::string& t) { std::ofstream(p, std::ios::binary) << t; }

static void shoot(Session& s, Outcome o, double x)
{
  Verdict v;
  v.outcome = o, v.x = x, v.y = -2.25, v.residual = 0.75;
  s.add(v, s.tag(), 1798460000123);
}

static Session example()
{
  Session s;
  s.shooter_rename(1, NAME), s.shooter_add("Ben"), s.set_magazine(5), s.shooter_away(2, true);
  shoot(s, Outcome::Hit, 1.5), shoot(s, Outcome::Uncertain, 2.5), shoot(s, Outcome::Corrected, 3.5);
  s.remove(1, 1, true);
  s.move(1, 3, 2);
  s.switch_to(2);
  s.mixed = true;
  return s;
}

TEST(round_trip)
{
  std::string dir = folder();
  Session a = example(), b;
  CHECK(Store(dir).save_session(a));
  CHECK(Store(dir).load_session(b));
  CHECK(b.mode == Mode::Ready);
  CHECK(b.active == 2 && b.magazine == 5 && b.next_id == a.next_id && b.shooters.size() == 2);
  CHECK(b.shooters[0].name == NAME && b.shooters[1].away && b.mixed);
  CHECK(session_json(a) == session_json(b));
  CHECK(b.shooters[0].card.shots.size() == 2 && b.shooters[1].card.shots.size() == 1);
  const Shot& s = b.shooters[1].card.shots[0];
  CHECK(s.n == 1 && s.outcome == Outcome::Corrected && s.at_ms == 1798460000123 && s.counted && !s.removed);
  CHECK_NEAR(s.x, 3.5, 1e-6);
  fs::remove_all(dir);
}

TEST(turn_starts_again_after_loading)
{
  std::string dir = folder();
  Session a, b;
  a.shooter_add("Ben"), a.set_magazine(3);
  shoot(a, Outcome::Hit, 1), shoot(a, Outcome::Hit, 1);
  Store(dir).save_session(a), Store(dir).load_session(b);
  shoot(b, Outcome::Hit, 1), shoot(b, Outcome::Hit, 1);
  CHECK(b.mode == Mode::Ready);
  shoot(b, Outcome::Hit, 1);
  CHECK(b.mode == Mode::Stopped);
  fs::remove_all(dir);
}

TEST(cut_while_writing)
{
  std::string dir = folder(), other = folder();
  Session old = example(), fresh = example();
  shoot(fresh, Outcome::Hit, 9), fresh.start(), shoot(fresh, Outcome::Hit, 9);
  Store(dir).save_session(old);
  Store(other).save_session(fresh);
  std::string whole = read(other + "/now/session.json");
  bool good = true;
  for (size_t n = 0; n <= whole.size(); n++)
  {
    Session s;
    write(dir + "/now/session.json.tmp", whole.substr(0, n));
    good = good && Store(dir).load_session(s) && (session_json(s) == session_json(old));
  }
  CHECK(good);

  Store(dir).save_session(fresh);                       // the old one is now the backup
  for (size_t n = 0; n < whole.size(); n++)
  {
    Session s;
    write(dir + "/now/session.json", whole.substr(0, n));
    good = good && Store(dir).load_session(s) && (session_json(s) == session_json(old));
  }
  CHECK(good);
  fs::remove_all(dir), fs::remove_all(other);
}

TEST(cut_between_the_renames)
{
  std::string dir = folder();
  Session a = example(), s;
  Store(dir).save_session(a);
  fs::rename(dir + "/now/session.json", dir + "/now/session.json.tmp");
  CHECK(Store(dir).load_session(s) && session_json(s) == session_json(a));
  fs::remove_all(dir);
}

TEST(session_moves_to_its_own_folder)
{
  std::string dir = folder();
  Session old = example(), fresh = example(), s;
  shoot(fresh, Outcome::Hit, 9);
  Store(dir).save_text("session.json", session_json(old)), Store(dir).save_text("session.json", session_json(old));     // as earlier versions did
  Store st(dir);
  CHECK(st.load_session(s) && session_json(s) == session_json(old));
  mkdir((dir + "/now/session.json.tmp").c_str(), 0755);                     // the new place cannot be written: the old one stays
  CHECK(!st.save_session(fresh) && fs::exists(dir + "/session.json"));
  fs::remove_all(dir + "/now/session.json.tmp");
  CHECK(st.save_session(fresh));
  CHECK(Store(dir).load_session(s) && session_json(s) == session_json(fresh));
  for (const char* end : {"", ".tmp", ".bak"}) CHECK(!fs::exists(dir + "/session.json" + end));
  fs::remove_all(dir);
}

TEST(nothing_stored)
{
  std::string dir = folder(), text = "x";
  Session s;
  CHECK(!Store(dir).load_session(s));
  CHECK(s.shooters.size() == 1 && s.active == 1);
  CHECK(!Store(dir).load_text("settings.json", text) && text == "x");
  fs::remove_all(dir);
}

TEST(valid_file_with_nonsense)
{
  std::string dir = folder();
  for (const char* text : {"{}", "[]", "{\"active\":5,\"shooters\":[]}", "{\"active\":5,\"shooters\":[{\"id\":1}]}", "not json"})
  {
    Session s;
    Store(dir).save_text("now/session.json", text);
    CHECK(!Store(dir).load_session(s));
    CHECK(s.shooters.size() == 1 && s.find(s.active));
  }
  fs::remove_all(dir);
}

TEST(history_order)
{
  std::string dir = folder(), text;
  {
    Store st(dir);
    CHECK(st.add_history("{\"a\":1}") && st.add_history("{\"a\":2}") && st.add_history("{\"a\":3}"));
    auto top = st.history(0, 2);
    CHECK(top.size() == 2 && top[0] > top[1]);
    CHECK(st.history_get(top[0], text) && text == "{\"a\":3}");
    auto rest = st.history(top[1], 2);
    CHECK(rest.size() == 1 && st.history_get(rest[0], text) && text == "{\"a\":1}");
    CHECK(st.history_delete(top[0]) && !st.history_get(top[0], text) && !st.history_delete(top[0]));
  }
  Store st(dir);
  uint32_t newest = st.history(0, 1)[0];
  st.add_history("{\"a\":4}");
  CHECK(st.history(0, 1)[0] == newest + 2);             // the deleted number stays unused
  CHECK(st.history(0, 99).size() == 3);
  fs::remove_all(dir);
}

TEST(half_written_card_is_not_in_the_history)
{
  std::string f = folder();
  { Store st(f); st.add_history("{\"a\":1}"); }
  mkdir((f + "/card.tmp").c_str(), 0755);            // the card cannot be written now
  Store st(f);
  CHECK(!st.add_history("{\"a\":2}") && st.history(0, 9).size() == 1);
  CHECK(access((f + "/cards/00000002").c_str(), F_OK) != 0);          // first complete, then in its place
}

TEST(history_limit)
{
  std::string dir = folder();
  Store st(dir, 3, 3);
  st.add_history("1"), st.add_history("2");
  CHECK(!st.history_full());
  st.add_history("3");
  CHECK(st.history_full() && st.history(0, 9).size() == 3);
  CHECK(!st.add_history("4") && st.history(0, 9).size() == 3);
  fs::remove_all(dir);
}

TEST(recordings_limit)
{
  std::string dir = folder(), text;
  {
    Store st(dir, 3, 3);
    for (const char* t : {"1", "2", "3", "4", "5"})
    {
      CHECK(st.add_recording(t));
    }
  }
  Store st(dir, 3, 3);
  auto ids = st.recordings();
  CHECK(ids.size() == 3);
  CHECK(st.recording_get(ids[0], text) && text == "3");
  CHECK(st.recording_get(ids[2], text) && text == "5");
  fs::remove_all(dir);
}

TEST(photos)
{
  std::string dir = folder(), all, text;
  for (int i = 0; i != 5000; i++) all += (char)(i * 7);                  // every byte there is, also 0
  uint32_t first;
  {
    Store st(dir, 3, 3, 3);
    first = st.add_photo(all, 700, {});
    CHECK(first == 701 && st.photo_get(first, text) && text == all);     // starts where it is told, so two targets differ
    CHECK(st.add_photo("b", 5, {}) == 702 && st.add_photo("c", 5, {}) == 703);
    CHECK(st.add_photo("d", 5, {701}) == 704);                           // full: the oldest that is not in use goes
    CHECK(st.photo_get(701, text) && !st.photo_get(702, text) && st.photo_get(703, text));
  }
  Store st(dir, 3, 3, 3);
  CHECK(st.photo_get(704, text) && text == "d" && st.photo_delete(703) && !st.photo_delete(703) && !st.photo_get(703, text));
  CHECK(st.add_photo("e", 5, {701, 704}) == 705 && st.photo_delete(705) && Store(dir, 3, 3, 3).add_photo("e", 5, {}) == 706);     // a phone may remember 705
  Store again(dir, 3, 3, 3);
  CHECK(again.photo_delete(701) && again.photo_delete(704) && again.photo_delete(706) && Store(dir, 3, 3, 3).add_photo("e", 5, {}) == 707);
  fs::remove_all(dir);
  fs::create_directory(dir);
  Store full(dir, 3, 3, 3);
  CHECK(full.add_photo("x", 700, {}) == 701 && full.add_photo("x", 5, {}) == 702 && full.add_photo("x", 5, {}) == 703 && full.add_photo("e", 5, {701, 702, 703}) == 0 && full.photo_get(701, text));
  fs::remove_all(dir + "/photos");
  CHECK(full.add_photo("g", 5, {}) == 0);
  fs::remove_all(dir);
}

TEST(history_entry)
{
  Session s = example();
  JsonDocument d;
  std::string text = history_json(s.shooters[0], "{\"id\":\"rings-12-140\"}", "{\"left\":71.5}", {2, "HW", WeaponType::Pcp, 4.5}, 0.25, -1, 1798460001000);
  CHECK(!deserializeJson(d, text));
  CHECK(d["shooter"] == NAME && d["card"]["id"] == "rings-12-140" && d["margins"]["left"] == 71.5);
  CHECK(d["weapon"]["name"] == "HW" && d["weapon"]["type"] == "pcp" && d["calibre"] == 4.5 && d["dx"] == 0.25 && d["dy"] == -1 && d["ended"].as<int64_t>() == 1798460001000);
  CHECK(d["shots"].size() == 2 && d["shots"][0]["removed"] == true && d["shots"][1]["outcome"] == "uncertain");
  CHECK(!deserializeJson(d, history_json(s.shooters[0], "broken", "", {}, 0, 0, 1)) && d["card"].isNull() && d["margins"].isNull());
}

RUN_TESTS()
