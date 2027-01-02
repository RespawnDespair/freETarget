#include "check.h"
#include "core/target.h"
#include "ArduinoJson.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;
static const std::vector<CardFile> CARDS = {{"rings-12-140", "{\"id\":\"rings-12-140\"}"}, {"other", "{\"id\":\"other\"}"}};

struct Folder
{
  std::string path;
  Folder() { char n[] = "/tmp/target-XXXXXX"; path = mkdtemp(n); }
  ~Folder() { std::error_code none; fs::permissions(path + "/cards", fs::perms::owner_all, none); fs::remove_all(path); }
};
static JsonDocument json(const std::string& s) { JsonDocument d; if ( deserializeJson(d, s) ) d["broken"] = true; return d; }
static JsonDocument state(Target& t) { return json(t.state()); }
static std::string act(Target& t, const std::string& a, int64_t up = 1000)
{
  JsonDocument d = json(t.act(a, up));
  return d["ok"].as<bool>() ? "ok" : d["error"].as<std::string>();
}
static Verdict hit(double x = 1)
{
  Verdict v;
  v.outcome = Outcome::Hit, v.x = x, v.heard = v.first = 15;
  for (auto& p : v.pulses) p = 5;
  return v;
}
static Verdict heard(uint8_t mask) { Verdict v = hit(); v.outcome = Outcome::None, v.reason = Reason::MissingMic, v.heard = v.first = mask; return v; }
static bool shoot(Target& t, int64_t up = 2000) { return t.sound(hit(), t.session.tag(), up); }

TEST(state_after_start)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1000);
  t.load();
  JsonDocument d = state(t);
  CHECK(d["mode"] == "ready" && d["fault"].isNull() && d["active"] == 1 && d["history_full"] == false && d["open"] == true);
  CHECK(d["rev"].as<uint32_t>() == t.rev() && t.rev() > 1000);
  CHECK(d["shooters"][0]["card"]["id"] == "rings-12-140" && d["settings"]["SENSOR"] == 260);
  CHECK(!d["broken"].is<bool>());
}

TEST(a_noisy_day_does_not_break_the_page)
{
  Folder f;
  {
    Store st(f.path); Target t(st, CARDS, 1);
    for (int i = 0; i != 150; i++) shoot(t);
    CHECK(t.session.shooters[0].card.shots.size() == MOST_SHOTS && t.session.mode == Mode::Stopped);
    CHECK(state(t)["card_full"] == true && act(t, R"({"do":"start"})") == "card_full" && t.session.mode == Mode::Stopped);
    CHECK(act(t, R"({"do":"new_card","card":"other"})") == "ok" && state(t)["card_full"] == false && shoot(t));
    for (int p = 0; p != 19; p++) act(t, R"({"do":"shooter_add","name":"Somebody with a long name"})");
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  Card full = t.session.shooters[0].card;
  while ( full.shots.size() < MOST_SHOTS ) full.shots.push_back(full.shots[0]);
  for (size_t i = 0; i != full.shots.size(); i++) full.shots[i].n = (uint16_t)(i + 1);
  while ( t.session.shooters.size() < 20 ) t.session.shooters.push_back({t.session.next_id++, "Somebody", false, {}});
  for (Shooter& s : t.session.shooters) s.card = full;                 // the most there can ever be
  CHECK(act(t, R"({"do":"magazine","size":5})") == "ok");
  JsonDocument d = state(t);
  CHECK(d["shooters"].size() == 20 && d["shooters"][19]["card"]["shots"].size() == MOST_SHOTS && d["settings"]["SENSOR"] == 260);
  Target again(st, CARDS, 1);
  again.load();
  CHECK(again.session.shooters.size() == 20 && again.session.shooters[19].card.shots.size() == MOST_SHOTS && again.session.mode == Mode::Stopped);
}

TEST(one_side_of_the_print_at_a_time)
{
  Folder f; Store st(f.path);
  Target t(st, {{"wide", R"({"id":"wide","width":140,"height":100,"targets":[{"x":-2,"y":5}]})"}}, 1);
  CHECK(act(t, R"({"do":"margins","card":"wide","left":60})") == "ok");
  JsonDocument d = state(t);
  CHECK(d["margins"]["wide"]["left"] == 60 && d["margins"]["wide"]["right"] == 72 && d["margins"]["wide"]["top"] == 45 && d["margins"]["wide"]["bottom"] == 55);
  CHECK(act(t, R"({"do":"margins","card":"wide","right":61})") == "ok" && act(t, R"({"do":"margins","card":"wide","top":62})") == "ok");
  CHECK(act(t, R"({"do":"margins","card":"wide","bottom":-1})") == "bad_value" && act(t, R"({"do":"margins","card":"wide"})") == "bad_value");
  d = state(t);
  CHECK(d["margins"]["wide"]["left"] == 60 && d["margins"]["wide"]["right"] == 61 && d["margins"]["wide"]["top"] == 62 && d["margins"]["wide"]["bottom"] == 55);
}

TEST(new_shooter_gets_the_card_that_is_in_use)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  CHECK(act(t, R"({"do":"change_card","card":"other"})") == "ok" && act(t, R"({"do":"shooter_add","name":"Ben"})") == "ok");
  CHECK(t.session.shooters[1].card.card_id == "other" && t.session.shooters[1].card.shots.empty());
}

TEST(weapons)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  JsonDocument d = state(t);
  CHECK(d["weapons"].size() == 1 && d["weapons"][0]["calibre"] == 4.5 && d["shooters"][0]["weapon"] == d["weapons"][0]["id"]);
  CHECK(act(t, R"({"do":"weapon_add","name":"HW 100 \"é\"","type":"pcp","calibre":5.5})") == "ok");
  for (const char* bad : {R"({"do":"weapon_add","name":"","type":"pcp","calibre":5.5})", R"({"do":"weapon_add","name":"x","type":"cannon","calibre":5.5})",
                          R"({"do":"weapon_add","name":"x","type":"pcp","calibre":3})", R"({"do":"weapon_add","name":"x","type":"pcp","calibre":"5"})", R"({"do":"weapon_add","name":"x","type":"pcp"})"})
    CHECK(act(t, bad) == "bad_value");
  d = state(t);
  CHECK(d["weapons"].size() == 2 && d["weapons"][1]["name"] == "HW 100 \"é\"" && d["weapons"][1]["type"] == "pcp" && d["weapons"][1]["calibre"] == 5.5);
  CHECK(act(t, R"({"do":"change_weapon","weapon":9})") == "unknown_weapon" && act(t, R"({"do":"change_weapon","weapon":2,"shooter":7})") == "other_shooter");
  shoot(t);
  CHECK(act(t, R"({"do":"change_weapon","weapon":2,"shooter":1})") == "ok" && t.session.shooters[0].weapon == 2 && t.session.shooters[0].card.shots.size() == 1);
  CHECK(act(t, R"({"do":"weapon_remove","weapon":2})") == "weapon_in_use" && act(t, R"({"do":"weapon_edit","weapon":8,"name":"x","type":"co2","calibre":4.5})") == "unknown_weapon");
  CHECK(act(t, R"({"do":"new_card","card":"other"})") == "ok" && t.session.shooters[0].weapon == 2);
  CHECK(act(t, R"({"do":"weapon_edit","weapon":2,"name":"Other","type":"co2","calibre":4.5})") == "ok" && state(t)["weapons"][1]["type"] == "co2");
  d = json(t.history(0, 9));                                            // the old card keeps what it was fired with
  CHECK(d[0]["calibre"] == 5.5 && d[0]["weapon"]["name"] == "HW 100 \"é\"" && d[0]["weapon"]["type"] == "pcp");
  CHECK(act(t, R"({"do":"weapon_remove","weapon":2})") == "ok" && t.session.shooters[0].weapon == 1 && act(t, R"({"do":"weapon_remove","weapon":1})") == "bad_value");
  for (int i = 0; i != 25; i++) act(t, R"({"do":"weapon_add","name":"x","type":"other","calibre":6.35})");
  CHECK(state(t)["weapons"].size() == 20);
}

TEST(old_calibre_becomes_the_first_weapon)
{
  Folder f;
  {
    Store st(f.path);
    st.save_text("settings.json", R"({"CALIBRE":5.5,"SENSOR":300})");
    st.save_text("session.json", R"({"active":5,"magazine":5,"next_id":6,"shooters":[{"id":5,"name":"Jelle","away":false,"card":{"id":"other","started":0,"shots":[]}}]})");
    Target t(st, CARDS, 1);
    t.load();
    CHECK(t.session.weapons.size() == 1 && t.session.weapons[0].calibre == 5.5 && t.session.shooters[0].weapon == t.session.weapons[0].id && t.settings.sensor == 300);
    CHECK(act(t, R"({"do":"set","TEMPERATURE":8})") == "ok");           // writes the settings without the old calibre
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  CHECK(t.session.weapons[0].calibre == 5.5 && t.session.shooters[0].name == "Jelle" && t.session.magazine == 5);
}

static const char* const TWO = R"({"do":"session","shooters":[{"id":2,"weapon":2,"card":"other"},{"id":1,"weapon":1,"card":"rings-12-140"}],"magazine":3,"temperature":8})";
static void three_shooters(Target& t)
{
  act(t, R"({"do":"shooter_add","name":"Ben"})"), act(t, R"({"do":"shooter_add","name":"Kim"})"), act(t, R"({"do":"weapon_add","name":"HW","type":"pcp","calibre":5.5})");
  shoot(t), act(t, R"({"do":"switch","shooter":3})"), act(t, R"({"do":"start"})"), shoot(t);
}

TEST(new_session)
{
  Folder f;
  {
    Store st(f.path); Target t(st, CARDS, 1);
    three_shooters(t);
    CHECK(act(t, TWO) == "ok");
    JsonDocument d = state(t);
    CHECK(d["mode"] == "stopped" && d["active"] == 2 && d["proposed"] == 0 && d["magazine"] == 3 && d["settings"]["TEMPERATURE"] == 8);
    CHECK(d["shooters"].size() == 3 && d["shooters"][0]["away"] == false && d["shooters"][1]["away"] == false && d["shooters"][2]["away"] == true);
    CHECK(d["shooters"][1]["weapon"] == 2 && d["shooters"][1]["card"]["id"] == "other" && d["shooters"][0]["weapon"] == 1);
    CHECK(json(t.history(0, 9)).size() == 2);                           // also of the one who no longer takes part
    act(t, R"({"do":"start"})"), shoot(t), shoot(t), shoot(t);
    CHECK(state(t)["proposed"] == 1);
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  CHECK(t.session.shooters[1].weapon == 2 && t.session.shooters[2].away && t.session.weapons.size() == 2 && t.settings.temperature == 8);
}

TEST(new_session_is_all_or_nothing)
{
  Folder f; Store st(f.path, 1); Target t(st, CARDS, 1);
  three_shooters(t);
  std::string before = json(t.state())["shooters"].as<std::string>();
  auto unchanged = [&] { JsonDocument d = state(t); return (d["shooters"].as<std::string>() == before) && (d["magazine"] == 0) && (d["settings"]["TEMPERATURE"] == 20) && (d["mode"] == "ready"); };
  CHECK(act(t, TWO) == "history_full" && unchanged() && json(t.history(0, 9)).size() == 0);       // room for one, two are needed
  for (auto& [request, error] : std::vector<std::pair<const char*, const char*>>{
         {R"({"do":"session","shooters":[],"magazine":3,"temperature":8})", "bad_value"},
         {R"({"do":"session","magazine":3,"temperature":8})", "bad_value"},
         {R"({"do":"session","shooters":[{"id":9,"weapon":1,"card":"other"}],"magazine":3,"temperature":8})", "unknown_shooter"},
         {R"({"do":"session","shooters":[{"id":1,"weapon":9,"card":"other"}],"magazine":3,"temperature":8})", "unknown_weapon"},
         {R"({"do":"session","shooters":[{"id":1,"weapon":1,"card":"nope"}],"magazine":3,"temperature":8})", "unknown_card"},
         {R"({"do":"session","shooters":[{"id":1,"weapon":1,"card":"other"},{"id":1,"weapon":1,"card":"other"}],"magazine":3,"temperature":8})", "bad_value"},
         {R"({"do":"session","shooters":[{"id":1,"weapon":1,"card":"other"}],"magazine":-3,"temperature":8})", "bad_value"},
         {R"({"do":"session","shooters":[{"id":1,"weapon":1,"card":"other"}],"magazine":3,"temperature":800})", "bad_value"}})
    CHECK(act(t, request) == error && unchanged());

  Folder g; Store big(g.path); Target u(big, CARDS, 1);
  three_shooters(u);
  before = json(u.state())["shooters"].as<std::string>();
  fs::create_directories(g.path + "/cards/00000002/x");                 // the second card cannot be written
  CHECK(act(u, TWO) == "storage" && json(u.state())["shooters"].as<std::string>() == before && json(u.history(0, 9)).size() == 0);
}

static std::string own_card(const std::string& name, const std::string& more = "", const std::string& rings = R"([{"points":9,"diameter":40.004},{"points":10,"diameter":20}])")
{
  return R"({"format":1,"id":"evil","name":{"en":")" + name + R"(","nl":")" + name + R"("},"width":170,"height":160,"junk":[1,2,3],"targets":[{"x":-2,"y":5,"black":30,"junk":1,"rings":)" + rings + "}]" + more + "}";
}
static std::string add_card(const std::string& card) { return R"({"do":"card_add","card":)" + card + "}"; }

TEST(own_cards)
{
  Folder f;
  {
    Store st(f.path); Target t(st, CARDS, 1);
    CHECK(json(t.own_cards()).size() == 0);
    uint32_t before = state(t)["cards"];
    CHECK(act(t, add_card(own_card("17 x 17 \\\"é\\\""))) == "ok" && state(t)["cards"] != before);
    JsonDocument d = json(t.own_cards());
    CHECK(d.size() == 1 && d[0]["id"] == "own-1" && d[0]["name"]["nl"] == "17 x 17 \"é\"" && d[0]["width"] == 170 && d[0]["junk"].isNull());
    CHECK(d[0]["targets"][0]["rings"][0]["diameter"] == 40 && d[0]["targets"][0]["black"] == 30 && d[0]["targets"][0]["junk"].isNull() && d[0]["targets"][0]["white"].isNull());
    CHECK(act(t, R"({"do":"new_card","card":"own-1"})") == "ok" && shoot(t));
    CHECK(act(t, R"({"do":"card_remove","id":"own-1"})") == "card_in_use" && act(t, R"({"do":"card_remove","id":"other"})") == "unknown_card");
    CHECK(act(t, R"({"do":"margins","card":"own-1","left":80})") == "ok");
    CHECK(act(t, R"({"do":"card_edit","id":"own-1","card":)" + own_card("Changed") + "}") == "ok");
    CHECK(json(t.own_cards())[0]["name"]["en"] == "Changed" && json(t.own_cards())[0]["id"] == "own-1" && state(t)["margins"]["own-1"].isNull());
    CHECK(act(t, R"({"do":"card_edit","id":"other","card":)" + own_card("x") + "}") == "unknown_card");
    CHECK(act(t, add_card(own_card("Second"))) == "ok" && json(t.own_cards())[1]["id"] == "own-2");
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  CHECK(json(t.own_cards()).size() == 2 && json(t.own_cards())[0]["name"]["en"] == "Changed" && t.session.shooters[0].card.card_id == "own-1");
  CHECK(act(t, R"({"do":"new_card","card":"own-1"})") == "ok" && act(t, R"({"do":"card_remove","id":"own-1"})") == "ok");
  CHECK(t.session.shooters[0].card.card_id == "rings-12-140" && json(t.own_cards()).size() == 1);
  CHECK(json(t.history(0, 9))[0]["card"]["name"]["en"] == "Changed");                     // the old card has its own copy
  CHECK(act(t, R"({"do":"card_remove","id":"own-2"})") == "ok" && act(t, add_card(own_card("Third"))) == "ok" && json(t.own_cards())[0]["id"] == "own-3");
  for (int i = 0; i != 25; i++) act(t, add_card(own_card("x")));
  CHECK(json(t.own_cards()).size() == 20 && act(t, add_card(own_card("x"))) == "too_many_cards");
}

static std::string figure(const std::string& outline, const std::string& points = "5")
{
  return R"(,"targets":[{"x":-20.5,"y":3,"junk":1,"points":)" + points + R"(,"outline":)" + outline + "}]";
}

TEST(cards_with_figures)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  std::string most = "[0,0", over;
  for (int i = 1; i != 32; i++) most += "," + std::to_string(i) + ".26,-7";
  over = most + ",1,1]"; most += "]";
  CHECK(act(t, add_card(own_card("Planes", figure("[-10,-5.04,10,-5,0,12.5]")))) == "ok" && act(t, add_card(own_card("Many", figure(most, "100")))) == "ok");
  JsonDocument d = json(t.own_cards());
  JsonObject   o = d[0]["targets"][0];
  CHECK(o["x"] == -20.5 && o["points"] == 5 && o["outline"].size() == 6 && o["outline"][1] == -5 && o["outline"][5] == 12.5 && o["rings"].isNull() && o["junk"].isNull());
  CHECK(d[1]["targets"][0]["outline"].size() == 64);
  for (const std::string& bad : {figure("[0,0,1,1]"), figure("[0,0,1,1,2,2,3]"), figure("[0,0,1,1,2,\"2\"]"), figure("[0,0,1,1,2,2000]"), figure("5"), figure(over),
                                 figure("[0,0,1,1,2,0]", "0"), figure("[0,0,1,1,2,0]", "101"), figure("[0,0,1,1,2,0]", "1.5"), figure("[0,0,1,1,2,0]", "null")})
    CHECK(act(t, add_card(own_card("x", bad))) == "bad_card");
  std::string one = R"({"x":0,"y":0,"points":1,"outline":[0,0,5,0,0,5]})", all;
  for (int i = 0; i != 20; i++) all += (i ? "," : "") + one;
  CHECK(act(t, add_card(own_card("x", ",\"targets\":[" + all + "]"))) == "ok" && act(t, add_card(own_card("x", ",\"targets\":[" + all + "," + one + "]"))) == "bad_card");
  CHECK(act(t, R"({"do":"new_card","card":"own-1"})") == "ok" && shoot(t));
  CHECK(json(t.state())["shooters"][0]["card"]["id"] == "own-1");
}

TEST(card_with_a_photo)
{
  Folder f;
  std::string jpeg = std::string("\xff\xd8\xff\xe0", 4) + std::string(3000, '\0') + "x", text;
  uint32_t id;
  {
    Store st(f.path); Target t(st, CARDS, 1);
    CHECK(json(t.add_photo("no picture"))["error"] == "bad_photo" && json(t.add_photo(jpeg + std::string(100000, 'x')))["error"] == "bad_photo");
    JsonDocument d = json(t.add_photo(jpeg));
    id = d["id"];
    CHECK(d["ok"] == true && id > 0 && t.photo(id) == jpeg && t.photo(id + 1).empty());
    std::string with = ",\"photo\":" + std::to_string(id);
    CHECK(act(t, add_card(own_card("Planes", figure("[0,0,5,0,0,5]") + with))) == "ok" && json(t.own_cards())[0]["photo"] == id);
    CHECK(act(t, add_card(own_card("Text", figure("[0,0,5,0,0,5]") + ",\"photo\":\"data:\""))) == "ok" && json(t.own_cards())[1]["photo"].isNull());
    CHECK(act(t, "{\"do\":\"photo_remove\",\"id\":" + std::to_string(id) + "}") == "card_in_use" && !t.photo(id).empty());
    for (int i = 0; i != 45; i++) CHECK(json(t.add_photo(jpeg))["ok"] == true);
    CHECK(t.photo(id) == jpeg);                                          // in use: never makes room for another
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  CHECK(json(t.own_cards())[0]["photo"] == id && t.photo(id) == jpeg);
  for (int i = 0; i != 45; i++) t.add_photo(jpeg);
  CHECK(t.photo(id) == jpeg);
  CHECK(act(t, R"({"do":"card_remove","id":"own-1"})") == "ok" && act(t, "{\"do\":\"photo_remove\",\"id\":" + std::to_string(id) + "}") == "ok" && t.photo(id).empty());
  CHECK(act(t, R"({"do":"photo_remove","id":5})") == "unknown_photo");
}

TEST(cards_that_make_no_sense)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  std::string many = "[";
  for (int i = 1; i != 22; i++) many += std::string(i > 1 ? "," : "") + "{\"points\":" + std::to_string(i) + ",\"diameter\":10}";
  for (const std::string& card : {std::string("{}"), std::string("5"), std::string("null"), own_card(""), own_card(std::string(41, 'x')), own_card("x", "", "[]"), own_card("x", "", many + "]"),
                                  own_card("x", "", R"([{"points":1,"diameter":0}])"), own_card("x", "", R"([{"points":1.5,"diameter":10}])"), own_card("x", "", R"([{"points":0,"diameter":10}])"),
                                  own_card("x", "", R"([{"points":1,"diameter":10},{"points":1,"diameter":20}])"), own_card("x", R"(,"width":5)"), own_card("x", R"(,"format":2)"), own_card("x", R"(,"targets":[])"),
                                  own_card("x", R"(,"targets":[{"x":"1","y":0,"rings":[{"points":1,"diameter":10}]}])")})
    CHECK(act(t, add_card(card)) == "bad_card");
  CHECK(json(t.own_cards()).size() == 0 && act(t, R"({"do":"card_add"})") == "bad_card");
  fs::create_directory(f.path + "/own_cards.json.tmp");                  // cannot be written now
  CHECK(act(t, add_card(own_card("x"))) == "storage" && json(t.own_cards()).size() == 0);
}

TEST(damaged_card_does_not_hide_older_ones)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  for (int i = 0; i != 25; i++) st.add_history("{\"n\":" + std::to_string(i) + "}");
  fs::resize_file(f.path + "/cards/00000020", 0);
  CHECK(json(t.history(0, 20)).size() == 20 && json(t.history(5, 20)).size() == 4);
}

TEST(password_stays_inside)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  CHECK(act(t, R"({"do":"set","WIFI_PWD":"verysecret"})") == "ok");
  CHECK(t.state().find("verysecret") == std::string::npos && state(t)["open"] == false);
  CHECK(t.take_network_change() && !t.take_network_change());
  CHECK(act(t, R"({"do":"set","TEMPERATURE":5.5})") == "ok" && !t.take_network_change());
}

TEST(everything_survives_a_restart)
{
  Folder f;
  {
    Store st(f.path); Target t(st, CARDS, 1);
    t.load();
    CHECK(act(t, R"({"do":"shooter_rename","shooter":1,"name":"Jan \"Piet\" <b>é😀"})") == "ok");
    CHECK(act(t, R"({"do":"shooter_add","name":"Ben"})") == "ok");
    CHECK(act(t, R"({"do":"set","X_OFFSET":-1.7,"WIFI_PWD":"verysecret"})") == "ok");
    CHECK(act(t, R"({"do":"margins","card":"rings-12-140","left":71.5,"right":69,"top":70.8,"bottom":70})") == "ok");
    CHECK(act(t, R"({"do":"magazine","size":5})") == "ok");
    CHECK(act(t, R"({"do":"stop"})") == "ok" && act(t, R"({"do":"start"})") == "ok");
    CHECK(shoot(t));
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  JsonDocument d = state(t);
  CHECK(d["mode"] == "ready" && d["magazine"] == 5 && d["shooters"][0]["name"] == "Jan \"Piet\" <b>é😀");
  CHECK(d["shooters"][0]["card"]["shots"].size() == 1 && t.settings.x_offset == -1.7 && t.settings.wifi_pwd == "verysecret");
  CHECK(d["margins"]["rings-12-140"]["left"] == 71.5);
}

TEST(set_is_all_or_nothing)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  CHECK(act(t, R"({"do":"set","X_OFFSET":3,"SENSOR":0})") == "bad_value");
  CHECK(t.settings.x_offset == 0 && t.settings.sensor == 260);
  CHECK(act(t, R"({"do":"set"})") == "bad_value");
}

TEST(measured_microphones)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  CHECK(act(t, R"({"do":"set","LINE":150})") == "ok" && act(t, R"({"do":"set","LINE_W":22})") == "ok");
  CHECK(t.settings.frame().mic_mm[3] == 128 && t.settings.frame().mic_mm[0] == 0);
  CHECK(act(t, R"({"do":"set","LINE_N":2.2,"X_OFFSET":1})") == "ok" && act(t, R"({"do":"set","LINE_N":81})") == "bad_line");
  CHECK(act(t, R"({"do":"set","SENSOR":400})") == "bad_line" && act(t, R"({"do":"set","LINE":200})") == "bad_line");
  CHECK(t.settings.to_line[0] == 2.2 && t.settings.sensor == 260 && t.settings.line == 150);
  Target again(st, CARDS, 2);
  again.load();
  CHECK(again.settings.line == 150 && again.settings.to_line[3] == 22);
  again.settings.set("LINE_N", "81");                                       // an app stored nonsense: the rest still works
  CHECK(act(again, R"({"do":"set","TEMPERATURE":7})") == "ok" && again.settings.frame().mic_mm[0] == 0);
  CHECK(act(again, R"({"do":"set","LINE":0,"LINE_N":0,"LINE_W":0,"SENSOR":300})") == "ok" && again.settings.frame().mic_mm[3] == 0);
}

TEST(bad_requests)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  uint32_t rev = t.rev();
  for (const char* a : {"", "[]", "{", "{\"do\":5}", "{\"do\":\"nothing\"}", "{\"do\":\"switch\"}", "{\"do\":\"switch\",\"shooter\":\"1\"}",
                        "{\"do\":\"switch\",\"shooter\":65537}", "{\"do\":\"shooter_add\"}", "{\"do\":\"remove\",\"shooter\":1,\"n\":1}",
                        "{\"do\":\"new_card\",\"card\":\"unknown\"}", "{\"do\":\"margins\",\"card\":\"other\",\"left\":1}", "{\"do\":\"magazine\"}",
                        "{\"do\":\"margins\",\"card\":\"other\",\"left\":-1,\"right\":1,\"top\":1,\"bottom\":1}", "{\"do\":\"time\",\"epoch_ms\":5}"})
  {
    CHECK(act(t, a) != "ok");
  }
  CHECK(t.rev() == rev && t.session.mode == Mode::Ready);
}

TEST(new_card_goes_to_history)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  act(t, R"({"do":"time","epoch_ms":1798460000000})", 1000);
  shoot(t, 2000);
  act(t, R"({"do":"set","X_OFFSET":2})");
  uint32_t rev = t.rev();
  CHECK(act(t, R"({"do":"new_card","card":"other"})", 5000) == "ok");
  CHECK(act(t, R"({"do":"new_card","card":"other"})", 5100) == "ok");
  CHECK(t.rev() > rev && st.history(0, 9).size() == 1);
  JsonDocument h = json(t.history(0, 20));
  CHECK(h.size() == 1 && h[0]["id"] == 1 && h[0]["card"]["id"] == "rings-12-140" && h[0]["shots"].size() == 1 && h[0]["dx"] == 2);
  CHECK(h[0]["started"].as<int64_t>() == 1798460001000 && h[0]["ended"].as<int64_t>() == 1798460004000);
  CHECK(act(t, R"({"do":"history_delete","id":1})") == "ok" && json(t.history(0, 20)).size() == 0);
  CHECK(act(t, R"({"do":"history_delete","id":1})") == "unknown_card");
}

TEST(new_card_for_someone_who_is_no_longer_shooting)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  shoot(t);
  act(t, R"({"do":"shooter_add","name":"Ben"})"), act(t, R"({"do":"switch","shooter":2})");
  CHECK(act(t, R"({"do":"new_card","card":"other","shooter":1})") == "other_shooter");
  CHECK(st.history(0, 9).empty() && t.session.mode == Mode::Stopped);
  CHECK(act(t, R"({"do":"new_card","card":"other","shooter":2})") == "ok");
}

TEST(another_type_of_card_keeps_the_shots)
{
  Folder f;
  {
    Store st(f.path); Target t(st, CARDS, 1);
    shoot(t);
    uint8_t  tag = t.session.tag();
    uint32_t rev = t.rev();
    CHECK(act(t, R"({"do":"change_card","card":"other","shooter":1})") == "ok" && t.rev() > rev);
    CHECK(t.session.shooters[0].card.card_id == "other" && t.session.mode == Mode::Ready && st.history(0, 9).empty());
    CHECK(t.sound(hit(), tag, 3000) && t.session.shooters[0].card.shots.size() == 2);      // a sound in progress still counts
    CHECK(act(t, R"({"do":"change_card","card":"unknown"})") == "unknown_card");
    CHECK(act(t, R"({"do":"change_card","card":"other","shooter":7})") == "other_shooter");
    act(t, R"({"do":"stop"})");
    CHECK(act(t, R"({"do":"change_card","card":"rings-12-140"})") == "ok" && t.session.mode == Mode::Stopped);
    act(t, R"({"do":"change_card","card":"other"})");
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  CHECK(t.session.shooters[0].card.card_id == "other" && t.session.shooters[0].card.shots.size() == 2);
}

TEST(card_is_kept_when_history_cannot_be_written)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  shoot(t);
  uint32_t rev = t.rev();
  fs::permissions(f.path + "/cards", fs::perms::owner_read | fs::perms::owner_exec);
  CHECK(act(t, R"({"do":"new_card","card":"other"})") == "storage");
  CHECK(t.session.shooters[0].card.shots.size() == 1 && t.session.shooters[0].card.card_id == "rings-12-140" && t.rev() >= rev);
  act(t, R"({"do":"shooter_add","name":"Ben"})");
  CHECK(act(t, R"({"do":"shooter_remove","shooter":1})") == "storage" && t.session.shooters.size() == 2);
}

TEST(time_from_the_phone)
{
  Folder f;
  {
    Store st(f.path); Target t(st, CARDS, 1);
    shoot(t, 3000);
    CHECK(t.session.shooters[0].card.shots[0].at_ms <= 0 && state(t)["clock"] == false);
    CHECK(act(t, R"({"do":"time","epoch_ms":1798460010000})", 10000) == "ok");
    CHECK(t.session.shooters[0].card.shots[0].at_ms == 1798460003000 && t.session.shooters[0].card.started_ms == 1798460003000);
    CHECK(state(t)["clock"] == true);
    act(t, R"({"do":"time","epoch_ms":1767300000000})", 11000);          // a second phone with a wrong clock
    shoot(t, 12000);
    CHECK(t.session.shooters[0].card.shots[1].at_ms == 1798460012000);
  }
  {
    Store st(f.path); Target t(st, CARDS, 1);
    t.load();
    CHECK(t.session.shooters[0].card.shots[0].at_ms == 1798460003000);
    shoot(t, 500);                                                       // power cut before a phone connected
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  act(t, R"({"do":"time","epoch_ms":1798470000000})", 1000);
  CHECK(t.session.shooters[0].card.shots[2].at_ms == 0);
}

TEST(testing_counts_nothing)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  act(t, R"({"do":"test"})", 1000);
  CHECK(!shoot(t));
  for (int i = 0; i != 3; i++) CHECK(!t.sound(heard(0b1101), t.session.tag(), 1000));
  t.tick(1000, 0);
  JsonDocument m = json(t.mics(0b0100, 2, "panic"));
  CHECK(m["sounds"] == 4 && m["mics"][1]["corner"] == "E" && m["mics"][1]["missing"] == 3 && m["mics"][2]["active"] == true);
  CHECK(m["restarts"] == 2 && m["last_reset"] == "panic");
  CHECK(state(t)["fault"].isNull());
  t.tick(1000 + 5 * 60 * 1000 - 1, 0);
  CHECK(t.session.mode == Mode::Testing);
  uint32_t rev = t.rev();
  t.tick(1000 + 5 * 60 * 1000, 0);
  CHECK(t.session.mode == Mode::Stopped && t.rev() > rev);
  CHECK(json(t.mics(0, 0, ""))["sounds"] == 0);
}

TEST(old_sounds_are_ignored_everywhere)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  uint8_t old = t.session.tag();
  act(t, R"({"do":"stop"})"), act(t, R"({"do":"start"})");
  CHECK(!t.sound(hit(), old, 1) && json(t.mics(0, 0, ""))["sounds"] == 0);
}

static Verdict soft(uint8_t mask, int nearest) { Verdict v = heard(mask); v.outcome = Outcome::Ignored, v.nearest = (int8_t)nearest; return v; }

TEST(with_four_inmp441)
{
  Folder f; Store st(f.path);
  {
    Target ky(st, CARDS, 1);
    ky.load();
    act(ky, R"({"do":"set","X_OFFSET":1.5,"TEMPERATURE":4})");
    CHECK(state(ky)["settings"]["MIC"] == "KY-037" && ky.settings.mic_order == "ENSW");
  }
  {
    Target t(st, CARDS, 1, MIC_INMP441_NAME);                                 // the other firmware on the same board
    t.load();
    CHECK(state(t)["settings"]["MIC"] == "INMP441" && t.settings.mic_order == "NESW" && t.settings.z_offset == 8.5 && t.settings.x_offset == 0 && t.settings.temperature == 4);
    act(t, R"({"do":"set","X_OFFSET":0.4})");
  }
  Target t(st, CARDS, 1, MIC_INMP441_NAME);
  t.load();
  CHECK(t.settings.x_offset == 0.4);                                     // once is enough
  for (int i = 0; i != 4; i++) CHECK(!t.sound(soft(0b1101, 2), t.session.tag(), 1000));
  CHECK(!t.sound(soft(0b1000, 3), t.session.tag(), 1000));
  t.tick(1, 0);
  JsonDocument m = json(t.mics(0, 0, ""));
  CHECK(state(t)["fault"].isNull() && m["soft"] == 4 && m["mics"][1]["missing"] == 0 && m["mics"][3]["alone"] == 1 && m["mics"][3]["first"] == true && m["mics"][2]["first"] == false);
  CHECK(t.session.shooters[0].card.shots.empty());
  uint32_t rev = t.rev();
  t.tick(2, 0b0100, true, 0b0010);
  CHECK(state(t)["fault"]["code"] == "dead" && state(t)["fault"]["mic"] == "E" && t.rev() > rev);
  act(t, R"({"do":"test"})", 2);
  CHECK(state(t)["fault"]["code"] == "dead");                            // the test is where you look for it
  Folder g; Store fresh(g.path); Target n(fresh, CARDS, 1, MIC_INMP441_NAME);
  n.load();
  CHECK(n.settings.mic_order == "NESW" && n.settings.z_offset == 8.5);
}

TEST(faults)
{
  Folder f; Store st(f.path); Target t(st, CARDS, 1);
  uint32_t rev = t.rev();
  t.tick(1, 0b0001);                                                     // pin 0 is E on the test frame
  CHECK(state(t)["fault"]["code"] == "stuck" && state(t)["fault"]["mic"] == "E" && t.rev() > rev);
  t.tick(2, 0);
  CHECK(state(t)["fault"].isNull());
  for (int i = 0; i != 3; i++) t.sound(heard(0b1101), t.session.tag(), 1000);
  t.tick(3, 0);
  CHECK(state(t)["fault"]["code"] == "silent" && state(t)["fault"]["mic"] == "E");
  shoot(t), t.tick(4, 0);
  CHECK(state(t)["fault"].isNull());
}

TEST(no_storage_is_a_fault)
{
  Folder f; Store st(f.path + "/not/there"); Target t(st, CARDS, 1);
  t.load();
  t.storage_missing();
  CHECK(state(t)["fault"]["code"] == "storage");
  CHECK(shoot(t) && t.session.shooters[0].card.shots.size() == 1);        // measuring continues
  CHECK(state(t)["fault"]["code"] == "storage");
}

TEST(apps)
{
  Folder f;
  {
    Store st(f.path); Target t(st, CARDS, 1);
    uint32_t rev = t.rev();
    CHECK(t.fet("{\"Y_OFFSET\":1.5}").empty() && t.rev() > rev);
    CHECK(t.fet("?").find("\"NAME_ID\"") != std::string::npos);
    CHECK(shoot(t) && t.last_shot_message(2.5).find("\"shot\":1, \"miss\":0") != std::string::npos);
  }
  Store st(f.path); Target t(st, CARDS, 1);
  t.load();
  CHECK(t.settings.y_offset == 1.5);
}

TEST(recording)
{
  Change c[] = {{0, 1}, {12.25f, 3}, {100, 0}};
  JsonDocument d = json(recording_json(c, 3, "ENSW", 1798460003000));
  CHECK(d["kind"] == "shot" && d["before"] == 0 && d["mapping"] == "ENSW" && d["changes"].size() == 3);
  CHECK(d["changes"][1][0] == 12.25 && d["changes"][1][1] == 3 && d["time"] == "2026-12-28T12:13:23Z");
  CHECK(json(recording_json(c, 3, "ENSW", 0))["time"] == "");
}

TEST(two_targets_take_turns)
{
  Folder f, g; Store sa(f.path), sb(g.path); Target a(sa, CARDS, 10), b(sb, CARDS, 20);
  CHECK(state(a)["link"].isNull() && act(a, R"({"do":"turn","mine":false})") == "not_linked" && act(a, R"({"do":"unlink"})") == "still_linked");
  CHECK(act(b, R"({"do":"set","LINK_TO":"TARGET"})") == "same_name" && !b.take_network_change());
  CHECK(act(b, R"({"do":"set","LINK_TO":"TARGET","LINK_PWD":"geheim123","NAME_TEXT":"TWO"})") == "ok" && b.take_network_change());
  CHECK(b.state().find("geheim123") == std::string::npos && state(b)["settings"]["LINK_TO"] == "TARGET");
  int64_t now = 1000;
  auto run = [&](int64_t ms) {
    for (int64_t end = now + ms; now < end; now += 50)
    {
      a.tick(now, 0), b.tick(now, 0);
      b.link_answer(a.linked(b.link.ask("TWO", "10.0.0.2"), now), "10.0.0.1", now, now);
    }
  };
  run(500);
  CHECK(!shoot(b, now) && b.session.shooters[0].card.shots.empty() && state(b)["link"]["role"] == "second" && state(b)["mode"] == "ready");
  uint8_t  tag = a.session.tag();
  uint32_t rev = a.rev();
  CHECK(shoot(a, now) && a.rev() > rev && state(a)["link"]["phase"] == "hit" && !a.sound(hit(), tag, now) && !shoot(a, now));
  run(2000);
  CHECK(!shoot(a, now) && shoot(b, now) && b.session.shooters[0].card.shots.size() == 1);
  run(2000);
  CHECK(a.sound(heard(3), a.session.tag(), now) && state(a)["link"]["phase"] == "heard");
  run(2000);
  CHECK(!shoot(a, now) && act(a, R"({"do":"turn","mine":true})", now) == "ok");       // it was a door
  run(500);
  CHECK(shoot(a, now) && a.session.shooters[0].card.shots.size() == 3);

  act(a, R"({"do":"set","TURN_SHOTS":2})", now), run(2000);
  CHECK(shoot(b, now));
  run(2000);
  CHECK(shoot(b, now));
  run(2000);
  CHECK(!shoot(b, now) && !a.session.waiting);
  act(b, R"({"do":"test"})", now);                                                    // the microphones can always be tested
  b.sound(hit(), b.session.tag(), now);
  CHECK(json(b.mics(0, 0, ""))["sounds"] == 1);

  Target again(sb, CARDS, 30);
  again.load();
  CHECK(again.session.waiting && !shoot(again, 100));                                 // after a restart: not before the leader says so
  CHECK(act(b, R"({"do":"set","LINK_TO":""})", now) == "ok" && b.take_network_change() && b.session.waiting);
  run(200);
  CHECK(state(a)["link"].isNull() && shoot(a, now));
}

// Two targets that shoot at the same time, each with its own clock.
struct Together
{
  Folder  f, g;
  Store   sa{f.path}, sb{g.path};
  Target  a{sa, CARDS, 10}, b{sb, CARDS, 20};
  int64_t now = 5000, ahead = 70000;
  std::vector<std::string> kept;                                                       // recordings of late shots
  Together()
  {
    act(a, R"({"do":"set","TOGETHER":true})"), act(b, R"({"do":"set","LINK_TO":"TARGET","NAME_TEXT":"TWO"})");
    run(600);
  }
  void settle(Target& t, int64_t up)
  {
    for (std::string recording; t.due(up); recording.clear())
    {
      t.settle(up, recording);
      if ( !recording.empty() ) kept.push_back(recording);
    }
  }
  void run(int64_t ms, bool network = true)
  {
    for (int64_t end = now + ms; now < end; now += 50)
    {
      a.tick(now, 0), b.tick(now + ahead, 0);
      settle(a, now), settle(b, now + ahead);
      if ( network && (now % 250 == 0) )
      {
        int64_t up = now + ahead;
        b.link_answer(a.linked(b.link.ask("TWO", "10.0.0.2"), now), "10.0.0.1", up, up);
      }
    }
  }
  static std::string line(int64_t at) { Change c[] = {{0, 1}, {9, 0}}; return recording_json(c, 2, "ENSW", at); }
  bool at_a(const Verdict& v, int64_t late = 0) { return a.sound(v, a.session.tag(), now + late, line); }
  bool at_b(const Verdict& v, int64_t late = 0) { return b.sound(v, b.session.tag(), now + ahead + late, line); }
  static std::vector<Shot>& shots(Target& t) { return t.session.shooters[0].card.shots; }
};

TEST(shooting_at_the_same_time)
{
  Together t;
  CHECK(state(t.a)["link"]["together"] == true && state(t.b)["link"]["phase"] == "listen" && state(t.a)["link"]["phase"] == "listen");
  CHECK(t.at_a(hit()) && !t.at_b(heard(15), 6));                                       // B hears it as well
  CHECK(state(t.a)["link"]["phase"] == "hit" && state(t.b)["link"]["phase"] == "listen" && t.shots(t.b).empty());
  t.run(4000);
  CHECK(t.shots(t.a).size() == 1 && t.shots(t.a)[0].counted && t.shots(t.b).empty() && t.kept.empty());
  CHECK(!t.at_a(heard(15), 6) && t.at_b(hit()));
  t.run(4000);
  CHECK(t.shots(t.a).size() == 1 && t.shots(t.b).size() == 1 && t.shots(t.b)[0].counted);
  CHECK(t.at_a(hit()) && t.at_b(hit(), 400));                                          // both really shoot
  t.run(4000);
  CHECK(t.shots(t.a).back().counted && t.shots(t.b).back().counted);
}

TEST(my_own_miss_stays_visible)
{
  Together t;
  uint32_t rev = t.a.rev();
  CHECK(!t.at_a(heard(15)) && t.a.rev() == rev && json(t.a.mics(0, 0, ""))["sounds"] == 0);
  t.run(2500);
  CHECK(t.shots(t.a).empty());
  t.run(1000);
  CHECK(t.shots(t.a).size() == 1 && t.shots(t.a)[0].outcome == Outcome::None && t.shots(t.b).empty() && t.a.rev() > rev);
  CHECK(t.shots(t.a)[0].at_ms == -5600 && json(t.a.mics(0, 0, ""))["sounds"] == 1);    // when it was heard, not when it was decided
  CHECK(t.kept.size() == 1 && json(t.kept[0])["changes"].size() == 2);
  Target again(t.sa, CARDS, 1);
  again.load();
  CHECK(again.session.shooters[0].card.shots.size() == 1);
  CHECK(!t.at_a(heard(15)) && !t.at_b(heard(15), 5));                                  // both heard something, and neither knows where
  t.run(4000);
  CHECK(t.shots(t.a).size() == 2 && t.shots(t.b).size() == 1);
}

TEST(a_bang_that_both_placed)
{
  Together t;
  CHECK(t.at_a(hit()) && t.at_b(hit(), 5) && t.shots(t.a)[0].counted && state(t.a)["link"]["phase"] == "hit");
  t.run(600);
  CHECK(state(t.a)["link"]["phase"] == "listen" && state(t.b)["link"]["phase"] == "listen");     // not green: it is not counted
  t.run(2000);
  for (Target* x : {&t.a, &t.b})
  {
    JsonDocument shot;
    shot.set(state(*x)["shooters"][0]["card"]["shots"][0]);
    CHECK(shot["outcome"] == "uncertain" && shot["reason"] == "both" && shot["counted"] == false);
  }
  CHECK(act(t.a, R"({"do":"count","shooter":1,"n":1,"on":true})", t.now) == "ok");
  t.run(4000);
  CHECK(t.shots(t.a)[0].counted && !t.shots(t.b)[0].counted);                          // what someone says stays
  Target again(t.sb, CARDS, 1);
  again.load();
  CHECK(again.session.shooters[0].card.shots.size() == 1 && again.session.shooters[0].card.shots[0].reason == Reason::Both);
}

TEST(what_waits_is_not_lost)
{
  Together t;
  t.at_a(heard(15));
  CHECK(act(t.a, R"({"do":"new_card","card":"other"})", t.now + 100) == "ok");
  CHECK(json(t.a.history(0, 9))[0]["shots"].size() == 1 && t.shots(t.a).empty());
  t.run(4000);
  CHECK(t.shots(t.a).empty());
  t.at_a(heard(15));
  CHECK(act(t.a, R"({"do":"stop"})", t.now + 100) == "ok");
  t.run(4000);
  CHECK(t.shots(t.a).size() == 1 && t.a.session.mode == Mode::Stopped);
  t.run(9000, false);                                                                  // the other is gone: no waiting, no comparing
  act(t.a, R"({"do":"start"})", t.now);
  CHECK(t.at_a(heard(15)) && t.shots(t.a).size() == 2 && !t.at_b(hit()));
  t.run(1000);
  CHECK(act(t.a, R"({"do":"set","TOGETHER":false})", t.now) == "ok" && t.a.session.waiting);
  t.run(1000);
  CHECK(!t.a.session.waiting && t.b.session.waiting && t.at_a(heard(15)));             // in turns nothing waits
}

TEST(shots_of_the_other_do_not_look_like_a_broken_microphone)
{
  Together t;
  for (int i = 0; i != 4; i++)
  {
    t.at_a(hit()), t.at_b(heard(7), 5), t.run(4000);
  }
  CHECK(state(t.b)["fault"].isNull() && t.shots(t.b).empty() && t.shots(t.a).size() == 4);
}

RUN_TESTS()
