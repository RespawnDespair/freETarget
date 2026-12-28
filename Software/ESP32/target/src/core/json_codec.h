// Session and shots as JSON, for storage and for the page.
#pragma once
#include "session.h"

const char* text(Outcome);
const char* text(Reason);
const char* text(Mode);
const char* text(Error);
const char* text(WeaponType);
bool weapon_type(const char* name, WeaponType&);               // false: unknown

std::string session_json(const Session&);                      // without the mode: that is never restored
bool session_parse(const std::string&, Session&);              // false: unusable, session unchanged. Without weapons (an older file) the list is empty
std::string shooters_json(const Session&);                     // only the list of shooters with their cards
std::string weapons_json(const Session&);
std::string history_json(const Shooter&, const std::string& card_file, const std::string& margins,
                         const Weapon&, double dx, double dy, int64_t ended_ms);
