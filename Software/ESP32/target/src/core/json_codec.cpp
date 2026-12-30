#include "json_codec.h"
#include "../third_party/ArduinoJson.h"
#include <cmath>
#include <cstring>

static const char* const OUTCOMES[] = {"ignored", "hit", "corrected", "uncertain", "none"};
static const char* const REASONS[] = {"ok", "missing_mic", "too_sensitive", "outside", "disagree", "both"};
static const char* const MODES[] = {"ready", "stopped", "testing"};
static const char* const ERRORS[] = {"none", "unknown_shooter", "unknown_shot", "history_full", "bad_value", "card_full", "unknown_weapon", "weapon_in_use"};
static const char* const TYPES[] = {"break_barrel", "pcp", "co2", "pump", "other"};

const char* text(Outcome o) { return OUTCOMES[(int)o]; }
const char* text(Reason r)  { return REASONS[(int)r]; }
const char* text(Mode m)    { return MODES[(int)m]; }
const char* text(Error e)   { return ERRORS[(int)e]; }
const char* text(WeaponType t) { return TYPES[(int)t]; }

template <size_t N>
static int index_of(const char* const (&names)[N], const char* name)
{
  for (size_t i = 0; name && (i != N); i++)
  {
    if ( !strcmp(names[i], name) )
    {
      return (int)i;
    }
  }
  return -1;
}

bool weapon_type(const char* name, WeaponType& out)
{
  int i = index_of(TYPES, name);
  if ( i >= 0 )
  {
    out = (WeaponType)i;
  }
  return i >= 0;
}

static double rounded(double v) { return std::round(v * 1000) / 1000; }

static void put_shots(JsonArray out, const Card& card)
{
  for (const Shot& s : card.shots)
  {
    JsonObject o = out.add<JsonObject>();
    o["n"] = s.n;
    o["outcome"] = text(s.outcome);
    o["reason"] = text(s.reason);
    o["x"] = rounded(s.x);
    o["y"] = rounded(s.y);
    o["residual"] = rounded(s.residual);
    o["at"] = s.at_ms;
    o["counted"] = s.counted;
    o["removed"] = s.removed;
  }
}

static void put_shooters(JsonArray out, const Session& s)
{
  for (const Shooter& p : s.shooters)
  {
    JsonObject o = out.add<JsonObject>();
    o["id"] = p.id;
    o["name"] = p.name;
    o["away"] = p.away;
    o["weapon"] = p.weapon;
    JsonObject c = o["card"].to<JsonObject>();
    c["id"] = p.card.card_id;
    c["started"] = p.card.started_ms;
    put_shots(c["shots"].to<JsonArray>(), p.card);
  }
}

static void put_weapons(JsonArray out, const Session& s)
{
  for (const Weapon& w : s.weapons)
  {
    JsonObject o = out.add<JsonObject>();
    o["id"] = w.id;
    o["name"] = w.name;
    o["type"] = text(w.type);
    o["calibre"] = rounded(w.calibre);
  }
}

static std::string print(const JsonDocument& d)
{
  std::string out;
  if ( !d.overflowed() )                       // empty is better than a part: nothing is saved over the good file
  {
    serializeJson(d, out);
  }
  return out;
}

std::string session_json(const Session& s)
{
  JsonDocument d;
  d["active"] = s.active;
  d["magazine"] = s.magazine;
  d["mixed"] = s.mixed;
  d["next_id"] = s.next_id;
  d["next_weapon_id"] = s.next_weapon_id;
  put_weapons(d["weapons"].to<JsonArray>(), s);
  put_shooters(d["shooters"].to<JsonArray>(), s);
  return print(d);
}

std::string shooters_json(const Session& s)
{
  JsonDocument d;
  put_shooters(d.to<JsonArray>(), s);
  return print(d);
}

std::string weapons_json(const Session& s)
{
  JsonDocument d;
  put_weapons(d.to<JsonArray>(), s);
  return print(d);
}

bool session_parse(const std::string& json, Session& out)
{
  JsonDocument d;
  if ( deserializeJson(d, json) || !d["shooters"].is<JsonArray>() )
  {
    return false;
  }
  Session s;
  s.shooters.clear();
  s.active = d["active"] | 0;
  s.magazine = d["magazine"] | 0;
  s.mixed = d["mixed"] | false;
  s.next_id = d["next_id"] | 0;
  s.next_weapon_id = d["next_weapon_id"] | 2;
  s.weapons.clear();
  for (JsonObject o : d["weapons"].as<JsonArray>())
  {
    Weapon w;
    w.id = o["id"] | (uint16_t)0;
    w.name = o["name"] | "";
    weapon_type(o["type"], w.type);
    w.calibre = rounded(o["calibre"] | 4.5);
    if ( (w.id == 0) || (w.id >= s.next_weapon_id) || s.find_weapon(w.id) )
    {
      return false;
    }
    s.weapons.push_back(w);
  }
  for (JsonObject o : d["shooters"].as<JsonArray>())
  {
    Shooter p{o["id"] | (uint16_t)0, o["name"] | "", o["away"] | false, {}, o["weapon"] | (uint16_t)1};
    if ( !s.find_weapon(p.weapon) && !s.weapons.empty() )
    {
      p.weapon = s.weapons[0].id;
    }
    if ( (p.id == 0) || (p.id >= s.next_id) || s.find(p.id) )
    {
      return false;
    }
    p.card.card_id = o["card"]["id"] | "";
    p.card.started_ms = o["card"]["started"] | (int64_t)0;
    for (JsonObject q : o["card"]["shots"].as<JsonArray>())
    {
      int outcome = index_of(OUTCOMES, q["outcome"]), reason = index_of(REASONS, q["reason"]);
      if ( (outcome < 0) || (reason < 0) )
      {
        return false;
      }
      p.card.shots.push_back({q["n"] | (uint16_t)0, (Outcome)outcome, (Reason)reason, q["x"] | 0.0f, q["y"] | 0.0f, q["residual"] | 0.0f,
                              q["at"] | (int64_t)0, q["counted"] | false, q["removed"] | false});
    }
    s.shooters.push_back(p);
  }
  if ( !s.find(s.active) )
  {
    return false;
  }
  s.restored();
  out = s;
  return true;
}

std::string history_json(const Shooter& p, const std::string& card_file, const std::string& margins, const Weapon& weapon, double dx, double dy,
                         int64_t ended_ms)
{
  JsonDocument d, card, edges;
  d["shooter"] = p.name;
  if ( !deserializeJson(card, card_file) )
  {
    d["card"] = card;
  }
  if ( !deserializeJson(edges, margins) )
  {
    d["margins"] = edges;
  }
  d["calibre"] = rounded(weapon.calibre);
  d["weapon"]["name"] = weapon.name;
  d["weapon"]["type"] = text(weapon.type);
  d["dx"] = dx;
  d["dy"] = dy;
  d["started"] = p.card.started_ms;
  d["ended"] = ended_ms;
  put_shots(d["shots"].to<JsonArray>(), p.card);
  return print(d);
}
