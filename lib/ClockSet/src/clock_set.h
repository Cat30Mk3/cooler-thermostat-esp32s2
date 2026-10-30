#pragma once
// Parsing and checking of local date/time text from the Clock page (design 11.5, risk 22).
// Hardware-free so it runs in the native test environment.

#include <stddef.h>

namespace clockset {

struct LocalTime {
  int year;
  int month;   // 1-12
  int day;     // 1-31
  int hour;    // 0-23
  int minute;  // 0-59
  int second;  // 0-59
};

bool isLeapYear(int year);

// Returns 0 for a month outside 1-12.
int daysInMonth(int year, int month);

// Accepts "YYYY-MM-DDTHH:MM" or "YYYY-MM-DDTHH:MM:SS" (the browser datetime-local format).
// Seconds default to 0. Year must be in the configured range (cfg::kClockMinYear to
// cfg::kClockMaxYear). Returns false for any bad or out-of-range field; out is then unchanged.
bool parseLocal(const char* text, LocalTime& out);

// Writes "YYYY-MM-DDTHH:MM:SS". Returns false if buf is too small.
bool formatLocal(const LocalTime& t, char* buf, size_t cap);

}  // namespace clockset
