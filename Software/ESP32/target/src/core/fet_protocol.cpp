#include "fet_protocol.h"
#include "../third_party/ArduinoJson.h"
#include <cstdio>

static const size_t LONGEST = 2048;

std::vector<std::string> Framer::feed(const char* data, size_t n)
{
  std::vector<std::string> out;
  for (size_t i = 0; i != n; i++)
  {
    char c = data[i];
    if ( depth_ == 0 )
    {
      if ( c == '?' )
      {
        out.push_back("?");
      }
      else if ( c == '{' )
      {
        part_ = c;
        depth_ = 1;
        quoted_ = escaped_ = false;
      }
      continue;
    }
    part_ += c;
    if ( quoted_ )
    {
      if ( escaped_ )       escaped_ = false;
      else if ( c == '\\' ) escaped_ = true;
      else if ( c == '"' )  quoted_ = false;
    }
    else if ( c == '"' )    quoted_ = true;
    else if ( c == '{' )    depth_++;
    else if ( (c == '}') && (--depth_ == 0) )
    {
      out.push_back(part_);
      part_.clear();
    }
    if ( part_.size() > LONGEST )
    {
      part_.clear();
      depth_ = 0;
    }
  }
  return out;
}

Reply fet_handle(const std::string& message, Settings& s)
{
  Reply r{"", false};
  if ( message == "?" )
  {
    r.text = s.json(false);
    return r;
  }
  JsonDocument d;
  if ( deserializeJson(d, message) )
  {
    return r;
  }
  bool echo = false, version = false;
  for (JsonPair p : d.as<JsonObject>())
  {
    std::string key = p.key().c_str(), value;
    serializeJson(p.value(), value);
    echo = echo || (key == "ECHO");
    version = version || (key == "VERSION");
    r.changed = s.set(key, value) || r.changed;
  }
  if ( echo )
  {
    r.text = s.json(false);
  }
  else if ( version )
  {
    r.text = "{\"VERSION\":\"" FIRMWARE_VERSION "\"}";
  }
  return r;
}

bool fet_only_reads(const std::string& message)
{
  JsonDocument d;
  if ( (message == "?") || deserializeJson(d, message) )
  {
    return true;
  }
  for (JsonPair p : d.as<JsonObject>())
  {
    if ( (p.key() != "ECHO") && (p.key() != "VERSION") )
    {
      return false;
    }
  }
  return true;
}

std::string fet_shot(uint32_t n, double seconds, const Verdict& v, const Settings& s)
{
  bool hit = (v.outcome == Outcome::Hit) || (v.outcome == Outcome::Corrected);
  char place[48] = "\"x\":0, \"y\":0", out[160];
  if ( hit )
  {
    snprintf(place, sizeof(place), "\"x\":%.2f, \"y\":%.2f", v.x + s.x_offset, v.y + s.y_offset);
  }
  snprintf(out, sizeof(out), "{\"shot\":%lu, \"miss\":%d, \"name\":\"%s\", \"time\":%.2f, %s}", (unsigned long)n, hit ? 0 : 1, s.name_text.c_str(),
           seconds, place);
  return out;
}
