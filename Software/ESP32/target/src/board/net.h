// The target's own WiFi (or, in a --home build, the network in wifi_test.h).
#pragma once
#include "../core/settings.h"

void net_begin(const Settings&);
void net_change(const Settings&);     // new name or password; restarts when it has to follow another target, or no longer

// Only when it follows another target; called often from its own task.
bool net_joined();                    // on the network of the leader. When that takes long, its own hotspot opens too
bool net_leader(std::string& address);        // for example 192.168.10.9 or 192.168.0.17:8080. False: not found. May take 3 s
void net_leader_lost();               // look for its address again
