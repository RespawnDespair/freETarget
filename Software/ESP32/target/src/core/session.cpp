#include "session.h"
#include <algorithm>

static Shot* find_shot(Card& card, uint16_t n)
{
  auto s = std::find_if(card.shots.begin(), card.shots.end(), [n](const Shot& shot) { return shot.n == n; });
  return s == card.shots.end() ? nullptr : &*s;
}

static uint16_t next_number(const Card& card)
{
  uint16_t n = 0;
  for (const Shot& s : card.shots)
  {
    n = std::max(n, s.n);
  }
  return n + 1;
}

static bool good_name(const std::string& name)
{
  size_t characters = 0;
  for (unsigned char c : name)
  {
    characters += (c & 0xC0) != 0x80;       // not a continuation byte of UTF-8
    if ( c < ' ' )
    {
      return false;
    }
  }
  return (characters >= 1) && (characters <= 24);
}

bool Card::worth_saving() const
{
  return std::any_of(shots.begin(), shots.end(), [](const Shot& s) { return !s.removed; });
}

Shooter* Session::find(uint16_t id)
{
  auto s = std::find_if(shooters.begin(), shooters.end(), [id](const Shooter& x) { return x.id == id; });
  return s == shooters.end() ? nullptr : &*s;
}

Weapon* Session::find_weapon(uint16_t id)
{
  auto w = std::find_if(weapons.begin(), weapons.end(), [id](const Weapon& x) { return x.id == id; });
  return w == weapons.end() ? nullptr : &*w;
}

void Session::begin(Mode m)
{
  mode = ((m == Mode::Ready) && find(active)->card.full()) ? Mode::Stopped : m;
  proposed = 0;
  turn_from_ = find(active)->card.shots.size();
  tag_++;
  rev++;
}

uint16_t Session::next_shooter() const
{
  size_t at = 0;
  while ( shooters[at].id != active )
  {
    at++;
  }
  for (size_t i = 1; i != shooters.size(); i++)
  {
    const Shooter& s = shooters[(at + i) % shooters.size()];
    if ( !s.away )
    {
      return s.id;
    }
  }
  return 0;
}

bool Session::add(const Verdict& v, uint8_t tag, int64_t at_ms)
{
  if ( (mode != Mode::Ready) || waiting || (tag != tag_) || (v.outcome == Outcome::Ignored) )
  {
    return false;
  }
  put(find(active)->card, v, at_ms);
  stop_if_done();
  return true;
}

void Session::put(Card& card, const Verdict& v, int64_t at_ms)
{
  bool counted = (v.outcome == Outcome::Hit) || (v.outcome == Outcome::Corrected);
  card.shots.push_back({next_number(card), v.outcome, v.reason, (float)v.x, (float)v.y, (float)v.residual, at_ms, counted, false});
  rev++;
}

void Session::stop_if_done()
{
  Card&  card = find(active)->card;
  size_t from = std::min(turn_from_, card.shots.size());
  auto   fired = std::count_if(card.shots.begin() + from, card.shots.end(), [](const Shot& s) { return !s.removed; });
  if ( magazine && (fired >= magazine) )
  {
    uint16_t next = next_shooter();
    if ( next )
    {
      begin(Mode::Stopped);
      proposed = next;
    }
  }
  if ( card.full() && (mode == Mode::Ready) )
  {
    begin(Mode::Stopped);
  }
}

bool Session::add_late(const Verdict& v, uint16_t shooter, uint8_t tag, int64_t at_ms)
{
  Shooter* s = find(shooter);
  if ( !s || s->card.full() )
  {
    return false;
  }
  put(s->card, v, at_ms);
  if ( shooter == active )
  {
    turn_from_ += tag != tag_;                // an earlier turn: not from this magazine
    if ( mode == Mode::Ready )
    {
      stop_if_done();
    }
  }
  return true;
}

bool Session::doubt(uint16_t shooter, uint16_t n)
{
  Shooter* s = find(shooter);
  Shot*    shot = s ? find_shot(s->card, n) : nullptr;
  if ( !shot )
  {
    return false;
  }
  shot->outcome = Outcome::Uncertain;
  shot->reason = Reason::Both;
  shot->counted = false;
  rev++;
  return true;
}

void Session::wait(bool on)
{
  if ( on != waiting )
  {
    waiting = on;
    tag_++;                                  // a sound that is being recorded belongs to the other turn
    rev++;
  }
}

Error Session::start()
{
  if ( find(active)->card.full() )
  {
    return Error::CardFull;
  }
  if ( mode != Mode::Ready )
  {
    begin(Mode::Ready);
  }
  return Error::None;
}

Error Session::stop()
{
  if ( mode != Mode::Stopped )
  {
    begin(Mode::Stopped);
  }
  return Error::None;
}

Error Session::test()
{
  if ( mode != Mode::Testing )
  {
    begin(Mode::Testing);
  }
  return Error::None;
}

Error Session::switch_to(uint16_t id)
{
  if ( !find(id) )
  {
    return Error::UnknownShooter;
  }
  if ( id != active )
  {
    Card& next = find(id)->card;
    if ( !mixed && !next.worth_saving() )
    {
      next.card_id = find(active)->card.card_id;       // most likely the same kind of paper as the turn before
    }
    active = id;
    begin(Mode::Stopped);
  }
  return Error::None;
}

Error Session::new_card(const std::string& card_id, int64_t now_ms, bool history_full, std::optional<Card>& finished)
{
  finished.reset();
  Card& card = find(active)->card;
  if ( card.worth_saving() )
  {
    if ( history_full )
    {
      return Error::HistoryFull;
    }
    finished = std::move(card);
  }
  card = Card{card_id, now_ms, {}};
  begin(Mode::Ready);
  return Error::None;
}

Error Session::change_card(const std::string& card_id)
{
  find(active)->card.card_id = card_id;
  rev++;
  return Error::None;
}

Error Session::change_weapon(uint16_t weapon)
{
  if ( !find_weapon(weapon) )
  {
    return Error::UnknownWeapon;
  }
  find(active)->weapon = weapon;
  rev++;
  return Error::None;
}

Error Session::begin_session(const std::vector<Place>& places, int size, int64_t now_ms, size_t history_room, std::vector<Shooter>& finished)
{
  finished.clear();
  if ( places.empty() || (size < 0) || (size > 100) )
  {
    return Error::BadValue;
  }
  for (size_t i = 0; i != places.size(); i++)
  {
    if ( !find(places[i].shooter) )
    {
      return Error::UnknownShooter;
    }
    if ( !find_weapon(places[i].weapon) )
    {
      return Error::UnknownWeapon;
    }
    for (size_t j = 0; j != i; j++)
    {
      if ( places[i].shooter == places[j].shooter )
      {
        return Error::BadValue;
      }
    }
  }
  if ( (size_t)std::count_if(shooters.begin(), shooters.end(), [](const Shooter& s) { return s.card.worth_saving(); }) > history_room )
  {
    return Error::HistoryFull;
  }
  for (Shooter& s : shooters)
  {
    if ( s.card.worth_saving() )
    {
      finished.push_back(s);
    }
    s.card = Card{s.card.card_id, now_ms, {}};
    s.away = true;
  }
  for (const Place& p : places)
  {
    Shooter* s = find(p.shooter);
    s->away = false;
    s->weapon = p.weapon;
    s->card.card_id = p.card_id;
  }
  active = places[0].shooter;
  magazine = (uint16_t)size;
  mixed = std::any_of(places.begin(), places.end(), [&](const Place& p) { return p.card_id != places[0].card_id; });
  begin(Mode::Stopped);
  return Error::None;
}

static bool good_weapon(const Weapon& w)
{
  return good_name(w.name) && (w.calibre >= 4) && (w.calibre <= 10);
}

Error Session::weapon_add(const Weapon& w)
{
  if ( !good_weapon(w) || (weapons.size() >= 20) )
  {
    return Error::BadValue;
  }
  weapons.push_back(w);
  weapons.back().id = next_weapon_id++;
  rev++;
  return Error::None;
}

Error Session::weapon_edit(const Weapon& w)
{
  Weapon* old = find_weapon(w.id);
  if ( !old )
  {
    return Error::UnknownWeapon;
  }
  if ( !good_weapon(w) )
  {
    return Error::BadValue;
  }
  *old = w;
  rev++;
  return Error::None;
}

Error Session::weapon_remove(uint16_t id)
{
  Weapon* w = find_weapon(id);
  if ( !w )
  {
    return Error::UnknownWeapon;
  }
  if ( weapons.size() == 1 )
  {
    return Error::BadValue;
  }
  if ( std::any_of(shooters.begin(), shooters.end(), [id](const Shooter& s) { return (s.weapon == id) && !s.card.shots.empty(); }) )
  {
    return Error::WeaponInUse;                // another calibre would change the score
  }
  weapons.erase(weapons.begin() + (w - weapons.data()));
  for (Shooter& s : shooters)
  {
    if ( s.weapon == id )
    {
      s.weapon = weapons[0].id;
    }
  }
  rev++;
  return Error::None;
}

Error Session::set_magazine(int size)
{
  if ( (size < 0) || (size > 100) )
  {
    return Error::BadValue;
  }
  magazine = (uint16_t)size;
  rev++;
  return Error::None;
}

Error Session::remove(uint16_t shooter, uint16_t n, bool removed)
{
  Shooter* s = find(shooter);
  if ( !s )
  {
    return Error::UnknownShooter;
  }
  Shot* shot = find_shot(s->card, n);
  if ( !shot )
  {
    return Error::UnknownShot;
  }
  shot->removed = removed;
  rev++;
  return Error::None;
}

Error Session::count(uint16_t shooter, uint16_t n, bool counted)
{
  Shooter* s = find(shooter);
  if ( !s )
  {
    return Error::UnknownShooter;
  }
  Shot* shot = find_shot(s->card, n);
  if ( !shot )
  {
    return Error::UnknownShot;
  }
  if ( shot->outcome == Outcome::None )
  {
    return Error::BadValue;
  }
  shot->counted = counted;
  rev++;
  return Error::None;
}

Error Session::move(uint16_t from, uint16_t n, uint16_t to)
{
  Shooter* a = find(from);
  Shooter* b = find(to);
  if ( !a || !b )
  {
    return Error::UnknownShooter;
  }
  Shot* shot = find_shot(a->card, n);
  if ( !shot )
  {
    return Error::UnknownShot;
  }
  if ( a == b )
  {
    return Error::None;
  }
  if ( b->card.full() )
  {
    return Error::CardFull;
  }
  Shot   moved = *shot;
  size_t at = (size_t)(shot - a->card.shots.data());
  a->card.shots.erase(a->card.shots.begin() + at);
  moved.n = next_number(b->card);
  b->card.shots.push_back(moved);
  if ( (from == active) && (at < turn_from_) )
  {
    turn_from_--;
  }
  if ( to == active )
  {
    turn_from_++;           // fired by someone else: not from this magazine
  }
  rev++;
  return Error::None;
}

Error Session::shooter_add(const std::string& name)
{
  if ( !good_name(name) || (shooters.size() >= 20) )
  {
    return Error::BadValue;
  }
  Card card;
  card.card_id = find(active)->card.card_id;           // most likely the same kind of paper
  shooters.push_back({next_id++, name, false, card, find(active)->weapon});
  rev++;
  return Error::None;
}

Error Session::shooter_rename(uint16_t id, const std::string& name)
{
  Shooter* s = find(id);
  if ( !s )
  {
    return Error::UnknownShooter;
  }
  if ( !good_name(name) )
  {
    return Error::BadValue;
  }
  s->name = name;
  rev++;
  return Error::None;
}

Error Session::shooter_away(uint16_t id, bool away)
{
  Shooter* s = find(id);
  if ( !s )
  {
    return Error::UnknownShooter;
  }
  s->away = away;
  rev++;
  return Error::None;
}

Error Session::shooter_remove(uint16_t id, bool history_full, std::optional<Card>& finished)
{
  finished.reset();
  Shooter* s = find(id);
  if ( !s )
  {
    return Error::UnknownShooter;
  }
  if ( shooters.size() == 1 )
  {
    return Error::BadValue;
  }
  if ( s->card.worth_saving() )
  {
    if ( history_full )
    {
      return Error::HistoryFull;
    }
    finished = std::move(s->card);
  }
  size_t at = (size_t)(s - shooters.data());
  shooters.erase(shooters.begin() + at);
  if ( id == active )
  {
    active = shooters[at % shooters.size()].id;
    begin(Mode::Stopped);
  }
  if ( proposed == id )
  {
    proposed = 0;
  }
  rev++;
  return Error::None;
}
