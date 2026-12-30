// All settings, with their freETarget names where those exist. A value out of range is refused.
#pragma once
#include "analysis.h"
#include <string>

#define FIRMWARE_VERSION "0.1.0"

struct Settings
{
  std::string name_text = "TARGET", wifi_pwd, mic_order = "ENSW";
  double temperature = 20, x_offset = 0, y_offset = 0;
  double sensor = 260, z_offset = 13, opening = 130;        // the test frame
  bool   round = false;
  int    led_bright = 50, paper_time = 0;                   // for apps; used from stage 3 on
  std::string link_to, link_pwd;                            // the target next to this one that leads; empty: none
  int    turn_shots = 1;                                    // then the target next to it listens
  bool   together = false;                                  // or both listen all the time

  bool set(const std::string& key, const std::string& json_value);
  std::string json(bool with_password) const;
  bool parse(const std::string&);                           // false: not JSON; values out of range are skipped
  Frame frame() const { return {(float)sensor, (float)z_offset, (float)opening, round}; }
};
