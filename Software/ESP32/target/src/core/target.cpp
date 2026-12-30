#include "target.h"
#include "card_file.h"
#include "fet_protocol.h"
#include "json_codec.h"
#include "../third_party/ArduinoJson.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

static const size_t  MOST_OWN_CARDS = 20;
static const int64_t TEST_MS = 5 * 60 * 1000;
static const int64_t WAIT_MS = 3000;         // so long the other target may take to say that it placed a sound: it saves first
static const int64_t YEAR_2026 = 1767225600000;
static const char    CORNERS[] = "NESW";

static std::string print(const JsonDocument& d)
{
  std::string out;
  serializeJson(d, out);
  return out;
}

static std::string letters(uint8_t mask)
{
  std::string out;
  for (int i = 0; i != 4; i++)
  {
    if ( mask >> i & 1 )
    {
      out += CORNERS[i];
    }
  }
  return out;
}

Target::Target(Store& store, std::vector<CardFile> cards, uint32_t first_rev)
  : link(first_rev), store_(store), cards_(std::move(cards)), own_rev_(first_rev), cards_rev_(first_rev)
{
}

void Target::load()
{
  std::string text;
  if ( store_.load_text("settings.json", text) )
  {
    settings.parse(text);
  }
  if ( store_.load_text("margins.json", text) )
  {
    margins_ = text;
  }
  JsonDocument own;
  if ( store_.load_text("own_cards.json", text) && !deserializeJson(own, text) )
  {
    next_card_ = own["next"] | 1;
    for (JsonObject c : own["cards"].as<JsonArray>())
    {
      std::string id = c["id"] | "", card;
      serializeJson(c, card);
      card = clean_card(card, id);
      if ( !card.empty() && !card_file(id) )
      {
        cards_.push_back({id, card, true});
      }
    }
  }
  bool loaded = store_.load_session(session);
  JsonDocument old;                            // once the calibre was a setting: now it is the first weapon
  bool calibre = store_.load_text("settings.json", text) && !deserializeJson(old, text) && old["CALIBRE"].is<double>();
  if ( session.weapons.empty() || (!loaded && calibre) )
  {
    session.weapons = {Weapon()};
    session.weapons[0].calibre = calibre ? std::round(old["CALIBRE"].as<double>() * 1000) / 1000 : 4.5;
    for (Shooter& p : session.shooters)
    {
      p.weapon = session.weapons[0].id;
    }
    save_session();                           // before the settings are written again, without it
  }
  link.shots = settings.turn_shots;
  link.set_together(settings.together);
  if ( !settings.link_to.empty() )
  {
    link.follow(settings.link_to);
  }
  obey_link();
  for (Shooter& p : session.shooters)          // times counted from an earlier start mean nothing now
  {
    p.card.started_ms = std::max<int64_t>(p.card.started_ms, 0);
    for (Shot& s : p.card.shots)
    {
      s.at_ms = std::max<int64_t>(s.at_ms, 0);
    }
  }
}

const CardFile* Target::card_file(const std::string& id) const
{
  auto c = std::find_if(cards_.begin(), cards_.end(), [&](const CardFile& f) { return f.id == id; });
  return c == cards_.end() ? nullptr : &*c;
}

int64_t Target::now_ms(int64_t uptime_ms) const
{
  return clock_ ? clock_ + uptime_ms : -std::max<int64_t>(uptime_ms, 1);
}

void Target::set_time(int64_t epoch_ms, int64_t uptime_ms)
{
  if ( clock_ )
  {
    return;
  }
  clock_ = epoch_ms - uptime_ms;
  bool changed = false;
  auto fix = [&](int64_t& t) {
    if ( t < 0 )
    {
      t = clock_ - t;
      changed = true;
    }
  };
  for (Shooter& p : session.shooters)
  {
    fix(p.card.started_ms);
    for (Shot& s : p.card.shots)
    {
      fix(s.at_ms);
    }
  }
  if ( changed )
  {
    own_rev_++;
    save_session();
  }
}

bool Target::save_session()
{
  bool ok = store_.save_session(session);
  if ( ok == storage_failed_ )
  {
    storage_failed_ = !ok;
    own_rev_++;
  }
  return ok;
}

bool Target::save_settings()
{
  own_rev_++;
  bool ok = store_.save_text("settings.json", settings.json(true));
  storage_failed_ = !ok;
  return ok;
}

void Target::settings_changed(const Settings& before)
{
  bool link_change = (before.link_to != settings.link_to) || (before.link_pwd != settings.link_pwd);
  network_changed_ = network_changed_ || link_change || (before.name_text != settings.name_text) || (before.wifi_pwd != settings.wifi_pwd);
  if ( link_change )
  {
    link.follow(settings.link_to);
    obey_link();
  }
  if ( !link.follows() )
  {
    link.shots = settings.turn_shots;
    link.set_together(settings.together);
    obey_link();
  }
}

std::string Target::own_cards() const
{
  std::string out = "[";
  for (const CardFile& c : cards_)
  {
    if ( c.own )
    {
      out += (out.size() > 1) ? "," : "";
      out += c.json;
    }
  }
  return out + "]";
}

std::vector<uint32_t> Target::photos_in_use() const
{
  std::vector<uint32_t> ids;
  for (const CardFile& c : cards_)
  {
    JsonDocument d;
    if ( c.own && !deserializeJson(d, c.json) && d["photo"].is<uint32_t>() )
    {
      ids.push_back(d["photo"]);
    }
  }
  return ids;
}

std::string Target::add_photo(const std::string& jpeg)
{
  if ( (jpeg.size() > 100000) || (jpeg.compare(0, 3, "\xff\xd8\xff") != 0) )
  {
    return R"({"ok":false,"error":"bad_photo"})";
  }
  // Phones remember photos by number, and two targets can have the same address: so each target starts somewhere else.
  uint32_t id = store_.add_photo(jpeg, cards_rev_ % 1000000000, photos_in_use());
  return id ? "{\"ok\":true,\"id\":" + std::to_string(id) + "}" : R"({"ok":false,"error":"storage"})";
}

std::string Target::photo(uint32_t id)
{
  std::string s;
  store_.photo_get(id, s);
  return s;
}

// card_add, card_edit or card_remove. Returns what went wrong; then nothing has changed.
const char* Target::change_own_cards(const std::string& what, const std::string& id, const std::string& card)
{
  auto at = std::find_if(cards_.begin(), cards_.end(), [&](const CardFile& c) { return c.own && (c.id == id); });
  if ( (what != "card_add") && (at == cards_.end()) )
  {
    return "unknown_card";
  }
  std::vector<CardFile> before = cards_;
  uint32_t              next = next_card_;
  if ( what == "card_remove" )
  {
    if ( std::any_of(session.shooters.begin(), session.shooters.end(), [&](const Shooter& s) { return (s.card.card_id == id) && !s.card.shots.empty(); }) )
    {
      return "card_in_use";
    }
    cards_.erase(at);
  }
  else
  {
    if ( (what == "card_add") && ((size_t)std::count_if(cards_.begin(), cards_.end(), [](const CardFile& c) { return c.own; }) >= MOST_OWN_CARDS) )
    {
      return "too_many_cards";
    }
    std::string name = (what == "card_add") ? "own-" + std::to_string(next_card_) : id, clean = clean_card(card, name);
    if ( clean.empty() )
    {
      return "bad_card";
    }
    if ( what == "card_add" )
    {
      cards_.push_back({name, clean, true});
      next_card_++;
    }
    else
    {
      at->json = clean;
    }
  }
  if ( !store_.save_text("own_cards.json", "{\"next\":" + std::to_string(next_card_) + ",\"cards\":" + own_cards() + "}") )
  {
    cards_ = before;
    next_card_ = next;
    return "storage";
  }
  cards_rev_++;
  own_rev_++;
  if ( what != "card_add" )                   // measured on the card as it was
  {
    JsonDocument all;
    deserializeJson(all, margins_);
    all.remove(id);
    margins_ = print(all);
    if ( all.isNull() )
    {
      margins_ = "{}";
    }
    if ( !store_.save_text("margins.json", margins_) )
    {
      return "storage";
    }
  }
  if ( what == "card_remove" )
  {
    for (Shooter& s : session.shooters)
    {
      if ( s.card.card_id == id )
      {
        s.card.card_id = cards_[0].id;
      }
    }
    return save_session() ? nullptr : "storage";
  }
  return nullptr;
}

// Finished cards must all be in the history before they disappear from the page; otherwise everything stays as it was.
const char* Target::finish(Session& before, const std::vector<Shooter>& finished, int64_t now)
{
  size_t done = 0;
  for (Shooter p : finished)
  {
    p.card.started_ms = std::max<int64_t>(p.card.started_ms, 0);
    for (Shot& s : p.card.shots)
    {
      s.at_ms = std::max<int64_t>(s.at_ms, 0);
    }
    JsonDocument margins;
    deserializeJson(margins, margins_);
    std::string edges;
    serializeJson(margins[p.card.card_id], edges);
    const CardFile* file = card_file(p.card.card_id);
    const Weapon* weapon = before.find_weapon(p.weapon);
    if ( !store_.add_history(history_json(p, file ? file->json : "null", edges, weapon ? *weapon : Weapon(), settings.x_offset, settings.y_offset,
                                          std::max<int64_t>(now, 0))) )
    {
      for (uint32_t id : store_.history(0, done))
      {
        store_.history_delete(id);
      }
      uint32_t rev = session.rev;
      session = before;
      session.rev = rev + 1;
      return "storage";
    }
    done++;
  }
  return save_session() ? nullptr : "storage";
}

std::string Target::act(const std::string& request, int64_t uptime_ms)
{
  JsonDocument d;
  const char*  error = nullptr;
  Error        e = Error::None;
  const int64_t now = now_ms(uptime_ms);

  bool parsed = !deserializeJson(d, request) && d.is<JsonObject>() && d["do"].is<const char*>();
  std::string what = parsed ? d["do"].as<std::string>() : "";

  if ( (what == "new_card") || (what == "session") || (what == "shooter_remove") )         // the card it belongs to is about to go
  {
    for (const Recent& r : recent_)
    {
      if ( (r.n == 0) && !link.sounds.theirs(r.uptime) )
      {
        add_waiting(r);
      }
    }
    recent_.clear();
  }

  auto id = [&](const char* key) -> uint16_t { return d[key].is<uint16_t>() ? d[key].as<uint16_t>() : 0; };     // 0 is never used
  auto name = [&] { return d["name"].is<const char*>() ? d["name"].as<std::string>() : std::string(); };
  bool on = d["on"] | false, has_on = d["on"].is<bool>();
  auto weapon = [&](Weapon& w) {
    w.id = id("weapon");
    w.name = name();
    w.calibre = d["calibre"].is<double>() ? std::round(d["calibre"].as<double>() * 1000) / 1000 : 0;       // 0 is refused
    return weapon_type(d["type"], w.type);
  };

  if ( what == "start" )                          e = session.start();
  else if ( what == "stop" )                      e = session.stop();
  else if ( what == "test" )
  {
    test_watch_ = MicWatch();
    test_sounds_ = 0;
    test_since_ = uptime_ms;
    e = session.test();
  }
  else if ( what == "switch" )                    e = session.switch_to(id("shooter"));
  else if ( what == "magazine" )                  e = session.set_magazine(d["size"] | -1);
  else if ( (what == "remove") && has_on )        e = session.remove(id("shooter"), id("n"), on);
  else if ( (what == "count") && has_on )         e = session.count(id("shooter"), id("n"), on);
  else if ( what == "move" )                      e = session.move(id("from"), id("n"), id("to"));
  else if ( what == "shooter_add" )               e = session.shooter_add(name());
  else if ( what == "shooter_rename" )            e = session.shooter_rename(id("shooter"), name());
  else if ( (what == "shooter_away") && has_on )  e = session.shooter_away(id("shooter"), on);
  else if ( ((what == "new_card") || (what == "change_card")) && !card_file(d["card"] | "") )
  {
    error = "unknown_card";
  }
  else if ( ((what == "new_card") || (what == "change_card") || (what == "change_weapon")) && !d["shooter"].isNull() && (id("shooter") != session.active) )
  {
    error = "other_shooter";                  // switched on another phone in the meantime
  }
  else if ( what == "change_card" )               e = session.change_card(d["card"] | "");
  else if ( what == "change_weapon" )             e = session.change_weapon(id("weapon"));
  else if ( what == "weapon_remove" )             e = session.weapon_remove(id("weapon"));
  else if ( (what == "weapon_add") || (what == "weapon_edit") )
  {
    Weapon w;
    e = !weapon(w) ? Error::BadValue : (what == "weapon_add") ? session.weapon_add(w) : session.weapon_edit(w);
  }
  else if ( (what == "card_add") || (what == "card_edit") || (what == "card_remove") )
  {
    std::string card;
    serializeJson(d["card"], card);
    error = change_own_cards(what, d["id"] | "", card);
  }
  else if ( what == "photo_remove" )
  {
    uint32_t              id = d["id"] | 0u;
    std::vector<uint32_t> used = photos_in_use();
    if ( std::find(used.begin(), used.end(), id) != used.end() )
    {
      error = "card_in_use";
    }
    else if ( !store_.photo_delete(id) )
    {
      error = "unknown_photo";
    }
  }
  else if ( what == "session" )
  {
    std::vector<Place> places;
    for (JsonObject o : d["shooters"].as<JsonArray>())
    {
      places.push_back({o["id"] | (uint16_t)0, o["weapon"] | (uint16_t)0, o["card"] | ""});
      error = card_file(places.back().card_id) ? error : "unknown_card";
    }
    Settings             fresh = settings;
    std::string          temperature;
    std::vector<Shooter> finished;
    Session              before = session;
    serializeJson(d["temperature"], temperature);
    if ( !fresh.set("TEMPERATURE", temperature) )
    {
      e = Error::BadValue;
    }
    else if ( !error && ((e = session.begin_session(places, d["magazine"] | -1, now, store_.history_room(), finished)) == Error::None) )
    {
      error = finish(before, finished, now);
      if ( !error )
      {
        settings = fresh;
        error = save_settings() ? nullptr : "storage";
      }
    }
  }
  else if ( (what == "new_card") || (what == "shooter_remove") )
  {
    Session             before = session;
    std::optional<Card> finished;
    std::string         card = d["card"] | "";
    uint16_t            who = (what == "new_card") ? session.active : id("shooter");
    e = (what == "new_card") ? session.new_card(card, now, store_.history_full(), finished)
                             : session.shooter_remove(who, store_.history_full(), finished);
    if ( e == Error::None )
    {
      std::vector<Shooter> cards;
      if ( finished )
      {
        cards = {*before.find(who)};
      }
      error = finish(before, cards, now);
    }
  }
  else if ( what == "set" )
  {
    Settings fresh = settings;
    bool     good = d.size() > 1;
    for (JsonPair p : d.as<JsonObject>())
    {
      std::string value;
      serializeJson(p.value(), value);
      good = good && ((p.key() == "do") || fresh.set(p.key().c_str(), value));
    }
    if ( good && (fresh.link_to == fresh.name_text) )
    {
      error = "same_name";                    // the two could not be told apart
    }
    else if ( good && !fresh.lines_fit() && !fresh.same_lines(settings) )
    {
      error = "bad_line";
    }
    else if ( good )
    {
      Settings before = settings;
      settings = fresh;
      settings_changed(before);
      error = save_settings() ? nullptr : "storage";
    }
    else
    {
      error = "bad_value";
    }
  }
  else if ( what == "margins" )
  {
    std::string  card = d["card"] | "";
    JsonDocument all;
    deserializeJson(all, margins_);
    const CardFile* file = card_file(card);
    bool good = (file != nullptr) && (d.size() > 2);
    if ( file && all[card].isNull() )         // as printed according to the card file
    {
      JsonDocument c;
      deserializeJson(c, file->json);
      double w = c["width"] | 0.0, h = c["height"] | 0.0, x = c["targets"][0]["x"] | 0.0, y = c["targets"][0]["y"] | 0.0;
      all[card]["left"] = w / 2 + x, all[card]["right"] = w / 2 - x, all[card]["top"] = h / 2 - y, all[card]["bottom"] = h / 2 + y;
    }
    for (const char* side : {"left", "right", "top", "bottom"})
    {
      double v = d[side].isNull() ? (all[card][side] | -1.0) : (d[side] | -1.0);      // the other sides stay as they are
      good = good && (v > 0) && (v <= 500);
      all[card][side] = std::round(v * 100) / 100;
    }
    if ( good )
    {
      margins_ = print(all);
      own_rev_++;
      error = store_.save_text("margins.json", margins_) ? nullptr : "storage";
    }
    else
    {
      error = "bad_value";
    }
  }
  else if ( (what == "turn") && d["mine"].is<bool>() )
  {
    error = link.give(d["mine"]) ? nullptr : "not_linked";
    obey_link();
  }
  else if ( what == "unlink" )
  {
    error = link.forget() ? nullptr : "still_linked";
  }
  else if ( what == "history_delete" )
  {
    error = store_.history_delete(d["id"] | 0u) ? nullptr : "unknown_card";
    own_rev_ += !error;
  }
  else if ( what == "time" )
  {
    int64_t t = d["epoch_ms"] | (int64_t)0;
    if ( t < YEAR_2026 )
    {
      error = "bad_value";
    }
    else
    {
      set_time(t, uptime_ms);
    }
  }
  else
  {
    error = parsed ? "unknown_action" : "bad_request";
  }

  if ( !error && (e != Error::None) )
  {
    error = text(e);
  }
  const char* const saved_already[] = {"new_card", "shooter_remove", "session", "card_add", "card_edit", "card_remove", "photo_remove", "set", "margins", "history_delete", "time", "start", "stop", "test", "turn", "unlink"};
  if ( !error && std::none_of(std::begin(saved_already), std::end(saved_already), [&](const char* s) { return what == s; }) )
  {
    error = save_session() ? nullptr : "storage";
  }

  JsonDocument answer;
  answer["ok"] = !error;
  if ( error )
  {
    answer["error"] = error;
  }
  else
  {
    answer["rev"] = rev();
  }
  return print(answer);
}

bool Target::sound(const Verdict& v, uint8_t tag, int64_t uptime_ms, const Change* raw, size_t n)
{
  if ( (tag != session.tag()) || (session.mode == Mode::Stopped) )
  {
    return false;
  }
  if ( session.mode == Mode::Testing )
  {
    test_watch_.add(v);
    test_sounds_++;
    return false;
  }
  if ( session.waiting || !link.open_at(uptime_ms) )
  {
    return false;
  }
  uint16_t who = session.active;
  bool     placed = (v.outcome != Outcome::None) && (v.outcome != Outcome::Ignored);
  if ( link.compares() && (v.outcome == Outcome::None) )
  {
    recent_.push_back({v, uptime_ms, who, 0, tag, std::vector<Change>(raw, raw + n)});
    return false;
  }
  watch_.add(v);
  sounds_++;
  int64_t  at = now_ms(uptime_ms);
  if ( !session.add(v, tag, at) )
  {
    return false;
  }
  Card& card = session.find(who)->card;
  if ( card.started_ms == 0 )
  {
    card.started_ms = at;
  }
  if ( placed )
  {
    link.sounds.mine(uptime_ms);
  }
  if ( placed && link.compares() )
  {
    recent_.push_back({v, uptime_ms, who, card.shots.back().n, tag, {}});
  }
  link.shot(placed, uptime_ms);
  obey_link();
  last_ = v;
  last_n_ = card.shots.back().n;
  save_session();
  return true;
}

bool Target::add_waiting(const Recent& r)
{
  watch_.add(r.v);
  sounds_++;
  int64_t at = now_ms(r.uptime);
  if ( !session.add_late(r.v, r.shooter, r.tag, at) )
  {
    return false;                             // the card is full
  }
  Card& card = session.find(r.shooter)->card;
  card.started_ms = card.started_ms ? card.started_ms : at;
  last_ = r.v;
  last_n_ = card.shots.back().n;
  save_session();
  return true;
}

// What waits is a shot after WAIT_MS; what was placed is in doubt as soon as the other says it placed one too.
bool Target::due(int64_t uptime_ms) const
{
  return std::any_of(recent_.begin(), recent_.end(), [&](const Recent& r) { return r.n ? link.sounds.theirs(r.uptime) : (uptime_ms - r.uptime >= WAIT_MS); });
}

bool Target::settle(int64_t uptime_ms, std::string& recording)
{
  for (size_t i = 0; i != recent_.size(); i++)
  {
    if ( recent_[i].n ? !link.sounds.theirs(recent_[i].uptime) : (uptime_ms - recent_[i].uptime < WAIT_MS) )
    {
      continue;
    }
    Recent r = std::move(recent_[i]);
    recent_.erase(recent_.begin() + i);
    if ( r.n )
    {
      link.doubt();
      if ( session.doubt(r.shooter, r.n) )
      {
        save_session();
      }
      return false;
    }
    if ( !add_waiting(r) )
    {
      return false;
    }
    recording = recording_json(r.raw.data(), r.raw.size(), settings.mic_order, now_ms(r.uptime));
    return true;
  }
  return false;
}

std::string Target::linked(const std::string& report, int64_t uptime_ms)
{
  std::string answer = link.report(report, settings.name_text, uptime_ms);
  obey_link();
  return answer;
}

void Target::link_answer(const std::string& answer, const std::string& leader, int64_t sent_ms, int64_t uptime_ms)
{
  link.answer(answer, leader, sent_ms, uptime_ms);
  obey_link();
}

void Target::tick(int64_t uptime_ms, uint8_t stuck_pins, bool quiet)
{
  link.tick(uptime_ms, quiet);
  obey_link();
  recent_.erase(std::remove_if(recent_.begin(), recent_.end(), [&](const Recent& r) {      // theirs, or placed and undisputed. Nothing to save
    return r.n ? (uptime_ms - r.uptime > WAIT_MS) : link.sounds.theirs(r.uptime);
  }), recent_.end());
  if ( (session.mode == Mode::Testing) && (uptime_ms - test_since_ >= TEST_MS) )
  {
    session.stop();
  }
  uint8_t stuck = remap(stuck_pins, settings.mic_order.c_str()), silent = watch_.silent();
  if ( (stuck != stuck_) || (silent != silent_) )
  {
    stuck_ = stuck;
    silent_ = silent;
    own_rev_++;
  }
}

std::string Target::fet(const std::string& message)
{
  Settings before = settings;
  Reply r = fet_handle(message, settings);
  if ( r.changed )
  {
    settings_changed(before);
    save_settings();
  }
  return r.text;
}

std::string Target::last_shot_message(double seconds) const
{
  return fet_shot(last_n_, seconds, last_, settings);
}

bool Target::take_network_change()
{
  bool changed = network_changed_;
  network_changed_ = false;
  return changed;
}

std::string Target::state() const
{
  JsonDocument d;
  d["rev"] = rev();
  d["mode"] = text(session.mode);
  uint8_t mask = stuck_ ? stuck_ : silent_;
  if ( storage_failed_ || (mask && (session.mode != Mode::Testing)) )
  {
    d["fault"]["code"] = storage_failed_ ? "storage" : (stuck_ ? "stuck" : "silent");
    d["fault"]["mic"] = storage_failed_ ? "" : letters(mask);
  }
  else
  {
    d["fault"] = nullptr;
  }
  d["active"] = session.active;
  d["proposed"] = session.proposed;
  d["magazine"] = session.magazine;
  d["settings"] = serialized(settings.json(false));
  d["card_full"] = std::any_of(session.shooters.begin(), session.shooters.end(), [&](const Shooter& s) { return (s.id == session.active) && s.card.full(); });
  d["open"] = settings.wifi_pwd.empty();
  d["cards"] = cards_rev_;
  d["clock"] = clock_ != 0;                                            // false: the page should send the time
  d["history_full"] = store_.history_full();
  d["version"] = FIRMWARE_VERSION;
  std::string out = print(d);                  // the long parts by hand: ArduinoJson drops a string above 64 KB without a word
  out.pop_back();
  return out + ",\"link\":" + link.json() + ",\"margins\":" + margins_ + ",\"weapons\":" + weapons_json(session) + ",\"shooters\":" + shooters_json(session) + "}";
}

std::string Target::history(uint32_t before, size_t limit)
{
  std::string out = "[", card;
  size_t      found = 0;
  while ( found < limit )                      // fewer than asked means: there are no more. A damaged one is passed over
  {
    std::vector<uint32_t> ids = store_.history(before, limit - found);
    if ( ids.empty() )
    {
      break;
    }
    before = ids.back();
    for (uint32_t id : ids)
    {
      if ( store_.history_get(id, card) && (card.size() > 2) )
      {
        out += found++ ? "," : "";
        out += "{\"id\":" + std::to_string(id) + "," + card.substr(1);
      }
    }
  }
  return out + "]";
}

std::string Target::recording(uint32_t id)
{
  std::string s;
  store_.recording_get(id, s);
  return s;
}

std::string Target::mics(uint8_t active_corners, uint32_t restarts, const std::string& last_reset) const
{
  bool            testing = session.mode == Mode::Testing;
  const MicWatch& w = testing ? test_watch_ : watch_;
  JsonDocument    d;
  d["sounds"] = testing ? test_sounds_ : sounds_;
  for (int i = 0; i != 4; i++)
  {
    JsonObject o = d["mics"].add<JsonObject>();
    o["corner"] = std::string(1, CORNERS[i]);
    o["active"] = (bool)(active_corners >> i & 1);
    o["pulses"] = w.mic[i].last_pulses;
    o["alone"] = w.mic[i].alone;
    o["missing"] = w.mic[i].missing;
  }
  d["restarts"] = restarts;
  d["last_reset"] = last_reset;
  return print(d);
}

std::string recording_json(const Change* changes, size_t n, const std::string& mapping, int64_t at_ms)
{
  char part[64] = "";
  if ( at_ms > 0 )
  {
    time_t seconds = (time_t)(at_ms / 1000);
    strftime(part, sizeof(part), "%Y-%m-%dT%H:%M:%SZ", gmtime(&seconds));
  }
  std::string out = std::string("{\"time\":\"") + part + "\",\"kind\":\"shot\",\"before\":0,\"mapping\":\"" + mapping + "\",\"changes\":[";
  out.reserve(out.size() + n * 14 + 4);
  for (size_t i = 0; i != n; i++)
  {
    snprintf(part, sizeof(part), "%s[%.2f,%d]", i ? "," : "", (double)changes[i].t_us, changes[i].state);
    out += part;
  }
  return out + "]}";
}
