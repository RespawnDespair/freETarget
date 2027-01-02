// All settings, with their freETarget names where those exist. A value out of range is refused.
#pragma once
#include "analysis.h"
#include <string>

#define FIRMWARE_VERSION "0.2.0"

// What the firmware is built for. Settings that were saved without a kind are from the time of the KY-037.
#define MIC_INMP441_NAME "INMP441"
#define MIC_KY037_NAME "KY-037"

struct Settings
{
  std::string name_text = "TARGET", wifi_pwd, mic_order = "ENSW", mic = MIC_KY037_NAME;
  double temperature = 20, x_offset = 0, y_offset = 0;
  double sensor = 260, z_offset = 13, opening = 130;        // the test frame
  bool   round = false;
  double line = 0;                                          // the measuring lines on the frame, from the centre; 0: none
  double to_line[4] = {0, 0, 0, 0};                         // N E S W: front of the microphone to its line, measured; 0: not measured
  int    led_bright = 50, paper_time = 0;                   // for apps; used from stage 3 on
  std::string link_to, link_pwd;                            // the target next to this one that leads; empty: none
  int    turn_shots = 1;                                    // then the target next to it listens
  bool   together = false;                                  // or both listen all the time

  bool use_mic(const std::string& kind);                    // true: it was another kind, so what belongs to the microphones starts again
  bool set(const std::string& key, const std::string& json_value);
  std::string json(bool with_password) const;
  bool parse(const std::string&);                           // false: not JSON; values out of range are skipped
  bool  lines_fit() const;                                  // false: a measured microphone would be far from where it belongs
  bool  same_lines(const Settings&) const;                  // the sizes that lines_fit looks at
  Frame frame() const;
};
