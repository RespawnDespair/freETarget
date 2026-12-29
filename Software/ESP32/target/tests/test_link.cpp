#include "check.h"
#include "core/link.h"
#include <deque>
#include <random>

// Two targets with a network in between. Each has its own clock.
struct Pair
{
  Link    a{100}, b{7};                       // a leads
  int64_t now = 0, b_clock = 500000;
  Pair() { b.follow("ONE"); }
  void talk()
  {
    int64_t sent = now + b_clock;
    std::string answer = a.report(b.ask("TWO", "192.168.10.10"), "ONE", now);
    b.answer(answer, "192.168.10.9", sent, now + b_clock);
  }
  void run(int64_t ms, bool network = true, bool quiet = true)
  {
    for (int64_t end = now + ms; now < end; now += 20)
    {
      a.tick(now, quiet), b.tick(now + b_clock, quiet);
      if ( network && (now % 240 == 0) ) talk();
      CHECK(!(a.open() && b.open()));
    }
  }
  void shoot(Link& who) { who.shot(true, now + (&who == &b ? b_clock : 0)); }
};
static bool has(const Link& l, const char* text) { return l.json().find(text) != std::string::npos; }

TEST(alone_nothing_changes)
{
  Link l;
  l.tick(100, true);
  CHECK(l.open() && l.open_at(1) && l.json() == "null" && !l.follows());
  l.shot(true, 200);
  CHECK(l.open() && !l.give(false) && !l.give(true) && !l.forget() && l.rev == 0);
  l.follow("");
  CHECK(l.open() && l.json() == "null");
}

TEST(the_turn_goes_back_and_forth)
{
  Pair p;
  CHECK(p.a.open() && !p.b.open());
  p.run(1000);
  CHECK(p.a.open() && !p.b.open() && has(p.a, "\"connected\":true") && has(p.a, "\"name\":\"TWO\"") && has(p.a, "192.168.10.10") && has(p.b, "\"phase\":\"wait\""));
  p.shoot(p.a);
  CHECK(!p.a.open() && has(p.a, "\"phase\":\"hit\""));
  p.run(1000);
  CHECK(!p.a.open() && !p.b.open());          // people must see that it was counted
  p.run(1000);
  CHECK(!p.a.open() && p.b.open() && has(p.b, "\"phase\":\"listen\"") && has(p.a, "\"mine\":false"));
  p.b.shot(false, p.now + p.b_clock);
  CHECK(!p.b.open() && has(p.b, "\"phase\":\"heard\""));
  p.run(2000);
  CHECK(p.a.open() && !p.b.open());
}

TEST(only_when_it_is_quiet)
{
  Pair p;
  p.run(500);
  p.shoot(p.a);
  p.run(5000, true, false);
  CHECK(!p.a.open() && !p.b.open() && has(p.a, "\"mine\":true"));
  p.run(1000);
  CHECK(p.b.open());
}

TEST(more_shots_per_turn)
{
  Pair p;
  p.a.shots = 3;
  p.run(500);
  p.shoot(p.a), p.run(2000), p.shoot(p.a), p.run(2000);
  CHECK(p.a.open());
  p.shoot(p.a), p.run(2000);
  CHECK(!p.a.open() && p.b.open() && p.b.shots == 3);
  p.shoot(p.b), p.run(2000), p.shoot(p.b), p.run(2000);
  CHECK(p.b.open());
  p.shoot(p.b), p.run(2000);
  CHECK(p.a.open());
}

TEST(a_tap_gives_the_turn)
{
  Pair p;
  p.run(500);
  CHECK(p.a.give(false) && !p.a.open());
  p.run(500);
  CHECK(p.b.open());
  CHECK(p.a.give(true) && !p.a.open());       // first the other one has to know
  CHECK(p.b.open());
  p.run(600);
  CHECK(p.a.open() && !p.b.open());
  uint32_t rev = p.a.rev;
  CHECK(p.a.give(true) && p.a.open() && p.a.rev == rev);
  CHECK(!p.b.give(true));                     // only the leader decides
}

TEST(connection_lost_while_the_second_has_the_turn)
{
  Pair p;
  p.run(500), p.a.give(false), p.run(500);
  CHECK(p.b.open());
  p.run(2600, false);
  CHECK(p.b.open());
  p.run(600, false);
  CHECK(!p.b.open() && has(p.b, "\"connected\":false") && !p.a.open());
  p.run(3000, false);
  CHECK(!p.a.open() && has(p.a, "\"connected\":false"));
  p.run(500);
  CHECK(p.b.open());                          // back: its turn goes on
  p.run(1000, false);
  CHECK(p.a.give(true));
  p.run(2000, false);
  CHECK(!p.a.open());                         // it may still be listening
  p.run(3000, false);
  CHECK(p.a.open() && !p.b.open());
  p.shoot(p.a), p.run(2000, false);
  CHECK(p.a.open());                          // nobody there: shoot on alone
  CHECK(!p.a.give(false) && p.a.forget() && p.a.json() == "null");
}

TEST(a_sound_after_the_lease_does_not_count)
{
  Pair p;
  p.run(500), p.a.give(false), p.run(500);
  CHECK(p.b.open_at(p.now + p.b_clock) && !p.b.open_at(p.now + p.b_clock + 3100));      // also when tick was held up
}

TEST(an_answer_that_took_long_is_worth_less)
{
  Link a(100), b(7);
  b.follow("ONE");
  a.report(b.ask("TWO", "1.1.1.1"), "ONE", 0), a.give(false);
  std::string yours = a.report(b.ask("TWO", "1.1.1.1"), "ONE", 100);
  b.answer(yours, "x", 100, 2900), b.tick(2900, true);
  CHECK(b.open() && !b.open_at(3100));        // counted from the question
  b.tick(3120, true);
  CHECK(!b.open());
  b.answer(yours, "x", 100, 4000), b.tick(4000, true);
  CHECK(!b.open() && has(b, "\"connected\":false"));
}

TEST(a_new_name_is_still_the_same_target)
{
  Link a(100), b(7);
  b.follow("ONE");
  a.report(b.ask("TWO", "1.1.1.1"), "ONE", 0);
  CHECK(a.report(b.ask("RED", "1.1.1.1"), "ONE", 250).find("\"ok\":true") != std::string::npos && has(a, "\"name\":\"RED\""));
  CHECK(a.report(b.ask("RED", "2.2.2.2"), "ONE", 500).find("taken") != std::string::npos);
  b.follow("");
  a.report(b.ask("BLUE", "1.1.1.1"), "ONE", 750);
  CHECK(a.json() == "null");
}

TEST(restarts)
{
  Pair p;
  p.run(500), p.a.give(false), p.run(500);
  CHECK(p.b.open());
  p.b = Link(9), p.b.follow("ONE");           // the second: it gets its turn again
  p.run(600);
  CHECK(p.b.open());
  p.a = Link(55);                             // the leader: starts with the turn, as soon as the second has let go
  p.talk();
  CHECK(!p.a.open() && !p.b.open());
  p.run(600);
  CHECK(p.a.open());
}

TEST(leaving)
{
  Pair p;
  p.run(500), p.a.give(false), p.run(500);
  CHECK(!p.a.forget());
  p.b.follow("");
  CHECK(!p.b.open());
  p.run(500);
  CHECK(p.a.json() == "null" && p.a.open() && !p.b.open());                               // the second waits for its restart
}

TEST(nonsense_and_strangers)
{
  Pair p;
  p.run(500);
  auto bad = [&](const char* s) { return p.a.report(s, "ONE", p.now).find("\"ok\":false") != std::string::npos; };
  CHECK(bad("") && bad("{}") && bad("[1]") && bad(R"({"name":"TWO","address":"192.168.10.10"})"));
  CHECK(bad(R"({"name":"<b>","address":"192.168.10.10","turn":1,"finished":0,"open":false})"));
  CHECK(bad(R"({"name":"TWO","address":"evil.example/","turn":1,"finished":0,"open":false})"));
  CHECK(bad(R"({"name":"THREE","address":"192.168.10.11","turn":1,"finished":0,"open":false})") && has(p.a, "\"name\":\"TWO\""));
  CHECK(p.b.report(p.b.ask("X", "1.2.3.4"), "TWO", 0).find("not_leading") != std::string::npos);
  std::string before = p.b.json();
  for (const char* s : {"", "{}", "null", R"({"ok":true})", R"({"ok":false,"turn":5,"yours":true})", R"({"ok":true,"turn":"5","yours":true})"}) p.b.answer(s, "x", p.now + p.b_clock, p.now + p.b_clock);
  CHECK(p.b.json() == before);
  CHECK(p.b.allows("http://192.168.10.9") && p.b.allows("http://target.local") && !p.b.allows("http://192.168.10.99") && !p.b.allows("null") && !p.b.allows(""));
  CHECK(!p.a.allows("http://192.168.10.10") && !p.a.allows("http://target.local"));
}

// Whatever the network does: late, lost and overtaken messages, taps, shots and restarts of the second.
TEST(never_both_at_once)
{
  std::mt19937 dice(1);
  auto chance = [&](int n) { return dice() % n == 0; };
  int turns = 0;
  for (int round = 0; round != 200; round++)
  {
    Link    a(dice()), b(dice());
    int64_t b_clock = dice() % 1000000;
    b.follow("ONE");
    struct Letter { int64_t at, sent; std::string text; };
    std::deque<Letter> to_a;
    Letter  back{-1, 0, ""};
    int64_t asked = -1;
    int     quality = 1 + dice() % 4;
    bool    was_b = false;
    for (int64_t now = 0; now < 60000; now += 20)
    {
      if ( !chance(20) ) a.tick(now, !chance(3));
      if ( !chance(20) ) b.tick(now + b_clock, !chance(3));
      if ( (asked < 0 && now % 240 == 0) || (asked >= 0 && now - asked > 2000) )      // one question at a time; no answer in 2 s: the next
      {
        asked = now, back.at = -1;
        if ( !chance(1 + 2 * quality) ) to_a.push_back({now + (int64_t)(dice() % (chance(9) ? 6000 : 100)), now, b.ask("TWO", "1.1.1.1")});
      }
      for (size_t i = 0; i < to_a.size(); i++)
      {
        if ( to_a[i].at > now ) continue;
        Letter l = to_a[i];
        to_a.erase(to_a.begin() + i--);
        std::string answer = a.report(l.text, "ONE", now);                              // a late one is still handled
        if ( l.sent == asked && !chance(1 + 2 * quality) ) back = {now + (int64_t)(dice() % 300), l.sent, answer};
      }
      if ( back.at >= 0 && now >= back.at ) b.answer(back.text, "x", back.sent + b_clock, now + b_clock), back.at = asked = -1;
      if ( chance(400) ) a.give(chance(2));
      if ( chance(3000) ) b = Link(dice()), b.follow("ONE"), asked = back.at = -1;
      if ( a.open() && chance(60) ) a.shot(true, now);
      if ( b.open_at(now + b_clock) && chance(60) ) b.shot(true, now + b_clock);
      bool on_b = b.open_at(now + b_clock);
      turns += on_b && !was_b;
      was_b = on_b;
      if ( a.open() && on_b )
      {
        CHECK(!"both listen");
        return;
      }
    }
  }
  CHECK(turns > 500);                         // it did go back and forth
}

RUN_TESTS()
