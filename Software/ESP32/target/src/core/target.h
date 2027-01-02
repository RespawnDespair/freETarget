// The whole target without its hardware: what a button does, what the page sees, what is kept.
// Every function that changes something has also saved it when it returns.
#pragma once
#include "link.h"
#include "mic_watch.h"
#include "recording.h"
#include "settings.h"
#include "store.h"
#include <functional>

struct CardFile { std::string id, json; bool own = false; };

class Target
{
public:
  // first_rev: something else after every start, so a page notices a restart.
  Target(Store&, std::vector<CardFile> cards, uint32_t first_rev, const char* mic = MIC_KY037_NAME);
  void load();
  void storage_missing() { storage_failed_ = true; }                   // shown on the page as a fault

  Session  session;
  Settings settings;
  Link     link;                                                       // with the target next to this one

  std::string act(const std::string& request, int64_t uptime_ms);      // {"ok":true,"rev":N} or {"ok":false,"error":"..."}
  // True: it became a shot. While two targets shoot at the same time, a sound without a position first waits with its recording:
  // it is dropped without a word if the other target placed a shot at that moment.
  using Recorded = std::function<std::string(int64_t at_ms)>;          // makes the line to keep; only called when it is needed
  bool sound(const Verdict&, uint8_t tag, int64_t uptime_ms, const Recorded& = nullptr);
  bool due(int64_t uptime_ms) const;                                   // something was decided afterwards and has to be saved
  bool settle(int64_t uptime_ms, std::string& recording);              // does one of those. True: it became a shot, with this recording
  void tick(int64_t uptime_ms, uint8_t stuck_pins, bool quiet = true, uint8_t dead_pins = 0);      // dead: no signal at all
  std::string linked(const std::string& report, int64_t uptime_ms);    // the second target reports; returns the answer
  void link_answer(const std::string& answer, const std::string& leader, int64_t sent_ms, int64_t uptime_ms);
  std::string fet(const std::string& message);
  std::string last_shot_message(double seconds) const;

  uint32_t rev() const { return own_rev_ + session.rev + link.rev; }
  std::string state() const;
  std::string own_cards() const;                                       // changes when "cards" in the state changes
  std::string add_photo(const std::string& jpeg);                      // {"ok":true,"id":N} or {"ok":false,"error":"..."}
  std::string photo(uint32_t id);                                      // empty: gone
  std::string history(uint32_t before, size_t limit);
  std::vector<uint32_t> recordings() const { return store_.recordings(); }
  std::string recording(uint32_t id);                                  // empty: gone
  std::string mics(uint8_t active_corners, uint32_t restarts, const std::string& last_reset) const;
  int64_t now_ms(int64_t uptime_ms) const;                             // before the time is known: minus the uptime
  bool take_network_change();                                          // name, password or leader changed since the last call

private:
  Store& store_;
  std::vector<CardFile> cards_;
  uint32_t own_rev_, cards_rev_, next_card_ = 1;
  const char* mic_;
  std::string margins_ = "{}";
  MicWatch watch_, test_watch_;
  uint32_t sounds_ = 0, test_sounds_ = 0;
  uint8_t  stuck_ = 0, silent_ = 0, dead_ = 0;                         // corners
  bool     storage_failed_ = false, network_changed_ = false;
  int64_t  clock_ = 0;                                                 // time minus uptime, 0: unknown
  int64_t  test_since_ = 0;
  struct Recent { Verdict v; int64_t uptime; uint16_t shooter, n; uint8_t tag; std::string recording; };      // n 0: still waiting
  std::vector<Recent> recent_;
  Verdict  last_;
  uint16_t last_n_ = 0;

  const CardFile* card_file(const std::string& id) const;
  void set_time(int64_t epoch_ms, int64_t uptime_ms);
  bool save_session();
  bool save_settings();
  void settings_changed(const Settings& before);
  bool add_waiting(const Recent&);
  void obey_link() { session.wait(!link.open()); }
  std::vector<uint32_t> photos_in_use() const;
  const char* change_own_cards(const std::string& what, const std::string& id, const std::string& card);
  const char* finish(Session& before, const std::vector<Shooter>& finished, int64_t now);
};
