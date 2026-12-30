#include "check.h"
#include "core/settings.h"

TEST(defaults)
{
  Settings s;
  Frame f = s.frame();
  CHECK(f.sensor_mm == 260 && f.z_mm == 13 && f.opening_mm == 130 && !f.round);
  CHECK(s.mic_order == "ENSW" && s.wifi_pwd.empty());
}

TEST(ranges)
{
  struct { const char* key; const char* good; const char* bad; } cases[] = {
    {"TEMPERATURE", "-20", "-21"}, {"TEMPERATURE", "50", "51"},
    {"X_OFFSET", "-50", "-50.1"}, {"Y_OFFSET", "50", "1e9"},
    {"SENSOR", "300", "0"}, {"SENSOR", "600", "601"},
    {"Z_OFFSET", "0", "-1"}, {"OPENING", "140", "49"},
    {"ROUND", "true", "3"}, {"LED_BRIGHT", "100", "101"}, {"PAPER_TIME", "0", "-1"},
    {"NAME_TEXT", "\"My-target_1\"", "\"with space\""}, {"NAME_TEXT", "\"A\"", "\"\""},
    {"NAME_TEXT", "\"12345678901234567890\"", "\"123456789012345678901\""},
    {"WIFI_PWD", "\"\"", "\"1234567\""}, {"WIFI_PWD", "\"12345678\"", "5"},
    {"LINK_TO", "\"\"", "\"a b\""}, {"LINK_TO", "\"FIELD-1\"", "7"}, {"LINK_PWD", "\"12345678\"", "\"short\""}, {"TURN_SHOTS", "1", "0"}, {"TURN_SHOTS", "100", "1.5"}, {"TOGETHER", "true", "1"},
    {"MIC_ORDER", "\"NESW\"", "\"NESN\""}, {"MIC_ORDER", "\"WSEN\"", "\"NES\""},
  };
  for (auto& c : cases)
  {
    Settings s;
    CHECK(s.set(c.key, c.good));
    std::string before = s.json(true);
    CHECK(!s.set(c.key, c.bad));
    CHECK(s.json(true) == before);
  }
}

TEST(nonsense)
{
  Settings s;
  std::string before = s.json(true);
  for (const char* v : {"NaN", "\"12\"", "null", "", "{", "[1]"})
  {
    CHECK(!s.set("SENSOR", v));
  }
  CHECK(!s.set("FOO", "1") && !s.set("NAME_ID", "3"));
  CHECK(s.json(true) == before);
}

TEST(round_trip)
{
  Settings a, b;
  a.set("WIFI_PWD", "\"geheim\\\"123\""), a.set("X_OFFSET", "-1.7"), a.set("ROUND", "true"), a.set("MIC_ORDER", "\"NESW\"");
  a.set("LINK_PWD", "\"geheimpje\""), a.set("LINK_TO", "\"ONE\"");
  CHECK(a.json(false).find("geheim") == std::string::npos);
  CHECK(b.parse(a.json(true)) && b.json(true) == a.json(true) && b.wifi_pwd == "geheim\"123");
  CHECK(!b.parse("broken"));
  CHECK(b.parse("{\"SENSOR\":0,\"Z_OFFSET\":20}") && b.sensor == 260 && b.z_offset == 20);     // one bad value does not spoil the rest
}

RUN_TESTS()
