#include "card_file.h"
#include "../third_party/ArduinoJson.h"
#include <cmath>
#include <set>

static bool size(JsonVariantConst v, double low, double high, double& out)
{
  out = v.is<double>() ? std::round(v.as<double>() * 100) / 100 : NAN;
  return std::isfinite(out) && (out >= low) && (out <= high);
}

static bool good_name(const std::string& s)
{
  size_t characters = 0;
  for (unsigned char c : s)
  {
    characters += (c & 0xC0) != 0x80;       // not a continuation byte of UTF-8
    if ( c < ' ' )
    {
      return false;
    }
  }
  return (characters >= 1) && (characters <= 40);
}

static bool copy_target(JsonObjectConst from, JsonObject to)
{
  double v;
  for (const char* k : {"x", "y"})
  {
    if ( !size(from[k], -500, 500, v) )
    {
      return false;
    }
    to[k] = v;
  }
  for (const char* k : {"black", "white"})          // only for the drawing
  {
    if ( !from[k].isNull() )
    {
      if ( !size(from[k], 0, 1000, v) )
      {
        return false;
      }
      to[k] = v;
    }
  }
  if ( !from["outline"].isNull() )                  // a figure: x and y of each corner in turn
  {
    JsonArrayConst outline = from["outline"];
    int            points = from["points"].is<int>() ? from["points"].as<int>() : 0;
    if ( (points < 1) || (points > 100) || (outline.size() < 6) || (outline.size() > 64) || (outline.size() % 2) )
    {
      return false;
    }
    to["points"] = points;
    for (JsonVariantConst p : outline)
    {
      if ( !size(p, -1000, 1000, v) )
      {
        return false;
      }
      to["outline"].add(std::round(v * 10) / 10);
    }
    return true;
  }
  JsonArrayConst rings = from["rings"];
  std::set<int>  seen;
  if ( (rings.size() < 1) || (rings.size() > 20) )
  {
    return false;
  }
  for (JsonObjectConst r : rings)
  {
    int points = r["points"].is<int>() ? r["points"].as<int>() : 0;
    if ( (points < 1) || (points > 100) || !seen.insert(points).second || !size(r["diameter"], 0.1, 1000, v) )
    {
      return false;
    }
    JsonObject ring = to["rings"].add<JsonObject>();
    ring["points"] = points;
    ring["diameter"] = v;
  }
  return true;
}

std::string clean_card(const std::string& json, const std::string& id)
{
  JsonDocument in, out;
  if ( deserializeJson(in, json) || !in.is<JsonObject>() || (in["format"] != 1) )
  {
    return "";
  }
  out["format"] = 1;
  out["id"] = id;
  for (const char* lang : {"en", "nl"})
  {
    std::string name = in["name"][lang] | "";
    if ( !good_name(name) )
    {
      return "";
    }
    out["name"][lang] = name;
  }
  double v;
  for (const char* k : {"width", "height"})
  {
    if ( !size(in[k], 10, 1000, v) )
    {
      return "";
    }
    out[k] = v;
  }
  if ( in["photo"].is<uint32_t>() && (in["photo"].as<uint32_t>() > 0) )       // the number of a photo on this target
  {
    out["photo"] = in["photo"].as<uint32_t>();
  }
  JsonArrayConst targets = in["targets"];
  if ( (targets.size() < 1) || (targets.size() > 20) )
  {
    return "";
  }
  for (JsonObjectConst t : targets)
  {
    if ( !copy_target(t, out["targets"].add<JsonObject>()) )
    {
      return "";
    }
  }
  std::string text;
  serializeJson(out, text);
  return text;
}
