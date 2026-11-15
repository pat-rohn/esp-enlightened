#pragma once

#include <cstdarg>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <type_traits>

class String
{
public:
  String() = default;
  String(const char *value) : value_(value == nullptr ? "" : value) {}
  String(const std::string &value) : value_(value) {}
  String(char value) : value_(1, value) {}

  template <typename T,
            typename = std::enable_if_t<std::is_arithmetic_v<T> || std::is_enum_v<T>>>
  String(T value) : value_(std::to_string(static_cast<long long>(value)))
  {
  }

  // Arduino's String(double, decimals): fixed notation, rounded.
  String(double value, unsigned int decimals)
  {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", static_cast<int>(decimals), value);
    value_ = buffer;
  }

  const char *c_str() const { return value_.c_str(); }

  // Lets ArduinoJson serialize straight into a String, as it does on the
  // device.
  size_t write(uint8_t c)
  {
    value_ += static_cast<char>(c);
    return 1;
  }
  size_t write(const uint8_t *data, size_t length)
  {
    value_.append(reinterpret_cast<const char *>(data), length);
    return length;
  }

  int indexOf(const char *value) const
  {
    const size_t index = value_.find(value == nullptr ? "" : value);
    return index == std::string::npos ? -1 : static_cast<int>(index);
  }

  // requiresRestart() compares stored strings field by field, so the stub
  // needs real equality rather than falling back to pointer comparison.
  bool operator==(const String &other) const { return value_ == other.value_; }
  bool operator<(const String &other) const { return value_ < other.value_; }
  bool operator!=(const String &other) const { return value_ != other.value_; }

  size_t length() const { return value_.length(); }
  bool startsWith(const String &prefix) const { return value_.rfind(prefix.value_, 0) == 0; }
  bool isEmpty() const { return value_.empty(); }
  int lastIndexOf(char value) const
  {
    const size_t index = value_.find_last_of(value);
    return index == std::string::npos ? -1 : static_cast<int>(index);
  }

  String substring(size_t from, size_t to) const
  {
    if (from >= value_.length())
    {
      return String();
    }
    return String(value_.substr(from, to - from));
  }

  int toInt() const
  {
    return static_cast<int>(std::strtol(value_.c_str(), nullptr, 10));
  }

  bool reserve(size_t size)
  {
    value_.reserve(size);
    return true;
  }

  String &operator+=(const String &other)
  {
    value_ += other.value_;
    return *this;
  }

  friend String operator+(const String &left, const String &right)
  {
    return String(left.value_ + right.value_);
  }

  friend String operator+(const char *left, const String &right)
  {
    return String(std::string(left == nullptr ? "" : left) + right.value_);
  }

  friend bool operator==(const String &left, const String &right)
  {
    return left.value_ == right.value_;
  }

  friend bool operator==(const String &left, const char *right)
  {
    return left.value_ == (right == nullptr ? "" : right);
  }

private:
  std::string value_;
};

class HostSerial
{
public:
  template <typename T>
  void print(const T &)
  {
  }

  template <typename T>
  void println(const T &)
  {
  }

  void println()
  {
  }

  void printf(const char *, ...)
  {
  }
};

inline HostSerial Serial;

inline void delay(unsigned long)
{
}

// Host tests set pin levels here; a pin reads HIGH unless set otherwise.
#define LOW 0
#define HIGH 1
#define INPUT 0
inline std::map<int, int> hostPinLevels;
inline int digitalRead(int pin)
{
  const auto level = hostPinLevels.find(pin);
  return level == hostPinLevels.end() ? HIGH : level->second;
}
inline void pinMode(int, int)
{
}

// Host tests set this to move time forward.
inline unsigned long hostMillis = 0;

inline unsigned long millis()
{
  return hostMillis;
}
