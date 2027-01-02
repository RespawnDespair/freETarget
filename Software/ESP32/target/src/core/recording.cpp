#include "recording.h"
#include <cstdio>
#include <ctime>

static std::string begin(const char* kind, int64_t at_ms)
{
  char part[32] = "";
  if ( at_ms > 0 )
  {
    time_t seconds = (time_t)(at_ms / 1000);
    strftime(part, sizeof(part), "%Y-%m-%dT%H:%M:%SZ", gmtime(&seconds));
  }
  return std::string("{\"time\":\"") + part + "\",\"kind\":\"" + kind + "\"";
}

std::string recording_json(const Change* changes, size_t n, const std::string& mapping, int64_t at_ms)
{
  std::string out = begin("shot", at_ms) + ",\"before\":0,\"mapping\":\"" + mapping + "\",\"changes\":[";
  char        part[64];
  out.reserve(out.size() + n * 14 + 4);
  for (size_t i = 0; i != n; i++)
  {
    snprintf(part, sizeof(part), "%s[%.2f,%d]", i ? "," : "", (double)changes[i].t_us, changes[i].state);
    out += part;
  }
  return out + "]}";
}

std::string recording_json(const Sample4* wave, size_t n, const std::string& mapping, int64_t at_ms)
{
  static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const int BEFORE = 20 * WAVE_HZ / 1000;        // the recording started this long before the sound that set it off
  Part      p = loudest_part(wave, n);
  std::string out = begin("wave", at_ms) + ",\"mic\":\"INMP441\",\"rate\":" + std::to_string(WAVE_HZ) + ",\"before\":" + std::to_string(BEFORE - (int)p.from) +
                    ",\"mapping\":\"" + mapping + "\",\"wave\":\"";
  const uint8_t* b = (const uint8_t*)(wave + p.from);      // both the ESP32 and the computers of the tests have the low byte first
  size_t         size = p.n * sizeof(Sample4);
  out.reserve(out.size() + (size + 2) / 3 * 4 + 4);
  for (size_t i = 0; i < size; i += 3)
  {
    size_t   left = size - i;
    uint32_t v = b[i] << 16 | (left > 1 ? b[i + 1] << 8 : 0) | (left > 2 ? b[i + 2] : 0);
    out += digits[v >> 18];
    out += digits[v >> 12 & 63];
    out += (left > 1) ? digits[v >> 6 & 63] : '=';
    out += (left > 2) ? digits[v & 63] : '=';
  }
  return out + "\"}";
}
