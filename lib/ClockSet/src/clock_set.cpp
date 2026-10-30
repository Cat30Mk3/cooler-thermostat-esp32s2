#include "clock_set.h"

#include <stdio.h>
#include <string.h>

#include "config.h"

namespace clockset {
namespace {

// Reads exactly count ASCII digits from s. Returns false on any other character.
bool readDigits(const char* s, int count, int& out) {
  int v = 0;
  for (int i = 0; i < count; ++i) {
    if (s[i] < '0' || s[i] > '9') return false;
    v = v * 10 + (s[i] - '0');
  }
  out = v;
  return true;
}

}  // namespace

bool isLeapYear(int year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int daysInMonth(int year, int month) {
  static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  if (month == 2 && isLeapYear(year)) return 29;
  return kDays[month - 1];
}

bool parseLocal(const char* text, LocalTime& out) {
  if (text == nullptr) return false;
  const size_t len = strlen(text);
  if (len != 16 && len != 19) return false;
  if (text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':') return false;
  if (len == 19 && text[16] != ':') return false;

  LocalTime t{};
  if (!readDigits(text, 4, t.year) || !readDigits(text + 5, 2, t.month) ||
      !readDigits(text + 8, 2, t.day) || !readDigits(text + 11, 2, t.hour) ||
      !readDigits(text + 14, 2, t.minute)) {
    return false;
  }
  if (len == 19 && !readDigits(text + 17, 2, t.second)) return false;

  if (t.year < cfg::kClockMinYear || t.year > cfg::kClockMaxYear) return false;
  if (t.month < 1 || t.month > 12) return false;
  if (t.day < 1 || t.day > daysInMonth(t.year, t.month)) return false;
  if (t.hour > 23 || t.minute > 59 || t.second > 59) return false;

  out = t;
  return true;
}

bool formatLocal(const LocalTime& t, char* buf, size_t cap) {
  const int n = snprintf(buf, cap, "%04d-%02d-%02dT%02d:%02d:%02d", t.year, t.month, t.day,
                         t.hour, t.minute, t.second);
  return n >= 0 && static_cast<size_t>(n) < cap;
}

}  // namespace clockset
