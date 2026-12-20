#include "log_record.h"

#include <stdio.h>
#include <string.h>

namespace logrec {

namespace {

void putU16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>(v >> 8);
}

void putU32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>(v >> 24);
}

uint16_t getU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t getU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

uint16_t crc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                                 : static_cast<uint16_t>(crc << 1);
        }
    }
    return crc;
}

size_t batchLength(uint8_t count, uint8_t version) {
    if (count < 1 || count > kMaxSamples) {
        return 0;
    }
    size_t sampleBytes = 0;
    if (version == kVersion) {
        sampleBytes = kSampleBytes;
    } else if (version == kVersionV1) {
        sampleBytes = kSampleBytesV1;
    } else {
        return 0;
    }
    return kHeaderBytes + static_cast<size_t>(count) * sampleBytes + kCrcBytes;
}

size_t encodeBatch(uint32_t firstEpoch, const Sample* samples, uint8_t count,
                   uint8_t* out, size_t outCap) {
    const size_t total = batchLength(count, kVersion);
    if (total == 0 || samples == nullptr || out == nullptr || outCap < total) {
        return 0;
    }

    out[0] = kMagic0;
    out[1] = kMagic1;
    out[2] = kVersion;
    putU32(out + 3, firstEpoch);
    out[7] = count;

    uint8_t* p = out + kHeaderBytes;
    for (uint8_t i = 0; i < count; ++i) {
        const Sample& s = samples[i];
        putU16(p + 0, s.flags);
        putU16(p + 2, static_cast<uint16_t>(s.tempCentiC));
        putU16(p + 4, s.milliVolts);
        putU16(p + 6, static_cast<uint16_t>(s.milliAmps));
        putU16(p + 8, s.deciWatts);
        p[10] = s.onSeconds;
        putU16(p + 11, static_cast<uint16_t>(s.minCentiC));
        putU16(p + 13, static_cast<uint16_t>(s.maxCentiC));
        p += kSampleBytes;
    }

    const size_t bodyLen = total - kCrcBytes;
    putU16(out + bodyLen, crc16(out, bodyLen));
    return total;
}

size_t decodeBatch(const uint8_t* in, size_t len, uint32_t& firstEpoch,
                   Sample* samples, uint8_t& count) {
    if (in == nullptr || samples == nullptr || len < kHeaderBytes + kCrcBytes) {
        return 0;
    }
    if (in[0] != kMagic0 || in[1] != kMagic1) {
        return 0;
    }
    const uint8_t version = in[2];

    const uint8_t n = in[7];
    const size_t total = batchLength(n, version);
    if (total == 0 || total > len) {
        return 0;
    }

    const size_t bodyLen = total - kCrcBytes;
    if (crc16(in, bodyLen) != getU16(in + bodyLen)) {
        return 0;
    }

    firstEpoch = getU32(in + 3);
    count = n;
    const uint8_t* p = in + kHeaderBytes;
    for (uint8_t i = 0; i < n; ++i) {
        Sample& s = samples[i];
        s.flags = getU16(p + 0);
        s.tempCentiC = static_cast<int16_t>(getU16(p + 2));
        s.milliVolts = getU16(p + 4);
        s.milliAmps = static_cast<int16_t>(getU16(p + 6));
        s.deciWatts = getU16(p + 8);
        s.onSeconds = p[10];
        if (version == kVersion) {
            s.minCentiC = static_cast<int16_t>(getU16(p + 11));
            s.maxCentiC = static_cast<int16_t>(getU16(p + 13));
            p += kSampleBytes;
        } else {
            s.minCentiC = kSetpointAbsent;
            s.maxCentiC = kSetpointAbsent;
            p += kSampleBytesV1;
        }
    }
    return total;
}


size_t lastGoodEnd(const uint8_t* data, size_t len) {
    if (data == nullptr) {
        return 0;
    }
    Sample scratch[kMaxSamples];
    size_t offset = 0;
    while (offset < len) {
        uint32_t epoch = 0;
        uint8_t count = 0;
        const size_t n = decodeBatch(data + offset, len - offset, epoch, scratch, count);
        if (n == 0) {
            break;
        }
        offset += n;
    }
    return offset;
}

namespace {

constexpr uint16_t kFlagOutputOn = 1u << 0;
constexpr uint16_t kFlagIncomplete = 1u << 1;

// Integer division rounded to the nearest value, halves away from zero.
int64_t roundDiv(int64_t sum, int64_t n) {
    const int64_t half = n / 2;
    return sum >= 0 ? (sum + half) / n : -((-sum + half) / n);
}

}  // namespace

void accReset(MinuteAcc& acc, uint32_t minuteEpoch, uint16_t extraFlags) {
    acc.minuteEpoch = minuteEpoch;
    acc.seconds = 0;
    acc.onSeconds = 0;
    acc.lastOn = false;
    acc.flags = static_cast<uint16_t>(extraFlags & ~kFlagOutputOn);
    acc.minCentiC = 0;
    acc.maxCentiC = 0;
    acc.manualMode = false;
    acc.manualOn = false;
    acc.sumTemp = 0;
    acc.sumVolts = 0;
    acc.sumAmps = 0;
    acc.sumPower = 0;
    acc.n = 0;
}

void accAddSecond(MinuteAcc& acc, const Reading& r) {
    if (acc.n >= kMinuteSeconds) {
        return;
    }
    acc.n++;
    acc.seconds = acc.n;
    if (r.on) {
        acc.onSeconds++;
    }
    acc.lastOn = r.on;
    acc.flags = static_cast<uint16_t>(acc.flags | (r.flags & ~kFlagOutputOn));
    acc.minCentiC = r.minCentiC;
    acc.maxCentiC = r.maxCentiC;
    acc.manualMode = r.manualMode;
    acc.manualOn = r.manualOn;
    acc.sumTemp += r.tempCentiC;
    acc.sumVolts += r.milliVolts;
    acc.sumAmps += r.milliAmps;
    acc.sumPower += r.deciWatts;
}

bool accClose(const MinuteAcc& acc, Sample& out) {
    if (acc.n == 0) {
        return false;
    }
    const int64_t n = acc.n;
    out.flags = static_cast<uint16_t>(acc.flags | (acc.lastOn ? kFlagOutputOn : 0));
    if (acc.manualMode) {
        out.flags = static_cast<uint16_t>(out.flags | kFlagManualMode);
    }
    if (acc.manualOn) {
        out.flags = static_cast<uint16_t>(out.flags | kFlagManualOn);
    }
    if (acc.n < kMinuteSeconds) {
        out.flags = static_cast<uint16_t>(out.flags | kFlagIncomplete);
    }
    out.tempCentiC = static_cast<int16_t>(roundDiv(acc.sumTemp, n));
    out.milliVolts = static_cast<uint16_t>(roundDiv(acc.sumVolts, n));
    out.milliAmps = static_cast<int16_t>(roundDiv(acc.sumAmps, n));
    out.deciWatts = static_cast<uint16_t>(roundDiv(acc.sumPower, n));
    out.onSeconds = acc.onSeconds;
    out.minCentiC = acc.minCentiC;
    out.maxCentiC = acc.maxCentiC;
    return true;
}


namespace {

void emitBucket(const Decimator& d, DisplayPoint& p) {
    p.epoch = d.bucket * kDisplaySeconds;
    p.tempCentiC = static_cast<int16_t>(roundDiv(d.sumT, d.count));
    p.milliVolts = static_cast<uint16_t>(roundDiv(d.sumV, d.count));
    p.milliAmps = static_cast<int16_t>(roundDiv(d.sumI, d.count));
    p.deciWatts = static_cast<uint16_t>(roundDiv(d.sumP, d.count));
    p.count = d.count;
}

}  // namespace

void decimatorReset(Decimator& d) {
    d = Decimator{};
}

bool decimatorPush(Decimator& d, const Record& r, DisplayPoint& out) {
    const uint32_t bucket = r.epoch / kDisplaySeconds;
    bool emitted = false;
    if (d.count > 0 && bucket != d.bucket) {
        emitBucket(d, out);
        emitted = true;
        decimatorReset(d);
    }
    if (d.count == 0) {
        d.bucket = bucket;
    }
    d.sumT += r.sample.tempCentiC;
    d.sumV += r.sample.milliVolts;
    d.sumI += r.sample.milliAmps;
    d.sumP += r.sample.deciWatts;
    d.count++;
    return emitted;
}

bool decimatorFinish(Decimator& d, DisplayPoint& out) {
    if (d.count == 0) {
        return false;
    }
    emitBucket(d, out);
    decimatorReset(d);
    return true;
}

bool decimatorPeek(const Decimator& d, DisplayPoint& out) {
    if (d.count == 0) {
        return false;
    }
    emitBucket(d, out);
    return true;
}

size_t decimate(const Record* in, size_t n, DisplayPoint* out, size_t outCap) {
    if (in == nullptr || out == nullptr) {
        return 0;
    }
    size_t points = 0;
    Decimator d;
    decimatorReset(d);
    DisplayPoint p{};
    for (size_t i = 0; i < n; i++) {
        if (decimatorPush(d, in[i], p)) {
            if (points >= outCap) {
                return points;
            }
            out[points++] = p;
        }
    }
    if (decimatorFinish(d, p) && points < outCap) {
        out[points++] = p;
    }
    return points;
}

bool channelValue(const DisplayPoint& p, uint8_t channel, int32_t& value) {
    switch (channel) {
        case kChannelTemp:  value = p.tempCentiC; return true;
        case kChannelVolts: value = p.milliVolts; return true;
        case kChannelAmps:  value = p.milliAmps; return true;
        case kChannelPower: value = p.deciWatts; return true;
        default:            return false;
    }
}

int32_t channelScale(uint8_t channel) {
    switch (channel) {
        case kChannelTemp:  return 100;
        case kChannelVolts: return 1000;
        case kChannelAmps:  return 1000;
        case kChannelPower: return 10;
        default:            return 0;
    }
}

namespace {

// Shared summary loop. get(i) returns the i-th record, ascending, and must stay valid for i-1.
template <typename Get>
Summary summarizeImpl(size_t n, Get get, uint32_t fromEpoch, uint32_t toEpoch) {
    Summary s{};
    s.minTempCentiC = 0;
    s.maxTempCentiC = 0;
    for (size_t i = 0; i < n; i++) {
        const Record& r = get(i);
        if (r.epoch < fromEpoch || r.epoch >= toEpoch) {
            continue;
        }
        if ((r.sample.flags & kFlagTempInvalid) == 0) {
            if (s.tempMinutes == 0) {
                s.minTempCentiC = r.sample.tempCentiC;
                s.maxTempCentiC = r.sample.tempCentiC;
            } else {
                if (r.sample.tempCentiC < s.minTempCentiC) s.minTempCentiC = r.sample.tempCentiC;
                if (r.sample.tempCentiC > s.maxTempCentiC) s.maxTempCentiC = r.sample.tempCentiC;
            }
            s.tempMinutes++;
        }
        s.minutes++;
        s.onSeconds += r.sample.onSeconds;

        const bool onAtClose = (r.sample.flags & kFlagOutputOn) != 0;
        if (onAtClose && i > 0) {
            const Record& prev = get(i - 1);
            const bool contiguous = prev.epoch + kMinuteSeconds == r.epoch;
            if (contiguous && (prev.sample.flags & kFlagOutputOn) == 0) {
                s.cycles++;
            }
        }
    }
    if (s.minutes > 0) {
        s.onPercent = 100.0 * s.onSeconds / (static_cast<double>(s.minutes) * kMinuteSeconds);
    }
    return s;
}

}  // namespace

Summary summarize(const Record* in, size_t n, uint32_t fromEpoch, uint32_t toEpoch) {
    if (in == nullptr) {
        return Summary{};
    }
    return summarizeImpl(n, [in](size_t i) -> const Record& { return in[i]; }, fromEpoch, toEpoch);
}

void dayWindow(DayAccumulator& a, uint32_t fromEpoch, uint32_t toEpoch) {
    a.fromEpoch = fromEpoch;
    a.toEpoch = toEpoch;
    a.minutes = 0;
    a.onSeconds = 0;
    a.cycles = 0;
    a.minTempCentiC = 0;
    a.maxTempCentiC = 0;
    a.tempMinutes = 0;
}

void dayAdd(DayAccumulator& a, const Record& r) {
    if (r.epoch >= a.fromEpoch && r.epoch < a.toEpoch) {
        if ((r.sample.flags & kFlagTempInvalid) == 0) {
            if (a.tempMinutes == 0) {
                a.minTempCentiC = r.sample.tempCentiC;
                a.maxTempCentiC = r.sample.tempCentiC;
            } else {
                if (r.sample.tempCentiC < a.minTempCentiC) a.minTempCentiC = r.sample.tempCentiC;
                if (r.sample.tempCentiC > a.maxTempCentiC) a.maxTempCentiC = r.sample.tempCentiC;
            }
            a.tempMinutes++;
        }
        a.minutes++;
        a.onSeconds += r.sample.onSeconds;
        const bool onAtClose = (r.sample.flags & kFlagOutputOn) != 0;
        if (onAtClose && a.havePrev && a.prevEpoch + kMinuteSeconds == r.epoch && !a.prevOn) {
            a.cycles++;
        }
    }
    a.havePrev = true;
    a.prevEpoch = r.epoch;
    a.prevOn = (r.sample.flags & kFlagOutputOn) != 0;
}

Summary dayResult(const DayAccumulator& a) {
    Summary s{};
    s.minutes = a.minutes;
    s.onSeconds = a.onSeconds;
    s.cycles = a.cycles;
    s.minTempCentiC = a.minTempCentiC;
    s.maxTempCentiC = a.maxTempCentiC;
    s.tempMinutes = a.tempMinutes;
    if (a.minutes > 0) {
        s.onPercent = 100.0 * a.onSeconds / (static_cast<double>(a.minutes) * kMinuteSeconds);
    }
    return s;
}

Summary summarizeRing(const RecordRing& ring, uint32_t fromEpoch, uint32_t toEpoch) {
    return summarizeImpl(ring.size(), [&ring](size_t i) -> const Record& { return ring.at(i); },
                         fromEpoch, toEpoch);
}

Append rotationAppend(Rotation& r, uint32_t recordsPerFile) {
    Append a{};
    if (r.count >= recordsPerFile) {
        r.current = static_cast<uint8_t>(r.current ^ 1u);
        r.count = 0;
        a.eraseTarget = true;
    }
    r.count++;
    a.target = r.current;
    return a;
}

bool batchPush(BatchBuffer& b, uint32_t epoch, const Sample& s) {
    if (b.count >= kMaxSamples) {
        return true;
    }
    if (b.count == 0) {
        b.firstEpoch = epoch;
    }
    b.samples[b.count++] = s;
    return b.count >= kMaxSamples;
}

size_t batchFlush(BatchBuffer& b, uint8_t* out, size_t outCap) {
    if (b.count == 0) {
        return 0;
    }
    const size_t written = encodeBatch(b.firstEpoch, b.samples, b.count, out, outCap);
    if (written > 0) {
        b.count = 0;
    }
    return written;
}

bool flushDue(bool pendingRecords, bool hasFlushed, uint32_t nowS, uint32_t lastFlushS,
              uint32_t minIntervalS) {
    if (!pendingRecords) {
        return false;
    }
    return !hasFlushed || nowS - lastFlushS >= minIntervalS;
}

namespace {

// Days since 1970-01-01 to a civil date (proleptic Gregorian).
void civilFromDays(int64_t z, int& year, int& month, int& day) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    year = static_cast<int>(yoe + era * 400 + (month <= 2 ? 1 : 0));
}

}  // namespace

size_t csvHeader(char* out, size_t cap) {
    static const char kHeader[] =
        "timestamp_local,flags,temp_c,volts_v,current_a,power_w,on_seconds,min_set_c,max_set_c,mode\n";
    const size_t len = sizeof(kHeader) - 1;
    if (out == nullptr || cap < len + 1) {
        return 0;
    }
    memcpy(out, kHeader, len + 1);
    return len;
}

namespace {

// Appends ",<value>" with two decimals in °C, or just "," when the value is absent.
size_t appendSetpoint(char* out, size_t cap, int16_t v) {
    if (v == kSetpointAbsent) {
        return snprintf(out, cap, ",") > 0 ? 1 : 0;
    }
    const char* sign = v < 0 ? "-" : "";
    const int abs = v < 0 ? -static_cast<int>(v) : v;
    const int n = snprintf(out, cap, ",%s%d.%02d", sign, abs / 100, abs % 100);
    return n > 0 && static_cast<size_t>(n) < cap ? static_cast<size_t>(n) : 0;
}

}  // namespace

size_t csvRow(const Record& r, int32_t offsetS, char* out, size_t cap) {
    if (out == nullptr || cap < kCsvLineMax) {
        return 0;
    }
    const int64_t local = static_cast<int64_t>(r.epoch) + offsetS;
    const int64_t days = local >= 0 ? local / 86400 : -((-local + 86399) / 86400);
    const int64_t secOfDay = local - days * 86400;
    int year = 0, month = 0, day = 0;
    civilFromDays(days, year, month, day);

    const Sample& s = r.sample;
    const char* tSign = s.tempCentiC < 0 ? "-" : "";
    const int tAbs = s.tempCentiC < 0 ? -static_cast<int>(s.tempCentiC) : s.tempCentiC;
    const char* aSign = s.milliAmps < 0 ? "-" : "";
    const int aAbs = s.milliAmps < 0 ? -static_cast<int>(s.milliAmps) : s.milliAmps;

    int n = snprintf(out, cap, "%04d-%02d-%02d %02d:%02d,%u,%s%d.%02d,%u.%03u,%s%d.%03d,%u.%u,%u",
                     year, month, day,
                     static_cast<int>(secOfDay / 3600),
                     static_cast<int>((secOfDay % 3600) / 60),
                     static_cast<unsigned>(s.flags),
                     tSign, tAbs / 100, tAbs % 100,
                     static_cast<unsigned>(s.milliVolts / 1000), static_cast<unsigned>(s.milliVolts % 1000),
                     aSign, aAbs / 1000, aAbs % 1000,
                     static_cast<unsigned>(s.deciWatts / 10), static_cast<unsigned>(s.deciWatts % 10),
                     static_cast<unsigned>(s.onSeconds));
    if (n < 0 || static_cast<size_t>(n) >= cap) {
        return 0;
    }
    size_t len = static_cast<size_t>(n);
    const size_t minLen = appendSetpoint(out + len, cap - len, s.minCentiC);
    if (minLen == 0) {
        return 0;
    }
    len += minLen;
    const size_t maxLen = appendSetpoint(out + len, cap - len, s.maxCentiC);
    if (maxLen == 0) {
        return 0;
    }
    len += maxLen;

    const char* mode = nullptr;
    if (s.minCentiC != kSetpointAbsent) {
        mode = (s.flags & kFlagManualMode) == 0 ? "AUTO"
               : (s.flags & kFlagManualOn) != 0 ? "MANUAL-ON" : "MANUAL-OFF";
    }
    if (mode != nullptr) {
        n = snprintf(out + len, cap - len, ",%s", mode);
        if (n < 0 || static_cast<size_t>(n) >= cap - len) {
            return 0;
        }
        len += static_cast<size_t>(n);
    }
    if (len + 2 > cap) {
        return 0;
    }
    out[len++] = '\n';
    out[len] = '\0';
    return len;
}


bool recordNext(CsvCursor& c, ReadFn read, void* ctx, Record& out) {
    if (c.ended) {
        return false;
    }
    if (c.next >= c.count) {
        const size_t got = read(ctx, c.offset, c.raw, sizeof(c.raw));
        if (got < kHeaderBytes) {
            c.ended = true;
            return false;
        }
        const size_t len = batchLength(c.raw[kHeaderBytes - 1], c.raw[2]);
        if (len == 0 || got < len) {
            c.ended = true;
            return false;
        }
        uint8_t decoded = 0;
        if (decodeBatch(c.raw, len, c.firstEpoch, c.samples, decoded) == 0) {
            c.ended = true;
            return false;
        }
        c.count = decoded;
        c.next = 0;
        c.offset += static_cast<uint32_t>(len);
    }
    out.epoch = c.firstEpoch + static_cast<uint32_t>(c.next) * kMinuteSeconds;
    out.sample = c.samples[c.next];
    c.next++;
    return true;
}

size_t csvNext(CsvCursor& c, ReadFn read, void* ctx, OffsetFn offsetOf, void* offsetCtx,
               char* out, size_t cap) {
    if (c.ended) {
        return 0;
    }
    if (!c.headerDone) {
        c.headerDone = true;
        return csvHeader(out, cap);
    }
    Record r;
    if (!recordNext(c, read, ctx, r)) {
        return 0;
    }
    return csvRow(r, offsetOf(offsetCtx, r.epoch), out, cap);
}

void localDayBounds(int64_t dayIndex, const tzone::Parsed& zone, uint32_t& fromEpoch,
                    uint32_t& toEpoch) {
    auto midnightUtc = [&zone](int64_t dayNumber) -> int64_t {
        int y = 0, m = 0, d = 0;
        tzone::civilFromDays(dayNumber, y, m, d);
        tzone::Civil c{y, m, d, 0, 0, 0};
        int64_t utc = 0;
        if (tzone::localToUtc(c, zone, utc) == tzone::LocalResult::kGap) {
            utc = tzone::civilToEpochNaive(c) - zone.stdOffsetS;
        }
        return utc;
    };
    fromEpoch = static_cast<uint32_t>(midnightUtc(dayIndex));
    toEpoch = static_cast<uint32_t>(midnightUtc(dayIndex + 1));
}

bool autoscale(const int32_t* values, size_t n, int32_t& lo, int32_t& hi) {
    if (values == nullptr || n == 0) {
        return false;
    }
    int64_t mn = values[0];
    int64_t mx = values[0];
    for (size_t i = 1; i < n; i++) {
        if (values[i] < mn) mn = values[i];
        if (values[i] > mx) mx = values[i];
    }
    int64_t margin = (mx - mn) / 10;
    if (margin < 1) margin = 1;
    lo = static_cast<int32_t>(mn - margin);
    hi = static_cast<int32_t>(mx + margin);
    return true;
}

}  // namespace logrec

