// Two targets side by side. One leads; the other reports to it. In turns: only one listens, and the leader says whose turn it is.
// Together: both listen, and they tell each other when they placed a sound.
// No input or output here. Times are uptime in ms, each target its own.
#pragma once
#include "sounds.h"
#include <cstdint>
#include <string>

class Link
{
public:
  static const int64_t LEASE_MS = 3000;       // so long the second may listen after it asked
  static const int64_t LOST_MS = 5000;        // so long the leader waits before it takes a silent second for gone
  static const int64_t SEEN_MS = 1300;        // the shortest time between a shot and the next turn: people have to see it

  uint32_t rev = 0;                           // rises with every change that the page shows
  int      shots = 1;                         // per turn; on the second: as the leader says
  Sounds   sounds;

  explicit Link(uint32_t first_turn = 1) : turn_(first_turn ? first_turn : 1) {}

  // The second: this is the name of the leader. Empty: it is leaving, and does not listen until it has restarted.
  void follow(const std::string& leader);
  bool follows() const { return role_ == Role::Second; }
  std::string ask(const std::string& name, const std::string& address) const;            // the report to send
  void answer(const std::string& json, const std::string& leader_address, int64_t sent_ms, int64_t now_ms);
  bool allows(const std::string& origin) const;                                          // may a page from there read our answers?

  // The leader.
  std::string report(const std::string& json, const std::string& name, int64_t now_ms);  // returns the answer
  bool give(bool mine);                       // someone taps: whose turn. False: nobody to give it to
  bool forget();                              // alone again. False: the second is still there
  void set_together(bool on);                 // not on the second: it hears that from the leader

  // Both.
  void shot(bool placed, int64_t now_ms);
  void doubt();                               // together: that last shot does not count after all
  void tick(int64_t now_ms, bool quiet);
  bool open() const { return open_; }
  bool together() const { return together_; }
  bool compares() const { return together_ && connected_ && (role_ != Role::Alone); }
  bool open_at(int64_t ms) const { return open_ && ((role_ != Role::Second) || (ms < lease_until_)); }
  std::string json() const;                   // for the page; "null" when alone

private:
  enum class Role : uint8_t { Alone, Leader, Second };
  Role        role_ = Role::Alone;
  std::string name_, address_;                // of the other one
  uint32_t    turn_;                          // number of the present turn
  bool        mine_ = true, open_ = true, connected_ = false, leaving_ = false;
  int         fired_ = 0;
  bool        done_shooting_ = false, placed_ = false;                                   // the last shot of the turn was fired
  int64_t     shot_ms_ = 0;
  int64_t     heard_ms_ = 0;                  // leader: the last report
  uint32_t    given_ = 0;                     // leader: the last turn the second was told it had
  bool        loose_ = false;                 // leader: the second may still be listening
  int64_t     lease_until_ = 0;               // second
  uint32_t    finished_ = 0;                  // second: the last turn it completed
  bool        together_ = false;
  int64_t     green_until_ = 0;               // together: the last shot is shown so long

  void begin(uint32_t turn, bool mine);
  bool wants(int64_t now_ms) const;
  void close_if_needed(int64_t now_ms);
};
