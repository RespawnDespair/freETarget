#include "store.h"
#include "json_codec.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

static uint32_t crc32(const std::string& s)
{
  uint32_t crc = 0xFFFFFFFF;
  for (unsigned char c : s)
  {
    crc ^= c;
    for (int i = 0; i != 8; i++)
    {
      crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
    }
  }
  return ~crc;
}

static const size_t TAIL = 10;        // "\n" + 8 digits + "\n"

static bool write_file(const std::string& path, const std::string& text)
{
  char tail[TAIL + 1];
  snprintf(tail, sizeof(tail), "\n%08lx\n", (unsigned long)crc32(text));
  FILE* f = fopen(path.c_str(), "wb");
  if ( !f )
  {
    return false;
  }
  bool ok = (fwrite(text.data(), 1, text.size(), f) == text.size()) && (fwrite(tail, 1, TAIL, f) == TAIL);
  ok = (fflush(f) == 0) && ok;
  ok = (fsync(fileno(f)) == 0) && ok;
  return (fclose(f) == 0) && ok;
}

static bool read_file(const std::string& path, std::string& text)
{
  FILE* f = fopen(path.c_str(), "rb");
  if ( !f )
  {
    return false;
  }
  std::string all;
  char        part[512];
  size_t      n;
  while ( (n = fread(part, 1, sizeof(part), f)) > 0 )
  {
    all.append(part, n);
  }
  fclose(f);
  if ( all.size() < TAIL )
  {
    return false;
  }
  std::string body = all.substr(0, all.size() - TAIL);
  char        tail[TAIL + 1];
  snprintf(tail, sizeof(tail), "\n%08lx\n", (unsigned long)crc32(body));
  if ( all.compare(all.size() - TAIL, TAIL, tail) != 0 )
  {
    return false;
  }
  text = body;
  return true;
}

Store::Store(std::string root, size_t max_history, size_t max_recordings, size_t max_photos)
  : root_(std::move(root)), max_history_(max_history), max_recordings_(max_recordings), max_photos_(max_photos)
{
  mkdir((root_ + "/now").c_str(), 0755);
  mkdir((root_ + "/cards").c_str(), 0755);
  mkdir((root_ + "/shots").c_str(), 0755);
  mkdir((root_ + "/photos").c_str(), 0755);
  history_ = scan("cards");
  photos_ = scan("photos");
  recordings_ = scan("shots");
  std::string next;
  if ( load_text("next", next) )
  {
    next_history_ = (uint32_t)strtoul(next.c_str(), nullptr, 10);
  }
  if ( load_text("next_photo", next) )
  {
    next_photo_ = (uint32_t)strtoul(next.c_str(), nullptr, 10);
  }
  if ( !photos_.empty() )
  {
    next_photo_ = std::max(next_photo_, photos_.back() + 1);
  }
  if ( !history_.empty() )
  {
    next_history_ = std::max(next_history_, history_.back() + 1);
  }
}

std::vector<uint32_t> Store::scan(const char* folder) const
{
  std::vector<uint32_t> ids;
  if ( DIR* d = opendir((root_ + "/" + folder).c_str()) )
  {
    while ( dirent* e = readdir(d) )
    {
      uint32_t id = (uint32_t)strtoul(e->d_name, nullptr, 10);
      if ( id )
      {
        ids.push_back(id);
      }
    }
    closedir(d);
  }
  std::sort(ids.begin(), ids.end());
  return ids;
}

std::string Store::path(const char* folder, uint32_t id) const
{
  char name[16];
  snprintf(name, sizeof(name), "/%08lu", (unsigned long)id);
  return root_ + "/" + folder + name;
}

bool Store::save_text(const char* name, const std::string& text)
{
  std::string file = root_ + "/" + name;
  if ( !write_file(file + ".tmp", text) )
  {
    return false;
  }
  rename(file.c_str(), (file + ".bak").c_str());            // fails the first time: there is no old one yet
  return rename((file + ".tmp").c_str(), file.c_str()) == 0;
}

bool Store::load_text(const char* name, std::string& text)
{
  std::string file = root_ + "/" + name;
  return read_file(file, text) || read_file(file + ".tmp", text) || read_file(file + ".bak", text);
}

bool Store::save_session(const Session& s)
{
  std::string text = session_json(s);
  if ( text.empty() || !save_text("now/session.json", text) )
  {
    return false;
  }
  if ( !moved_ )                                            // earlier versions kept it next to the settings
  {
    for (const char* end : {".bak", ".tmp", ""})
    {
      unlink((root_ + "/session.json" + end).c_str());
    }
    moved_ = true;
  }
  return true;
}

bool Store::load_session(Session& s)
{
  std::string text;
  return (load_text("now/session.json", text) || load_text("session.json", text)) && session_parse(text, s);
}

bool Store::add_history(const std::string& json)
{
  std::string fresh = root_ + "/card.tmp";      // first complete, then in its place
  if ( history_full() || json.empty() || !write_file(fresh, json) || (rename(fresh.c_str(), path("cards", next_history_).c_str()) != 0) )
  {
    return false;
  }
  history_.push_back(next_history_++);
  return save_text("next", std::to_string(next_history_));
}

std::vector<uint32_t> Store::history(uint32_t before, size_t limit) const
{
  std::vector<uint32_t> out;
  for (auto i = history_.rbegin(); (i != history_.rend()) && (out.size() < limit); ++i)
  {
    if ( (before == 0) || (*i < before) )
    {
      out.push_back(*i);
    }
  }
  return out;
}

bool Store::history_get(uint32_t id, std::string& text)
{
  return read_file(path("cards", id), text);
}

bool Store::history_delete(uint32_t id)
{
  auto i = std::find(history_.begin(), history_.end(), id);
  if ( (i == history_.end()) || (unlink(path("cards", id).c_str()) != 0) )
  {
    return false;
  }
  history_.erase(i);
  return true;
}

bool Store::add_recording(const std::string& text)
{
  uint32_t id = recordings_.empty() ? 1 : recordings_.back() + 1;
  while ( recordings_.size() >= max_recordings_ )
  {
    unlink(path("shots", recordings_.front()).c_str());
    recordings_.erase(recordings_.begin());
  }
  if ( !write_file(path("shots", id), text) )
  {
    return false;
  }
  recordings_.push_back(id);
  return true;
}

bool Store::recording_get(uint32_t id, std::string& text)
{
  return read_file(path("shots", id), text);
}

uint32_t Store::add_photo(const std::string& jpeg, uint32_t first, const std::vector<uint32_t>& keep)
{
  uint32_t id = next_photo_ ? next_photo_ : first + 1;
  while ( photos_.size() >= max_photos_ )
  {
    auto old = std::find_if(photos_.begin(), photos_.end(), [&](uint32_t p) { return std::find(keep.begin(), keep.end(), p) == keep.end(); });
    if ( old == photos_.end() )
    {
      return 0;
    }
    unlink(path("photos", *old).c_str());
    photos_.erase(old);
  }
  if ( !save_text("next_photo", std::to_string(id + 1)) || !write_file(path("photos", id), jpeg) )
  {
    unlink(path("photos", id).c_str());
    return 0;
  }
  photos_.push_back(id);
  next_photo_ = id + 1;
  return id;
}

bool Store::photo_get(uint32_t id, std::string& jpeg)
{
  return std::binary_search(photos_.begin(), photos_.end(), id) && read_file(path("photos", id), jpeg);
}

bool Store::photo_delete(uint32_t id)
{
  auto i = std::find(photos_.begin(), photos_.end(), id);
  if ( (i == photos_.end()) || (unlink(path("photos", id).c_str()) != 0) )
  {
    return false;
  }
  photos_.erase(i);
  return true;
}
