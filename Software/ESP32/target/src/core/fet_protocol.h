// The messages of freETarget, so existing apps understand this target too.
#pragma once
#include "settings.h"
#include <vector>

// Cuts a stream into complete messages: "?" or {...}. Anything else is dropped.
class Framer
{
public:
  std::vector<std::string> feed(const char* data, size_t n);
private:
  std::string part_;
  int  depth_ = 0;
  bool quoted_ = false, escaped_ = false;
};

struct Reply { std::string text; bool changed; };
Reply fet_handle(const std::string& message, Settings&);
bool fet_only_reads(const std::string& message);       // false: handle it while measuring is paused
std::string fet_shot(uint32_t n, double seconds, const Verdict&, const Settings&);
