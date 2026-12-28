// Session and shots as JSON, for storage and for the page.
#pragma once
#include "session.h"

const char* text(Outcome);
const char* text(Reason);
const char* text(Mode);
const char* text(Error);

std::string session_json(const Session&);                      // without the mode: that is never restored
bool session_parse(const std::string&, Session&);              // false: unusable, session unchanged
std::string shooters_json(const Session&);                     // only the list of shooters with their cards
std::string history_json(const Shooter&, const std::string& card_file, const std::string& margins,
                         double calibre, double dx, double dy, int64_t ended_ms);
