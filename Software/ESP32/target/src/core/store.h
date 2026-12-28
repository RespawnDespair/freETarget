// Keeps everything through a power cut. Ordinary file functions, so it is tested on a computer.
// Every file ends with a checksum. A new version is written next to the old one and then takes its place.
#pragma once
#include "session.h"

class Store
{
public:
  explicit Store(std::string root, size_t max_history = 500, size_t max_recordings = 50, size_t max_photos = 40);

  // The session has a folder of its own: it is saved at every shot, and the file system then regularly tidies the whole folder.
  bool save_session(const Session&);
  bool load_session(Session&);
  bool save_text(const char* name, const std::string&);
  bool load_text(const char* name, std::string&);           // false: nothing usable, text unchanged

  bool add_history(const std::string& json);
  bool history_full() const { return history_.size() >= max_history_; }
  size_t history_room() const { return history_full() ? 0 : max_history_ - history_.size(); }
  std::vector<uint32_t> history(uint32_t before, size_t limit) const;     // newest first; before 0: from the newest
  bool history_get(uint32_t id, std::string&);
  bool history_delete(uint32_t id);

  bool add_recording(const std::string&);
  std::vector<uint32_t> recordings() const { return recordings_; }        // oldest first
  bool recording_get(uint32_t id, std::string&);

  // Photos of cards. When there are too many, the oldest that is not in `keep` goes. Returns its number, 0: not stored.
  uint32_t add_photo(const std::string& jpeg, uint32_t first, const std::vector<uint32_t>& keep);    // the first one gets first + 1
  bool photo_get(uint32_t id, std::string&);
  bool photo_delete(uint32_t id);

private:
  std::string root_;
  size_t max_history_, max_recordings_, max_photos_;
  std::vector<uint32_t> history_, recordings_, photos_;     // rising
  bool moved_ = false;
  uint32_t next_history_ = 1, next_photo_ = 0;               // 0: there never was one

  std::vector<uint32_t> scan(const char* folder) const;
  std::string path(const char* folder, uint32_t id) const;
};
