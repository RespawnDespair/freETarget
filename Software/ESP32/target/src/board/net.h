// The target's own WiFi (or, in a --home build, the network in wifi_test.h).
#pragma once
#include "../core/settings.h"

void net_begin(const Settings&);
void net_change(const Settings&);     // new name or password
