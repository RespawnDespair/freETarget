// Who shoots at which card, and which shots are on it. No input or output here.
#pragma once
#include "analysis.h"
#include <optional>
#include <string>
#include <vector>

enum class Mode : uint8_t { Ready, Stopped, Testing };
enum class Error : uint8_t { None, UnknownShooter, UnknownShot, HistoryFull, BadValue, CardFull, UnknownWeapon, WeaponInUse };
enum class WeaponType : uint8_t { BreakBarrel, Pcp, Co2, Pump, Other };

static const size_t MOST_SHOTS = 100;   // on one card; more is noise, and would make the page slow

struct Shot
{
  uint16_t n;
  Outcome  outcome;
  Reason   reason;
  float    x, y, residual;      // mm, without the x/y correction
  int64_t  at_ms;               // 0: time unknown
  bool     counted, removed;
};

struct Card
{
  std::string card_id = "rings-12-140";
  int64_t     started_ms = 0;
  std::vector<Shot> shots;
  bool worth_saving() const;
  bool full() const { return shots.size() >= MOST_SHOTS; }
};

struct Weapon
{
  uint16_t    id = 1;
  std::string name;             // empty only for the one that is there from the start
  WeaponType  type = WeaponType::Other;
  double      calibre = 4.5;    // mm
};

struct Shooter
{
  uint16_t    id;
  std::string name;
  bool        away;             // does not take part
  Card        card;
  uint16_t    weapon = 1;       // of the open card
};

struct Place { uint16_t shooter, weapon; std::string card_id; };      // who takes part in a session, with what

class Session
{
public:
  uint32_t rev = 1;             // rises with every change
  Mode     mode = Mode::Ready;
  bool     waiting = false;     // the target next to it has the turn: Ready, but not listening. Not stored
  uint16_t active = 1;
  uint16_t proposed = 0;        // next shooter after a full magazine, 0 if none
  uint16_t magazine = 0;        // 0: off
  bool     mixed = false;       // this session began with different kinds of cards: then they stay as chosen
  uint16_t next_id = 2;
  uint16_t next_weapon_id = 2;
  std::vector<Shooter> shooters = {{1, "", false, {}}};
  std::vector<Weapon>  weapons = {Weapon()};         // never empty

  Shooter* find(uint16_t id);
  Weapon*  find_weapon(uint16_t id);

  // The tag at the first edge of a sound tells whether it belongs to the present shooter, card and mode.
  uint8_t tag() const { return tag_; }
  bool add(const Verdict& v, uint8_t tag, int64_t at_ms);

  // Decided some seconds after it was heard: goes on the card of who shot then, whatever has happened since.
  bool add_late(const Verdict& v, uint16_t shooter, uint8_t tag, int64_t at_ms);
  bool doubt(uint16_t shooter, uint16_t n);          // perhaps no shot at all: does not count until someone says so

  void wait(bool on);
  bool hears() const { return (mode == Mode::Testing) || ((mode == Mode::Ready) && !waiting); }

  Error start();
  Error stop();
  Error test();
  Error switch_to(uint16_t shooter);                 // an empty card becomes the same type as the one before
  Error new_card(const std::string& card_id, int64_t now_ms, bool history_full, std::optional<Card>& finished);
  Error change_card(const std::string& card_id);     // another type: the shots stay, measuring goes on
  Error change_weapon(uint16_t weapon);              // of the open card
  Error set_magazine(int size);

  // Empty cards for everyone; the first one listed starts. finished: the open cards with shots, with their owners.
  Error begin_session(const std::vector<Place>&, int magazine, int64_t now_ms, size_t history_room, std::vector<Shooter>& finished);

  Error weapon_add(const Weapon&);                   // its id is ignored
  Error weapon_edit(const Weapon&);
  Error weapon_remove(uint16_t id);

  Error remove(uint16_t shooter, uint16_t n, bool removed);
  Error count(uint16_t shooter, uint16_t n, bool counted);
  Error move(uint16_t from, uint16_t n, uint16_t to);

  Error shooter_add(const std::string& name);
  Error shooter_rename(uint16_t id, const std::string& name);
  Error shooter_away(uint16_t id, bool away);
  Error shooter_remove(uint16_t id, bool history_full, std::optional<Card>& finished);

  void restored() { begin(Mode::Ready); }     // after loading: ready, and a new turn

private:
  uint8_t tag_ = 1;
  size_t  turn_from_ = 0;       // shots already on the card when this turn began

  void begin(Mode m);
  void put(Card& card, const Verdict& v, int64_t at_ms);
  void stop_if_done();                               // the magazine is empty or the card is full
  uint16_t next_shooter() const;
};
