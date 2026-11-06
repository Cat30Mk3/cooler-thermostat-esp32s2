#pragma once
// Converts between the DS3231 (UTC, design 10.1) and the local wall time the user sees.
// The running zone is passed in, so a staged but unapplied zone is never used.

#include <RTClib.h>

#include "timezone.h"

namespace local_time {

// Local calendar fields for a UTC clock reading.
inline tzone::Civil toLocal(const DateTime& utc, const tzone::Parsed& zone) {
  return tzone::utcToLocal(static_cast<int64_t>(utc.unixtime()), zone);
}

// As above, and dst reports whether daylight time is in effect at that instant.
inline tzone::Civil toLocal(const DateTime& utc, const tzone::Parsed& zone, bool& dst) {
  return tzone::utcToLocal(static_cast<int64_t>(utc.unixtime()), zone, &dst);
}

// UTC clock value for local fields. Returns false in a spring-forward gap, where the local time
// does not exist. A fall-back repeat maps to its first (daylight) occurrence.
inline bool fromLocal(const tzone::Civil& local, const tzone::Parsed& zone, DateTime& utc) {
  int64_t utcS = 0;
  if (tzone::localToUtc(local, zone, utcS) == tzone::LocalResult::kGap) return false;
  utc = DateTime(static_cast<uint32_t>(utcS));
  return true;
}

}  // namespace local_time
