#pragma once
// Time zones for the cooler clock (design 10.1). The DS3231 holds UTC; local time is UTC plus
// the zone offset, using one POSIX TZ rule per zone from the table in timezone.cpp. Pure logic,
// no hardware or Arduino calls. Adding or correcting a zone is a table edit (design 10.1.5).

#include <cstddef>
#include <cstdint>

namespace tzone {

struct Zone {
  const char* label;  // shown on the Clock page
  const char* posix;  // POSIX TZ rule, e.g. "EST5EDT,M3.2.0,M11.1.0" or "CST6" (fixed)
};

// Number of zones in the table. Must equal cfg::kTzIndexMax + 1 (checked at compile time).
size_t zoneCount();

// Zone at index, or nullptr when index is out of range.
const Zone* zoneAt(size_t index);

// Zone name in effect, e.g. "EST" or "EDT" for Eastern (dst picks the daylight name; fixed zones
// always give their one name). Writes a NUL-terminated name to out. False if the index is out of
// range or the name does not fit in cap.
bool abbreviation(size_t index, bool dst, char* out, size_t cap);

// Mm.w.d rule for a DST change. timeS is the local change time in seconds after midnight.
struct Rule {
  uint8_t month;    // 1-12
  uint8_t week;     // 1-5 (5 is the last weekday of the month)
  uint8_t weekday;  // 0 = Sunday
  int32_t timeS;    // default 7200 (02:00)
};

struct Parsed {
  bool valid;             // false: the rule did not parse, so the zone is UTC (see load)
  bool hasDst;
  int32_t stdOffsetS;     // seconds east of UTC (UTC+ positive)
  int32_t dstOffsetS;     // seconds east of UTC, used only when hasDst
  Rule start;             // DST begins, local standard time
  Rule end;               // DST ends, local daylight time
};

// Parses a POSIX TZ rule. Only Mm.w.d rules are accepted; Julian forms are rejected.
// Returns valid=false for anything else.
Parsed parse(const char* posix);

// The zone at index, parsed. An out-of-range index or a rule that does not parse gives UTC
// with valid=false, so the clock keeps running and the page can show a warning.
Parsed load(size_t index);

// Calendar fields. Local fields are wall-clock values in the zone.
struct Civil {
  int year;
  int month;   // 1-12
  int day;     // 1-31
  int hour;    // 0-23
  int minute;  // 0-59
  int second;  // 0-59
};

// Days since 1970-01-01 (proleptic Gregorian), and the reverse.
int64_t daysFromCivil(int year, int month, int day);
void civilFromDays(int64_t days, int& year, int& month, int& day);

// Local wall time to UTC epoch seconds, and back.
int64_t civilToEpochNaive(const Civil& c);
Civil epochToCivilNaive(int64_t seconds);

// UTC epoch seconds to local calendar fields. dst (optional) reports the DST flag.
Civil utcToLocal(int64_t utc, const Parsed& z, bool* dst = nullptr);

enum class LocalResult {
  kOk,        // exactly one UTC instant
  kRepeated,  // fall-back repeat: utc is the first occurrence (the earlier, DST one)
  kGap,       // spring-forward gap: the time does not exist; utc is not set
};

// Local wall time to UTC. On kOk or kRepeated, utc is set. On kGap it is not.
LocalResult localToUtc(const Civil& local, const Parsed& z, int64_t& utc);

// Local calendar day for a UTC instant, as days since 1970-01-01. Used for energy days, so a
// 23 h or 25 h local day is still one day (N3-17, N3-18).
int64_t localDayIndex(int64_t utc, const Parsed& z);

}  // namespace tzone
