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
    {"LINE", "0", "-1"}, {"LINE", "150.5", "401"}, {"LINE_N", "0", "-0.1"}, {"LINE_E", "20.25", "201"}, {"LINE_S", "3", "\"3\""}, {"LINE_W", "7", "null"},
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

TEST(other_kind_of_microphone)
{
  Settings s, old;
  s.parse(R"({"TEMPERATURE":4,"MIC_ORDER":"WSEN","Z_OFFSET":12,"X_OFFSET":1.5,"Y_OFFSET":-2,"LINE":150,"LINE_N":21,"OPENING":140})");      // saved before there was a choice
  old = s;
  CHECK(s.mic == "KY-037" && !s.use_mic(MIC_KY037_NAME) && s.json(true) == old.json(true));
  CHECK(s.use_mic(MIC_INMP441_NAME) && s.mic_order == "NESW" && s.z_offset == 8.5 && s.x_offset == 0 && s.y_offset == 0 && s.line == 0 && s.to_line[0] == 0);
  CHECK(s.temperature == 4 && s.opening == 140 && s.sensor == 260);
  s.set("X_OFFSET", "0.4");
  Settings again;
  CHECK(again.parse(s.json(true)) && !again.use_mic(MIC_INMP441_NAME) && again.x_offset == 0.4);
  CHECK(!s.set("MIC", "\"KY-037\"") && s.mic == "INMP441");
  CHECK(again.use_mic(MIC_KY037_NAME) && again.mic_order == "ENSW" && again.z_offset == 13);
}

TEST(own_distance_per_microphone)
{
  Settings s;
  auto is = [&](float n, float e, float so, float w) { Frame f = s.frame(); return (f.mic_mm[0] == n) && (f.mic_mm[1] == e) && (f.mic_mm[2] == so) && (f.mic_mm[3] == w); };
  CHECK(is(0, 0, 0, 0) && s.lines_fit());
  s.set("LINE_N", "20");
  CHECK(is(0, 0, 0, 0) && s.lines_fit());                                   // no line: a number without meaning
  s.set("LINE", "150");
  CHECK(is(130, 0, 0, 0) && s.lines_fit());                                 // the others as before, from SENSOR
  s.set("LINE_E", "21.5"), s.set("LINE_S", "24"), s.set("LINE_W", "18");
  CHECK(is(130, 128.5, 126, 132) && s.lines_fit());
  Settings kept;
  CHECK(kept.parse(s.json(true)) && kept.json(true) == s.json(true) && kept.frame().mic_mm[3] == 132);
  s.set("LINE_S", "45");                                                    // 105 mm: 25 off is still possible
  CHECK(is(130, 128.5, 105, 132) && s.lines_fit());
  s.set("LINE_S", "45.1");
  CHECK(is(130, 128.5, 0, 132) && !s.lines_fit());                          // nonsense never reaches the calculation
  s.set("LINE", "300");
  CHECK(is(0, 0, 0, 0) && !s.lines_fit());
}

TEST(settings_from_before_the_lines)
{
  Settings s;
  CHECK(s.parse("{\"SENSOR\":300}") && s.line == 0 && s.frame().sensor_mm == 300 && s.frame().mic_mm[0] == 0);
}

RUN_TESTS()
