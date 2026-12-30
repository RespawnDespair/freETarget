#include "check.h"
#include "core/session.h"

static Verdict verdict(Outcome o, double x = 1, double y = 2)
{
  Verdict v;
  v.outcome = o, v.x = x, v.y = y, v.residual = 0.5;
  v.reason = (o == Outcome::None) ? Reason::Disagree : Reason::Ok;
  return v;
}
static const Verdict HIT = verdict(Outcome::Hit), NONE = verdict(Outcome::None);

static bool shoot(Session& s, const Verdict& v = HIT) { return s.add(v, s.tag(), 1000); }
static Card& card(Session& s, uint16_t id) { return s.find(id)->card; }

TEST(new_session)
{
  Session s;
  CHECK(s.mode == Mode::Ready);
  CHECK(s.shooters.size() == 1 && s.active == 1 && s.shooters[0].name.empty());
  CHECK(card(s, 1).card_id == "rings-12-140");
}

TEST(hit_is_numbered)
{
  Session s;
  uint32_t rev = s.rev;
  CHECK(shoot(s) && shoot(s));
  CHECK(s.rev > rev);
  CHECK(card(s, 1).shots[1].n == 2 && card(s, 1).shots[1].counted);
  CHECK(s.remove(1, 1, true) == Error::None);
  shoot(s);
  CHECK(card(s, 1).shots.back().n == 3);
  CHECK(card(s, 1).shots[0].removed);
  CHECK(s.remove(1, 9, true) == Error::UnknownShot);
  CHECK(s.remove(7, 1, true) == Error::UnknownShooter);
}

TEST(uncertain_is_not_counted)
{
  Session s;
  CHECK(shoot(s, verdict(Outcome::Uncertain)) && shoot(s, NONE));
  CHECK(!card(s, 1).shots[0].counted && !card(s, 1).shots[1].counted);
  CHECK(s.count(1, 1, true) == Error::None);
  CHECK(card(s, 1).shots[0].counted);
  CHECK(s.count(1, 2, true) == Error::BadValue);
  CHECK(!shoot(s, verdict(Outcome::Ignored)));
}

TEST(stopped_and_testing_add_nothing)
{
  Session s;
  s.stop();
  CHECK(!shoot(s));
  s.test();
  CHECK(s.mode == Mode::Testing && !shoot(s));
  s.stop();
  CHECK(card(s, 1).shots.empty());
}

TEST(sound_from_before_start)
{
  Session s;
  std::optional<Card> finished;
  s.shooter_add("Ben");
  s.stop();
  uint8_t t = s.tag();
  s.start();
  CHECK(!s.add(HIT, t, 1000));
  t = s.tag();
  s.switch_to(2);
  s.start();
  CHECK(!s.add(HIT, t, 1000));
  t = s.tag();
  s.new_card("rings-12-140", 1, false, finished);
  CHECK(!s.add(HIT, t, 1000));
  CHECK(shoot(s));
}

TEST(switch_stops)
{
  Session s;
  s.shooter_rename(1, "Anna");
  s.shooter_add("Ben");
  shoot(s);
  CHECK(s.switch_to(2) == Error::None);
  CHECK(s.mode == Mode::Stopped && s.active == 2);
  CHECK(card(s, 1).shots.size() == 1 && card(s, 2).shots.empty());
  s.start();
  shoot(s);
  CHECK(card(s, 2).shots.size() == 1 && card(s, 1).shots.size() == 1);
  uint32_t rev = s.rev;
  CHECK(s.switch_to(2) == Error::None);
  CHECK(s.mode == Mode::Ready && s.rev == rev);
  CHECK(s.switch_to(9) == Error::UnknownShooter);
}

TEST(next_turn_has_the_same_kind_of_card)
{
  Session s;
  s.shooter_rename(1, "Anna"), s.shooter_add("Ben");
  std::optional<Card> finished;
  s.new_card("planes", 1, false, finished);
  CHECK(card(s, 2).card_id == "rings-12-140");
  s.switch_to(2);
  CHECK(card(s, 2).card_id == "planes" && card(s, 1).card_id == "planes");
  s.start(), shoot(s);
  s.switch_to(1), s.change_card("apples"), s.switch_to(2);
  CHECK(card(s, 2).card_id == "planes");                       // there are shots on it: the score must not change
  s.remove(2, 1, true), s.switch_to(1);
  CHECK(card(s, 1).card_id == "planes");                       // empty, so it follows as well
  s.change_card("apples"), s.switch_to(2);
  CHECK(card(s, 2).card_id == "apples");                       // nothing left on it

  std::vector<Shooter> done;
  CHECK(s.begin_session({{1, 1, "planes"}, {2, 1, "apples"}}, 5, 1, 9, done) == Error::None);
  s.switch_to(2);
  CHECK(card(s, 2).card_id == "apples");                       // chosen so on purpose
  CHECK(s.begin_session({{1, 1, "planes"}, {2, 1, "planes"}}, 5, 1, 9, done) == Error::None);
  s.change_card("apples"), s.switch_to(2);
  CHECK(card(s, 2).card_id == "apples");
}

TEST(new_card_starts)
{
  Session s;
  std::optional<Card> finished;
  shoot(s);
  s.stop();
  CHECK(s.new_card("other", 5000, false, finished) == Error::None);
  CHECK(finished && finished->shots.size() == 1 && finished->card_id == "rings-12-140");
  CHECK(card(s, 1).card_id == "other" && card(s, 1).started_ms == 5000 && card(s, 1).shots.empty());
  CHECK(s.mode == Mode::Ready);
}

TEST(double_new_card)
{
  Session s;
  std::optional<Card> finished;
  shoot(s);
  s.new_card("rings-12-140", 1, false, finished);
  CHECK(finished.has_value());
  s.new_card("rings-12-140", 2, false, finished);
  CHECK(!finished.has_value());
  shoot(s);
  s.remove(1, 1, true);
  s.new_card("rings-12-140", 3, false, finished);
  CHECK(!finished.has_value());
}

TEST(history_full)
{
  Session s;
  std::optional<Card> finished;
  shoot(s);
  s.stop();
  CHECK(s.new_card("other", 1, true, finished) == Error::HistoryFull);
  CHECK(!finished && s.mode == Mode::Stopped && card(s, 1).shots.size() == 1 && card(s, 1).card_id == "rings-12-140");
  s.remove(1, 1, true);
  CHECK(s.new_card("other", 1, true, finished) == Error::None);     // nothing to save
}

TEST(magazine)
{
  Session s;
  s.shooter_rename(1, "A"), s.shooter_add("B"), s.shooter_add("C");
  s.shooter_away(2, true);
  CHECK(s.set_magazine(3) == Error::None);
  shoot(s), shoot(s, NONE);
  s.remove(1, 1, true);
  shoot(s);
  CHECK(s.mode == Mode::Ready);
  shoot(s);
  CHECK(s.mode == Mode::Stopped && s.proposed == 3 && s.active == 1);
  s.start();                                                       // carry on with the same shooter
  CHECK(s.proposed == 0);
  shoot(s), shoot(s);
  CHECK(s.mode == Mode::Ready);
  shoot(s);
  CHECK(s.mode == Mode::Stopped);
  s.shooter_away(3, true);
  s.start();
  shoot(s), shoot(s), shoot(s), shoot(s);
  CHECK(s.mode == Mode::Ready);                                    // nobody to change with
  CHECK(s.set_magazine(101) == Error::BadValue && s.magazine == 3);
}

TEST(double_tap_on_start_or_stop)
{
  Session s;
  uint8_t t = s.tag();
  s.start();
  CHECK(s.add(HIT, t, 1000));                                      // a sound in progress is kept
  s.stop();
  uint32_t rev = s.rev;
  s.stop();
  CHECK(s.rev == rev);
}

TEST(no_magazine)
{
  Session s;
  s.shooter_add("B");
  for (int i = 0; i != 50; i++)
  {
    shoot(s);
  }
  CHECK(s.mode == Mode::Ready);
}

TEST(move_shot)
{
  Session s;
  s.shooter_add("B");
  shoot(s), shoot(s);
  s.switch_to(2), s.start();
  shoot(s);
  CHECK(s.move(1, 2, 2) == Error::None);
  CHECK(card(s, 1).shots.size() == 1 && card(s, 2).shots.size() == 2 && card(s, 2).shots[1].n == 2);
  CHECK(s.move(1, 2, 2) == Error::UnknownShot && s.move(1, 1, 9) == Error::UnknownShooter);
  CHECK(s.move(1, 1, 1) == Error::None && card(s, 1).shots.size() == 1 && card(s, 1).shots[0].n == 1);
}

static Verdict lost() { Verdict v; v.outcome = Outcome::None, v.reason = Reason::Outside; return v; }

TEST(a_shot_that_comes_late)
{
  Session s;
  s.shooter_add("B");
  s.set_magazine(2);
  shoot(s);
  CHECK(s.add_late(lost(), 1, s.tag(), 5) && card(s, 1).shots.size() == 2 && card(s, 1).shots[1].n == 2 && !card(s, 1).shots[1].counted && card(s, 1).shots[1].at_ms == 5);
  CHECK(s.mode == Mode::Stopped && s.proposed == 2);         // the magazine is empty
  uint8_t before = s.tag();
  s.start();
  CHECK(s.add_late(lost(), 1, before, 6) && s.mode == Mode::Ready);                        // fired in the turn before
  shoot(s);
  CHECK(s.mode == Mode::Ready);
  shoot(s);
  CHECK(s.mode == Mode::Stopped);
  s.switch_to(2);
  uint32_t rev = s.rev;
  CHECK(s.add_late(lost(), 1, before, 7) && s.rev > rev && s.active == 2 && card(s, 2).shots.empty() && card(s, 1).shots.size() == 6);
  CHECK(!s.add_late(lost(), 9, before, 8));
  while ( !card(s, 1).full() ) s.add_late(lost(), 1, before, 9);
  CHECK(!s.add_late(lost(), 1, before, 9) && card(s, 1).shots.size() == MOST_SHOTS);
}

TEST(a_shot_in_doubt)
{
  Session s;
  shoot(s);
  CHECK(card(s, 1).shots[0].counted && s.doubt(1, 1));
  CHECK(!card(s, 1).shots[0].counted && card(s, 1).shots[0].outcome == Outcome::Uncertain && card(s, 1).shots[0].reason == Reason::Both);
  CHECK(s.count(1, 1, true) == Error::None && card(s, 1).shots[0].counted);
  CHECK(!s.doubt(1, 9) && !s.doubt(9, 1));
}

TEST(names)
{
  Session s;
  std::optional<Card> finished;
  CHECK(s.shooter_add("") == Error::BadValue);
  CHECK(s.shooter_add("1234567890123456789012345") == Error::BadValue);
  CHECK(s.shooter_add("ééééééééééééééééééééé") == Error::None);      // counts characters, not bytes
  CHECK(s.shooter_rename(2, "Ben") == Error::None && s.find(2)->name == "Ben");
  CHECK(s.shooter_remove(1, false, finished) == Error::None);
  CHECK(s.active == 2 && s.mode == Mode::Stopped);
  CHECK(s.shooter_remove(2, false, finished) == Error::BadValue);
  s.shooter_add("Cor");
  CHECK(s.shooters.back().id == 3);                                // numbers are not reused
  shoot(s);
}

TEST(remove_shooter_saves_card)
{
  Session s;
  std::optional<Card> finished;
  s.shooter_add("B");
  shoot(s);
  CHECK(s.shooter_remove(1, true, finished) == Error::HistoryFull && s.shooters.size() == 2);
  CHECK(s.shooter_remove(1, false, finished) == Error::None);
  CHECK(finished && finished->shots.size() == 1);
}

RUN_TESTS()
