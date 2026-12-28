#include "json_codec.h"
#include "../third_party/ArduinoJson.h"
#include <cmath>
#include <cstring>

static const char* const OUTCOMES[] = {"ignored", "hit", "corrected", "uncertain", "none"};
static const char* const REASONS[] = {"ok", "missing_mic", "too_sensitive", "outside", "disagree"};
static const char* const MODES[] = {"ready", "stopped", "testing"};
static const char* const ERRORS[] = {"none", "unknown_shooter", "unknown_shot", "history_full", "bad_value", "card_full"};

const char* text(Outcome o) { return OUTCOMES[(int)o]; }
const char* text(Reason r)  { return REASONS[(int)r]; }
const char* text(Mode m)    { return MODES[(int)m]; }
const char* text(Error e)   { return ERRORS[(int)e]; }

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
    JsonObject c = o["card"].to<JsonObject>();
    c["id"] = p.card.card_id;
    c["started"] = p.card.started_ms;
    put_shots(c["shots"].to<JsonArray>(), p.card);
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
  d["next_id"] = s.next_id;
  put_shooters(d["shooters"].to<JsonArray>(), s);
  return print(d);
}

std::string shooters_json(const Session& s)
{
  JsonDocument d;
  put_shooters(d.to<JsonArray>(), s);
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
  s.next_id = d["next_id"] | 0;
  for (JsonObject o : d["shooters"].as<JsonArray>())
  {
    Shooter p{o["id"] | (uint16_t)0, o["name"] | "", o["away"] | false, {}};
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

std::string history_json(const Shooter& p, const std::string& card_file, const std::string& margins, double calibre, double dx, double dy,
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
  d["calibre"] = calibre;
  d["dx"] = dx;
  d["dy"] = dy;
  d["started"] = p.card.started_ms;
  d["ended"] = ended_ms;
  put_shots(d["shots"].to<JsonArray>(), p.card);
  return print(d);
}
