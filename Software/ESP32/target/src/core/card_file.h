// Cards made by users. Checked here as well, because anyone on the WiFi can send one.
#pragma once
#include <string>

// The same card with only the known fields and this id. Empty: the card makes no sense.
std::string clean_card(const std::string& json, const std::string& id);
