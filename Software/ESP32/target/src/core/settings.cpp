#include "settings.h"
#include "../third_party/ArduinoJson.h"
#include <algorithm>
#include <cctype>
#include <cmath>

static bool number(JsonVariantConst v, double low, double high, double& out)
{
  if ( !v.is<double>() || !std::isfinite(v.as<double>()) || (v.as<double>() < low) || (v.as<double>() > high) )
  {
    return false;
  }
  out = std::round(v.as<double>() * 1000) / 1000;       // the library reads short numbers as float
  return true;
}

static bool whole(JsonVariantConst v, int low, int high, int& out)
{
  double d;
  if ( !number(v, low, high, d) || (d != std::floor(d)) )
  {
    return false;
  }
  out = (int)d;
  return true;
}

static bool good_name(const std::string& s)
{
  for (unsigned char c : s)
  {
    if ( !isalnum(c) && (c != '-') && (c != '_') )
    {
      return false;
    }
  }
  return !s.empty() && (s.size() <= 20);
}

static bool good_name_or_none(const std::string& s) { return s.empty() || good_name(s); }

static bool good_order(const std::string& s)
{
  bool ok = s.size() == 4;
  for (char c : {'N', 'E', 'S', 'W'})
  {
    ok = ok && (s.find(c) != std::string::npos);
  }
  return ok;
}

static bool good_password(const std::string& s)
{
  for (unsigned char c : s)
  {
    if ( (c < ' ') || (c > '~') )
    {
      return false;
    }
  }
  return s.empty() || ((s.size() >= 8) && (s.size() <= 63));
}

static bool text(JsonVariantConst v, bool (*good)(const std::string&), std::string& out)
{
  if ( !v.is<const char*>() || !good(v.as<std::string>()) )
  {
    return false;
  }
  out = v.as<std::string>();
  return true;
}

static const char CORNERS[] = "NESW";
static const double LINE_MM = 25;       // a measured microphone is at most this far from half of SENSOR: catches a slip of the finger

static bool line_fits(const Settings& s, int i)
{
  return std::fabs(s.line - s.to_line[i] - s.sensor / 2) <= LINE_MM;
}

static bool apply(Settings& s, const std::string& key, JsonVariantConst v)
{
  if ( key == "TEMPERATURE" ) return number(v, -20, 50, s.temperature);
  if ( key == "X_OFFSET" )    return number(v, -50, 50, s.x_offset);
  if ( key == "Y_OFFSET" )    return number(v, -50, 50, s.y_offset);
  if ( key == "SENSOR" )      return number(v, 100, 600, s.sensor);
  if ( key == "Z_OFFSET" )    return number(v, 0, 50, s.z_offset);
  if ( key == "OPENING" )     return number(v, 50, 400, s.opening);
  if ( key == "LINE" )        return number(v, 0, 400, s.line);
  for (int i = 0; i != 4; i++)
  {
    if ( key == std::string("LINE_") + CORNERS[i] ) return number(v, 0, 200, s.to_line[i]);
  }
  if ( key == "LED_BRIGHT" )  return whole(v, 0, 100, s.led_bright);
  if ( key == "PAPER_TIME" )  return whole(v, 0, 10000, s.paper_time);
  if ( key == "NAME_TEXT" )   return text(v, good_name, s.name_text);
  if ( key == "WIFI_PWD" )    return text(v, good_password, s.wifi_pwd);
  if ( key == "LINK_TO" )     return text(v, good_name_or_none, s.link_to);
  if ( key == "LINK_PWD" )    return text(v, good_password, s.link_pwd);
  if ( key == "TURN_SHOTS" )  return whole(v, 1, 100, s.turn_shots);
  if ( key == "MIC_ORDER" )   return text(v, good_order, s.mic_order);
  if ( ((key == "ROUND") || (key == "TOGETHER")) && v.is<bool>() )
  {
    ((key == "ROUND") ? s.round : s.together) = v.as<bool>();
    return true;
  }
  return false;
}

bool Settings::lines_fit() const
{
  bool ok = true;
  for (int i = 0; i != 4; i++)
  {
    ok = ok && ((line == 0) || (to_line[i] == 0) || line_fits(*this, i));
  }
  return ok;
}

bool Settings::same_lines(const Settings& o) const
{
  return (sensor == o.sensor) && (line == o.line) && std::equal(to_line, to_line + 4, o.to_line);
}

// An app can store the settings one by one, so a distance that makes no sense is possible: then as if not measured.
Frame Settings::frame() const
{
  Frame f{(float)sensor, (float)z_offset, (float)opening, round};
  for (int i = 0; i != 4; i++)
  {
    if ( (line > 0) && (to_line[i] > 0) && line_fits(*this, i) )
    {
      f.mic_mm[i] = (float)(line - to_line[i]);
    }
  }
  return f;
}

// Another kind hangs elsewhere and is wired in another way. The corrections made up for where the old ones were.
bool Settings::use_mic(const std::string& kind)
{
  if ( mic == kind )
  {
    return false;
  }
  bool inmp = kind == MIC_INMP441_NAME;
  mic = kind;
  mic_order = inmp ? "NESW" : "ENSW";
  z_offset = inmp ? 8.5 : 13;
  x_offset = y_offset = line = 0;
  std::fill(to_line, to_line + 4, 0.0);
  return true;
}

bool Settings::set(const std::string& key, const std::string& json_value)
{
  JsonDocument d;
  return !deserializeJson(d, json_value) && apply(*this, key, d.as<JsonVariantConst>());
}

bool Settings::parse(const std::string& json)
{
  JsonDocument d;
  if ( deserializeJson(d, json) || !d.is<JsonObject>() )
  {
    return false;
  }
  mic = (d["MIC"] == MIC_INMP441_NAME) ? MIC_INMP441_NAME : MIC_KY037_NAME;      // not in apply(): the firmware decides, not the page or an app
  for (JsonPair p : d.as<JsonObject>())
  {
    apply(*this, p.key().c_str(), p.value());
  }
  return true;
}

std::string Settings::json(bool with_password) const
{
  JsonDocument d;
  d["NAME_ID"] = 0;
  d["NAME_TEXT"] = name_text;
  d["SENSOR"] = sensor;
  d["Z_OFFSET"] = z_offset;
  d["OPENING"] = opening;
  d["ROUND"] = round;
  d["MIC"] = mic;
  d["MIC_ORDER"] = mic_order;
  d["LINE"] = line;
  for (int i = 0; i != 4; i++)
  {
    d[std::string("LINE_") + CORNERS[i]] = to_line[i];
  }
  d["X_OFFSET"] = x_offset;
  d["Y_OFFSET"] = y_offset;
  d["TEMPERATURE"] = temperature;
  d["LED_BRIGHT"] = led_bright;
  d["PAPER_TIME"] = paper_time;
  d["LINK_TO"] = link_to;
  d["TURN_SHOTS"] = turn_shots;
  d["TOGETHER"] = together;
  if ( with_password )
  {
    d["WIFI_PWD"] = wifi_pwd;
    d["LINK_PWD"] = link_pwd;
  }
  std::string out;
  serializeJson(d, out);
  return out;
}
