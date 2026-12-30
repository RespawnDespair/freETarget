#include "link.h"
#include "../third_party/ArduinoJson.h"
#include <cctype>
#include <cstring>

static std::string print(const JsonDocument& d)
{
  std::string out;
  serializeJson(d, out);
  return out;
}

static bool only(const std::string& s, size_t most, const char* extra, bool letters)
{
  for (unsigned char c : s)
  {
    if ( !isdigit(c) && !(letters && isalpha(c)) && !strchr(extra, c) )
    {
      return false;
    }
  }
  return !s.empty() && (s.size() <= most);
}

void Link::begin(uint32_t turn, bool mine)
{
  turn_ = turn ? turn : 1;
  mine_ = mine;
  fired_ = 0;
  done_shooting_ = false;
  green_until_ = 0;
  rev++;
}

bool Link::wants(int64_t now) const
{
  bool turn = together_ || (mine_ && !done_shooting_);
  return (role_ == Role::Alone) || (turn && ((role_ == Role::Leader) ? (together_ || !loose_) : (!leaving_ && (now < lease_until_))));
}

void Link::close_if_needed(int64_t now)
{
  if ( open_ && !wants(now) )
  {
    open_ = false;
    rev++;
  }
}

void Link::follow(const std::string& leader)
{
  if ( leader.empty() && (role_ != Role::Second) )
  {
    return;
  }
  leaving_ = leader.empty();
  role_ = Role::Second;
  name_ = leaving_ ? name_ : leader;
  open_ = connected_ = together_ = false;
  lease_until_ = 0;
  sounds.forget();
  begin(turn_, false);
}

static void put(JsonDocument& d, const Sounds& sounds)
{
  JsonArray list = d["sounds"].to<JsonArray>();
  for (int64_t t : sounds.tell())
  {
    list.add(t);
  }
}

static void take(const JsonDocument& d, Sounds& sounds)
{
  std::vector<int64_t> times;
  for (JsonVariantConst t : d["sounds"].as<JsonArrayConst>())
  {
    if ( t.is<int64_t>() && (times.size() != Sounds::LAST) )
    {
      times.push_back(t.as<int64_t>());
    }
  }
  sounds.told(times);
}

std::string Link::ask(const std::string& name, const std::string& address) const
{
  JsonDocument d;
  d["name"] = name;
  d["address"] = address;
  d["turn"] = turn_;
  d["finished"] = finished_;
  d["open"] = open_;
  put(d, sounds);
  if ( leaving_ )
  {
    d["leaving"] = true;
  }
  return print(d);
}

void Link::answer(const std::string& json, const std::string& leader_address, int64_t sent, int64_t now)
{
  JsonDocument d;
  if ( (role_ != Role::Second) || leaving_ || deserializeJson(d, json) || (d["ok"] != true) || !d["turn"].is<uint32_t>() || !d["yours"].is<bool>() )
  {
    return;
  }
  uint32_t turn = d["turn"];
  bool     mine = d["yours"].as<bool>() && (turn != finished_);
  bool     both = d["together"] | false;
  if ( (turn != turn_) || (mine != mine_) || (both != together_) )
  {
    together_ = both;
    begin(turn, mine);
  }
  if ( d["now"].is<int64_t>() )
  {
    sounds.clock(sent, now, d["now"].as<int64_t>());
    take(d, sounds);
  }
  int  per_turn = d["shots"] | 1;
  bool there = now < sent + LEASE_MS;
  if ( (per_turn != shots) || (there != connected_) )
  {
    shots = per_turn;
    connected_ = there;
    rev++;
  }
  address_ = leader_address;
  lease_until_ = sent + LEASE_MS;
  close_if_needed(now);
}

bool Link::allows(const std::string& origin) const
{
  return (role_ == Role::Second) && ((!address_.empty() && (origin == "http://" + address_)) || (origin == "http://target.local"));
}

std::string Link::report(const std::string& json, const std::string& my_name, int64_t now)
{
  JsonDocument d, out;
  std::string  name, address;
  const char*  error = nullptr;
  if ( deserializeJson(d, json) || !d["turn"].is<uint32_t>() || !d["finished"].is<uint32_t>() || !d["open"].is<bool>() )
  {
    error = "bad_request";
  }
  else
  {
    name = d["name"] | "";
    address = d["address"] | "";
    error = (!only(name, 20, "-_", true) || !only(address, 21, ".:", false)) ? "bad_request"
          : (role_ == Role::Second)                                         ? "not_leading"
          : (connected_ && (address != address_))                              ? "taken"
                                                                            : nullptr;
  }
  if ( !error && d["leaving"].is<bool>() )
  {
    if ( role_ == Role::Leader )              // it no longer listens and will not come back by itself
    {
      role_ = Role::Alone;
      connected_ = loose_ = false;
      begin(turn_ + 1, true);
    }
    return R"({"ok":true,"turn":0,"yours":false})";
  }
  out["ok"] = !error;
  if ( error )
  {
    out["error"] = error;
    return print(out);
  }

  if ( role_ == Role::Alone )
  {
    role_ = Role::Leader;
    begin(turn_ + 1, true);
    given_ = 0;
    loose_ = false;
    sounds.forget();
    sounds.leads();
  }
  if ( !connected_ || (name != name_) || (address != address_) )
  {
    connected_ = true;
    name_ = name;
    address_ = address;
    rev++;
  }
  heard_ms_ = now;
  take(d, sounds);

  uint32_t seen = d["turn"], finished = d["finished"];
  if ( d["open"].as<bool>() )
  {
    loose_ = true;
  }
  else if ( (seen == turn_) || (given_ && (finished == given_)) )
  {
    loose_ = false;                           // it knows, or it was finished anyway
  }
  if ( !mine_ && (finished == turn_) )
  {
    begin(turn_ + 1, true);
  }
  if ( !mine_ )
  {
    given_ = turn_;
  }
  if ( !mine_ || together_ )
  {
    loose_ = true;                            // from the moment this answer leaves
  }
  close_if_needed(now);
  out["turn"] = turn_;
  out["yours"] = !mine_;
  out["shots"] = shots;
  out["together"] = together_;
  out["now"] = now;
  put(out, sounds);
  out["name"] = my_name;
  return print(out);
}

bool Link::give(bool mine)
{
  if ( (role_ != Role::Leader) || together_ || (!mine && !connected_) )
  {
    return false;
  }
  if ( (mine != mine_) || done_shooting_ )
  {
    begin(turn_ + 1, mine);
    open_ = open_ && mine;
  }
  return true;
}

bool Link::forget()
{
  if ( (role_ != Role::Leader) || connected_ )
  {
    return false;
  }
  role_ = Role::Alone;
  loose_ = false;
  begin(turn_ + 1, true);
  return true;
}

void Link::set_together(bool on)
{
  if ( on == together_ )
  {
    return;
  }
  together_ = on;
  if ( role_ == Role::Leader )
  {
    begin(turn_ + 1, true);
    given_ = 0;                               // only a second that knows this new turn has heard of the change
    open_ = open_ && (on || !loose_);
  }
  rev++;
}

void Link::shot(bool placed, int64_t now)
{
  if ( together_ && (role_ != Role::Alone) )
  {
    green_until_ = placed ? now + SEEN_MS : green_until_;
    rev++;
    return;
  }
  if ( (role_ == Role::Alone) || (++fired_ < shots) )
  {
    return;
  }
  done_shooting_ = true;
  placed_ = placed;
  shot_ms_ = now;
  close_if_needed(now);
}

void Link::doubt()
{
  green_until_ = 0;
  rev++;
}

void Link::tick(int64_t now, bool quiet)
{
  bool there = (role_ == Role::Leader) ? (connected_ && (now - heard_ms_ < LOST_MS)) : (role_ == Role::Second) && (now < lease_until_);
  if ( there != connected_ )
  {
    connected_ = there;
    rev++;
  }
  if ( (role_ == Role::Leader) && !connected_ )
  {
    loose_ = false;                           // its last permission is long over
  }
  if ( done_shooting_ && quiet && (now - shot_ms_ >= SEEN_MS) )
  {
    if ( role_ == Role::Second )
    {
      finished_ = turn_;
      begin(turn_, false);
    }
    else
    {
      begin(turn_ + 1, !connected_);          // nobody there: shoot on
    }
  }
  if ( green_until_ && (now >= green_until_) )
  {
    green_until_ = 0;
    rev++;
  }
  close_if_needed(now);
  if ( !open_ && quiet && wants(now) )
  {
    open_ = true;
    rev++;
  }
}

std::string Link::json() const
{
  if ( role_ == Role::Alone )
  {
    return "null";
  }
  JsonDocument d;
  d["role"] = (role_ == Role::Leader) ? "leader" : "second";
  d["name"] = name_;
  d["address"] = address_;
  d["connected"] = connected_;
  d["mine"] = mine_;
  d["together"] = together_;
  d["phase"] = (green_until_ && open_) ? "hit" : done_shooting_ ? (placed_ ? "hit" : "heard") : open_ ? "listen" : "wait";
  d["shots"] = shots;
  return print(d);
}
