// Existing freETarget apps, over TCP port 1090 and USB serial.
#pragma once
#include <string>

void fet_link_begin();
void fet_link_poll();
void fet_link_send(const std::string& message);
