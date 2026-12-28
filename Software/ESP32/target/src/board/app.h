// The one target, shared by the web server, the apps and the main task.
#pragma once
#include "../core/target.h"

extern Target* target;

// Everything that touches the target goes through one of these.
struct Lock  { Lock(); ~Lock(); };            // look at it, or change it while nobody is listening anyway
struct Pause { Pause(); ~Pause(); Lock lock; bool stopped; };     // measuring stands still: the flash may be used

int64_t uptime_ms();
void app_run();                               // the main task; never returns
uint32_t app_restarts();                      // restarts nobody asked for
const char* app_last_reset();
