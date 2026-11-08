#pragma once

#include "Arduino.h"

#include <map>
#include <memory>
#include <string>

// In-memory LittleFS for host tests. Files live in hostFiles; a test can make
// writes fail to check that the stored config survives a failed save.
struct HostFsFaults
{
  // Bytes a file opened for writing accepts before writes return 0;
  // -1 means no limit.
  long writeLimit = -1;
  bool failOpenForWrite = false;
  bool failRename = false;
};

inline std::map<std::string, std::string> hostFiles;
inline HostFsFaults hostFsFaults;

class File
{
public:
  File() = default;
  File(const std::string &path, bool writing)
      : state_(std::make_shared<State>())
  {
    state_->path = path;
    state_->writing = writing;
    if (writing)
    {
      hostFiles[path].clear();
    }
    else
    {
      state_->content = hostFiles[path];
    }
  }

  explicit operator bool() const { return state_ != nullptr; }
  bool isDirectory() const { return false; }
  size_t size() const { return state_ == nullptr ? 0 : state_->content.size(); }
  int available() const
  {
    return state_ == nullptr ? 0 : static_cast<int>(state_->content.size() - state_->position);
  }
  int read()
  {
    if (available() <= 0)
    {
      return -1;
    }
    return static_cast<unsigned char>(state_->content[state_->position++]);
  }

  size_t write(uint8_t c) { return write(&c, 1); }
  size_t write(const uint8_t *data, size_t length)
  {
    if (state_ == nullptr || !state_->writing)
    {
      return 0;
    }
    std::string &target = hostFiles[state_->path];
    size_t accepted = length;
    if (hostFsFaults.writeLimit >= 0)
    {
      const size_t room = target.size() >= static_cast<size_t>(hostFsFaults.writeLimit)
                              ? 0
                              : static_cast<size_t>(hostFsFaults.writeLimit) - target.size();
      accepted = length < room ? length : room;
    }
    target.append(reinterpret_cast<const char *>(data), accepted);
    return accepted;
  }
  size_t print(const char *text)
  {
    return write(reinterpret_cast<const uint8_t *>(text), std::string(text).size());
  }
  void close() { state_.reset(); }

private:
  struct State
  {
    std::string path;
    std::string content;
    size_t position = 0;
    bool writing = false;
  };
  std::shared_ptr<State> state_;
};

namespace fs
{
  class FS
  {
  public:
    File open(const char *path, const char *mode)
    {
      const bool writing = std::string(mode) == "w";
      if (writing && hostFsFaults.failOpenForWrite)
      {
        return File();
      }
      if (!writing && hostFiles.count(path) == 0)
      {
        return File();
      }
      return File(path, writing);
    }
    bool exists(const char *path) { return hostFiles.count(path) > 0; }
    bool remove(const char *path) { return hostFiles.erase(path) > 0; }
    bool rename(const char *from, const char *to)
    {
      if (hostFsFaults.failRename || hostFiles.count(from) == 0)
      {
        return false;
      }
      hostFiles[to] = hostFiles[from];
      hostFiles.erase(from);
      return true;
    }
  };
}

class LittleFSClass : public fs::FS
{
public:
  bool begin(bool = false) { return true; }
};

inline LittleFSClass LittleFS;
