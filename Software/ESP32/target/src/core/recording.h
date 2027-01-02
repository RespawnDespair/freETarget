// One shot as it was measured, as a line of text to keep: to look into a strange one afterwards.
#pragma once
#include "waves.h"
#include <string>

std::string recording_json(const Change*, size_t n, const std::string& mapping, int64_t at_ms);      // raw pins
std::string recording_json(const Sample4*, size_t n, const std::string& mapping, int64_t at_ms);     // the loudest part, raw inputs, base64
