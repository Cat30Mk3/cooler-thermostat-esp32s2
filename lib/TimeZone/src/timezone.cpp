#include "timezone.h"

#include "config.h"

namespace tzone {
namespace {

// Zone table (design 10.1.1). Append-only: indices are stored in NVS, so never reorder.
// Corrections edit the POSIX text in place; retired zones keep their slot. See design 10.1.5.
// Abbreviations encode the offset: CST6 is UTC-6 year-round, EST5EDT is seasonal.
const Zone kZones[] = {
    {"UTC", "UTC0"},
    {"Newfoundland", "NST3:30NDT2:30,M3.2.0,M11.1.0"},
    {"Atlantic", "AST4ADT,M3.2.0,M11.1.0"},
    {"Eastern", "EST5EDT,M3.2.0,M11.1.0"},
    {"Central Manitoba/NW Ontario", "CDT5"},
    {"Central Saskatchewan", "CST6"},
    {"Mountain Alberta/NWT", "MDT6"},
    {"Pacific BC/Yukon", "MDT7"},
};
constexpr size_t kZoneCount = sizeof(kZones) / sizeof(kZones[0]);
static_assert(kZoneCount == static_cast<size_t>(cfg::kTzIndexMax) + 1,
              "zone table size must match cfg::kTzIndexMax + 1");

constexpr size_t kAbbrevCap = 8;

bool isLetter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

// Reads a zone name at p: letters, or <...> for names with other characters. Advances p.
bool copyName(const char*& p, char* out, size_t cap) {
  size_t n = 0;
  const bool bracketed = (*p == '<');
  if (bracketed) ++p;
  while (*p != '\0' && (bracketed ? *p != '>' : isLetter(*p))) {
    if (n + 1 >= cap) return false;
    out[n++] = *p++;
  }
  if (bracketed) {
    if (*p != '>') return false;
    ++p;
  }
  out[n] = '\0';
  return n > 0;
}

int64_t floorDiv(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
  return q;
}

int64_t floorMod(int64_t a, int64_t b) { return a - floorDiv(a, b) * b; }

int64_t daysInMonth(int year, int month) {
  const int nextYear = (month == 12) ? year + 1 : year;
  const int nextMonth = (month == 12) ? 1 : month + 1;
  return daysFromCivil(nextYear, nextMonth, 1) - daysFromCivil(year, month, 1);
}

int yearOf(int64_t utcSeconds) {
  int y = 0, m = 0, d = 0;
  civilFromDays(floorDiv(utcSeconds, 86400), y, m, d);
  return y;
}

// Local wall-clock seconds (as if UTC) of a rule's change in the given year.
int64_t ruleLocalSeconds(int year, const Rule& r) {
  const int64_t first = daysFromCivil(year, r.month, 1);
  const int64_t dow1 = floorMod(first + 4, 7);  // 1970-01-01 was a Thursday (4)
  int64_t day = 1 + floorMod(static_cast<int64_t>(r.weekday) - dow1, 7);
  day += (r.week - 1) * 7;
  const int64_t dim = daysInMonth(year, r.month);
  while (day > dim) day -= 7;
  return (first + day - 1) * 86400 + r.timeS;
}

// True while DST is in effect at the UTC instant. Start is in standard local time and end is in
// daylight local time, so each transition is converted with the offset in force before it.
bool inDst(int64_t utc, const Parsed& z) {
  if (!z.hasDst) return false;
  const int y = yearOf(utc + z.stdOffsetS);
  const int64_t startUtc = ruleLocalSeconds(y, z.start) - z.stdOffsetS;
  const int64_t endUtc = ruleLocalSeconds(y, z.end) - z.dstOffsetS;
  if (startUtc < endUtc) return utc >= startUtc && utc < endUtc;  // northern hemisphere
  return !(utc >= endUtc && utc < startUtc);                      // southern hemisphere
}

bool isAlpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Reads between minDigits and maxDigits decimal digits.
bool parseDigits(const char*& p, int minDigits, int maxDigits, int& out) {
  int n = 0;
  int v = 0;
  while (isDigit(*p) && n < maxDigits) {
    v = v * 10 + (*p - '0');
    ++p;
    ++n;
  }
  if (n < minDigits) return false;
  out = v;
  return true;
}

// Zone abbreviation: at least three letters, no angle-bracket form.
bool parseName(const char*& p) {
  int n = 0;
  while (isAlpha(*p)) {
    ++p;
    ++n;
  }
  return n >= 3;
}

// [+-]hh[:mm[:ss]] as seconds. The sign is kept as written; POSIX offsets are inverted by the caller.
bool parseTime(const char*& p, int32_t& secs) {
  int sign = 1;
  if (*p == '+' || *p == '-') {
    if (*p == '-') sign = -1;
    ++p;
  }
  int h = 0;
  if (!parseDigits(p, 1, 3, h)) return false;
  int64_t total = static_cast<int64_t>(h) * 3600;
  if (*p == ':') {
    ++p;
    int m = 0;
    if (!parseDigits(p, 1, 2, m) || m > 59) return false;
    total += m * 60;
    if (*p == ':') {
      ++p;
      int s = 0;
      if (!parseDigits(p, 1, 2, s) || s > 59) return false;
      total += s;
    }
  }
  secs = static_cast<int32_t>(sign * total);
  return true;
}

// Mm.w.d[/time]
bool parseRule(const char*& p, Rule& r) {
  if (*p != 'M') return false;
  ++p;
  int m = 0, w = 0, d = 0;
  if (!parseDigits(p, 1, 2, m)) return false;
  if (*p++ != '.') return false;
  if (!parseDigits(p, 1, 1, w)) return false;
  if (*p++ != '.') return false;
  if (!parseDigits(p, 1, 1, d)) return false;
  if (m < 1 || m > 12 || w < 1 || w > 5 || d > 6) return false;
  r.month = static_cast<uint8_t>(m);
  r.week = static_cast<uint8_t>(w);
  r.weekday = static_cast<uint8_t>(d);
  r.timeS = 7200;
  if (*p == '/') {
    ++p;
    if (!parseTime(p, r.timeS)) return false;
  }
  return true;
}

Parsed utcParsed() {
  Parsed r{};
  r.valid = false;
  r.hasDst = false;
  r.stdOffsetS = 0;
  r.dstOffsetS = 0;
  return r;
}

}  // namespace

size_t zoneCount() { return kZoneCount; }

const Zone* zoneAt(size_t index) { return index < kZoneCount ? &kZones[index] : nullptr; }

bool abbreviation(size_t index, bool dst, char* out, size_t cap) {
  const Zone* z = zoneAt(index);
  if (z == nullptr || out == nullptr) return false;
  const char* p = z->posix;
  char stdName[kAbbrevCap] = {};
  char dstName[kAbbrevCap] = {};
  if (!copyName(p, stdName, sizeof stdName)) return false;
  while (*p == '+' || *p == '-' || *p == ':' || (*p >= '0' && *p <= '9')) ++p;
  bool useDst = false;
  if (dst && (*p == '<' || isLetter(*p))) {
    if (!copyName(p, dstName, sizeof dstName)) return false;
    useDst = true;
  }
  const char* chosen = useDst ? dstName : stdName;
  size_t n = 0;
  while (chosen[n] != '\0') ++n;
  if (n + 1 > cap) return false;
  for (size_t i = 0; i <= n; ++i) out[i] = chosen[i];
  return true;
}

Parsed parse(const char* posix) {
  Parsed r = utcParsed();
  if (posix == nullptr) return r;
  const char* p = posix;

  if (!parseName(p)) return r;
  int32_t off = 0;
  if (!parseTime(p, off) || off > 86400 || off < -86400) return r;
  r.stdOffsetS = -off;

  if (*p == '\0') {
    r.valid = true;  // fixed zone, e.g. "CST6"
    return r;
  }

  if (!parseName(p)) return r;
  r.hasDst = true;
  if (*p == ',' || *p == '\0') {
    r.dstOffsetS = r.stdOffsetS + 3600;  // POSIX default: DST is one hour ahead
  } else {
    if (!parseTime(p, off) || off > 86400 || off < -86400) return r;
    r.dstOffsetS = -off;
  }

  if (*p != ',') return r;  // rules are required; POSIX defaults are not supported
  ++p;
  if (!parseRule(p, r.start)) return r;
  if (*p != ',') return r;
  ++p;
  if (!parseRule(p, r.end)) return r;
  if (*p != '\0') return r;  // trailing text

  r.valid = true;
  return r;
}

Parsed load(size_t index) {
  const Zone* z = zoneAt(index);
  if (z == nullptr) return utcParsed();
  Parsed r = parse(z->posix);
  return r.valid ? r : utcParsed();
}

int64_t daysFromCivil(int year, int month, int day) {
  const int64_t y = static_cast<int64_t>(year) - (month <= 2 ? 1 : 0);
  const int64_t era = floorDiv(y, 400);
  const int64_t yoe = y - era * 400;
  const int64_t mp = (month > 2) ? month - 3 : month + 9;
  const int64_t doy = (153 * mp + 2) / 5 + day - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

void civilFromDays(int64_t days, int& year, int& month, int& day) {
  const int64_t z = days + 719468;
  const int64_t era = floorDiv(z, 146097);
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(yoe + era * 400 + (month <= 2 ? 1 : 0));
}

int64_t civilToEpochNaive(const Civil& c) {
  return daysFromCivil(c.year, c.month, c.day) * 86400 + c.hour * 3600 + c.minute * 60 + c.second;
}

Civil epochToCivilNaive(int64_t seconds) {
  const int64_t days = floorDiv(seconds, 86400);
  const int64_t rem = seconds - days * 86400;
  Civil c{};
  civilFromDays(days, c.year, c.month, c.day);
  c.hour = static_cast<int>(rem / 3600);
  c.minute = static_cast<int>((rem % 3600) / 60);
  c.second = static_cast<int>(rem % 60);
  return c;
}

Civil utcToLocal(int64_t utc, const Parsed& z, bool* dst) {
  const bool d = inDst(utc, z);
  if (dst != nullptr) *dst = d;
  return epochToCivilNaive(utc + (d ? z.dstOffsetS : z.stdOffsetS));
}

LocalResult localToUtc(const Civil& local, const Parsed& z, int64_t& utc) {
  const int64_t naive = civilToEpochNaive(local);

  // A candidate is valid only if converting it back gives the same wall time. A time in the
  // spring gap fails both candidates; a time in the fall repeat passes both.
  auto matches = [&](int64_t candidate) {
    return civilToEpochNaive(utcToLocal(candidate, z)) == naive;
  };

  const int64_t standardCandidate = naive - z.stdOffsetS;
  const bool standardOk = matches(standardCandidate);
  const int64_t daylightCandidate = naive - z.dstOffsetS;
  const bool daylightOk = z.hasDst && daylightCandidate != standardCandidate && matches(daylightCandidate);

  if (standardOk && daylightOk) {
    utc = daylightCandidate < standardCandidate ? daylightCandidate : standardCandidate;
    return LocalResult::kRepeated;
  }
  if (standardOk) {
    utc = standardCandidate;
    return LocalResult::kOk;
  }
  if (daylightOk) {
    utc = daylightCandidate;
    return LocalResult::kOk;
  }
  return LocalResult::kGap;
}

int64_t localDayIndex(int64_t utc, const Parsed& z) {
  const Civil c = utcToLocal(utc, z);
  return daysFromCivil(c.year, c.month, c.day);
}

}  // namespace tzone
