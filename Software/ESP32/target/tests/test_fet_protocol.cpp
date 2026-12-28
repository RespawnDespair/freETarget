#include "check.h"
#include "core/fet_protocol.h"
#include "ArduinoJson.h"

TEST(settings_are_recognised_by_apps)
{
  for (const char* ask : {"?", "{\"ECHO\":0}"})
  {
    Settings s;
    s.set("WIFI_PWD", "\"verysecret\"");
    Reply r = fet_handle(ask, s);
    JsonDocument d;
    CHECK(!deserializeJson(d, r.text) && !r.changed);
    for (const char* key : {"NAME_ID", "SENSOR", "LED_BRIGHT", "PAPER_TIME", "Z_OFFSET", "X_OFFSET", "Y_OFFSET", "TEMPERATURE", "NAME_TEXT", "MIC_ORDER"})
    {
      CHECK(!d[key].isNull());
    }
    CHECK(d["NAME_ID"] == 0 && d["SENSOR"] == 260);
    CHECK(r.text.find("verysecret") == std::string::npos && r.text.find("WIFI_PWD") == std::string::npos);
    CHECK(r.text.rfind("{\"NAME_ID\"", 0) == 0);            // the PC program looks at the first name
  }
}

TEST(commands)
{
  Settings s;
  Reply r = fet_handle("{\"VERSION\":7}", s);
  CHECK(r.text.find("\"VERSION\"") != std::string::npos && !r.changed);
  r = fet_handle("{\"X_OFFSET\":-1.7,\"ECHO\":0}", s);
  CHECK(r.changed && s.x_offset == -1.7 && r.text.find("\"X_OFFSET\":-1.7") != std::string::npos);
  r = fet_handle("{\"FOO\":1}", s);
  CHECK(!r.changed && r.text.empty());
  r = fet_handle("{\"SENSOR\":0}", s);
  CHECK(!r.changed && s.sensor == 260);
  r = fet_handle("{broken}", s);
  CHECK(!r.changed && r.text.empty());
}

TEST(which_messages_can_change_something)
{
  for (const char* m : {"?", "{\"ECHO\":0}", "{\"VERSION\":7}", "{\"ECHO\":0,\"VERSION\":7}", "{broken}", "{}"})
  {
    CHECK(fet_only_reads(m));
  }
  for (const char* m : {"{\"X_OFFSET\":2.5,\"ECHO\":0}", "{\"SENSOR\":0}", "{\"NAME_TEXT\":\"ECHO\"}"})
  {
    CHECK(!fet_only_reads(m));
  }
}

TEST(shots)
{
  Settings s;
  Verdict v;
  v.outcome = Outcome::Hit, v.x = -4.25, v.y = 7.1;
  CHECK(fet_shot(1, 3.21, v, s) == "{\"shot\":1, \"miss\":0, \"name\":\"TARGET\", \"time\":3.21, \"x\":-4.25, \"y\":7.10}");
  s.x_offset = -1.5, s.y_offset = 0.4;
  v.outcome = Outcome::Corrected;
  CHECK(fet_shot(2, 10, v, s) == "{\"shot\":2, \"miss\":0, \"name\":\"TARGET\", \"time\":10.00, \"x\":-5.75, \"y\":7.50}");
  for (Outcome o : {Outcome::Uncertain, Outcome::None})
  {
    v.outcome = o;
    CHECK(fet_shot(3, 11, v, s) == "{\"shot\":3, \"miss\":1, \"name\":\"TARGET\", \"time\":11.00, \"x\":0, \"y\":0}");
  }
}

static std::vector<std::string> feed(Framer& f, const std::string& s) { return f.feed(s.data(), s.size()); }

TEST(framer)
{
  Framer f;
  CHECK(feed(f, "{\"A\"").empty() && feed(f, ":1").empty());
  auto m = feed(f, "}\r\n");
  CHECK(m.size() == 1 && m[0] == "{\"A\":1}");
  m = feed(f, "?\n{\"B\":{\"C\":2}}?");
  CHECK(m.size() == 3 && m[0] == "?" && m[1] == "{\"B\":{\"C\":2}}" && m[2] == "?");
  m = feed(f, "{\"N\":\"a}\\\"{?\"}");
  CHECK(m.size() == 1 && m[0] == "{\"N\":\"a}\\\"{?\"}");
  CHECK(feed(f, "{" + std::string(5000, 'x')).empty());
  m = feed(f, "{\"D\":4}");
  CHECK(m.size() == 1 && m[0] == "{\"D\":4}");
  CHECK(feed(f, "garbage } \n").empty());
}

RUN_TESTS()
