#pragma once
// Minute-log batch encoding (design §9.3). Pure logic, no Arduino/ESP calls.
#include <stddef.h>
#include <stdint.h>

#include "timezone.h"

namespace logrec {

constexpr uint8_t kMagic0 = 'C';
constexpr uint8_t kMagic1 = 'L';
// Version 1 = five channels (11-byte samples, no setpoints). Still readable; its setpoints
// decode as kSetpointAbsent. Version 2 adds minSet, maxSet and the mode bits.
constexpr uint8_t kVersion = 2;
constexpr uint8_t kVersionV1 = 1;
constexpr size_t kHeaderBytes = 8;         // magic(2) version(1) epoch(4) count(1)
constexpr size_t kSampleBytesV1 = 11;      // flags(2) temp(2) mV(2) mA(2) power(2) on-seconds(1)
constexpr size_t kSampleBytes = 15;        // v1 fields + minSet(2) maxSet(2)
constexpr size_t kCrcBytes = 2;
constexpr uint8_t kMaxSamples = 10;        // 10 minutes per batch
constexpr size_t kMaxBatchBytes = kHeaderBytes + kMaxSamples * kSampleBytes + kCrcBytes; // 160

// Setpoint value stored when the record has none (version 1 rows).
constexpr int16_t kSetpointAbsent = INT16_MIN;
// Sample::flags bits for the setpoint mode in force at minute close.
constexpr uint16_t kFlagManualMode = 1u << 13;  // 1 = MANUAL, 0 = AUTO
constexpr uint16_t kFlagManualOn = 1u << 14;    // MANUAL output state (valid when kFlagManualMode)
// Temperature is not trustworthy in these records, so they are left out of min and max.
constexpr uint16_t kFlagSensorFault = 1u << 4;  // temperature sensor fault (§9.1 bit 4)
constexpr uint16_t kFlagLowVoltage = 1u << 6;   // low-voltage lockout active (§9.1 bit 6)
constexpr uint16_t kFlagTempInvalid = kFlagSensorFault | kFlagLowVoltage;

struct Sample {
    uint16_t flags;      // bit 0 = output state at minute close (§9.1); bits 13-14 = mode
    int16_t tempCentiC;  // 0.01 °C
    uint16_t milliVolts; // 12 V supply
    int16_t milliAmps;   // TEC current
    uint16_t deciWatts;  // 0.1 W
    uint8_t onSeconds;   // 0..60 seconds the output was ON in the minute
    int16_t minCentiC;   // minSet, 0.01 °C (kSetpointAbsent when not recorded)
    int16_t maxCentiC;   // maxSet, 0.01 °C (kSetpointAbsent when not recorded)
};

// CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no xor-out.
uint16_t crc16(const uint8_t* data, size_t len);

// Total bytes of a batch holding `count` samples of `version` (0 if count or version is invalid).
size_t batchLength(uint8_t count, uint8_t version = kVersion);

// Writes one batch into `out`. Returns bytes written, or 0 if the arguments are invalid
// or `outCap` is too small.
size_t encodeBatch(uint32_t firstEpoch, const Sample* samples, uint8_t count,
                   uint8_t* out, size_t outCap);

// Validates magic, version, count and CRC. On success fills epoch, samples and count
// and returns the batch length. Returns 0 on any failure.
size_t decodeBatch(const uint8_t* in, size_t len, uint32_t& firstEpoch,
                   Sample* samples, uint8_t& count);

// Walks batches from the start of `data` and returns the offset just past the last
// batch with a valid CRC. Used on boot to cut a torn final batch (§9.4).
size_t lastGoodEnd(const uint8_t* data, size_t len);

// One 1 s control-loop reading, fed to the minute accumulator.
struct Reading {
    int16_t tempCentiC;
    uint16_t milliVolts;
    int16_t milliAmps;
    uint16_t deciWatts;
    bool on;             // output state during this second
    uint16_t flags;      // alarm/status bits for this second (bit 0 ignored)
    int16_t minCentiC;   // setpoints in force this second (the last second of a minute is kept)
    int16_t maxCentiC;
    bool manualMode;
    bool manualOn;
};

// Minute accumulator (design 9.1). Averages are rounded to the nearest integer.
struct MinuteAcc {
    uint32_t minuteEpoch;
    uint8_t seconds;
    uint8_t onSeconds;
    bool lastOn;
    uint16_t flags;
    int16_t minCentiC;
    int16_t maxCentiC;
    bool manualMode;
    bool manualOn;
    int64_t sumTemp;
    int64_t sumVolts;
    int64_t sumAmps;
    int64_t sumPower;
    uint8_t n;
};

// Starts a minute. `extraFlags` carries bits known at the start (e.g. bit 1 for a partial minute).
void accReset(MinuteAcc& acc, uint32_t minuteEpoch, uint16_t extraFlags);

void accAddSecond(MinuteAcc& acc, const Reading& r);

// Closes the minute into a record. Returns false if no seconds were added.
bool accClose(const MinuteAcc& acc, Sample& out);

// A stored minute record with its UTC minute start epoch.
struct Record {
    uint32_t epoch;
    Sample sample;
};

// Display point: average of the minute records in one 5-minute bucket (design 9.5, D-104).
struct DisplayPoint {
    uint32_t epoch;      // bucket start (multiple of kDisplaySeconds)
    int16_t tempCentiC;
    uint16_t milliVolts;
    int16_t milliAmps;
    uint16_t deciWatts;
    uint8_t count;       // minute records in the bucket (less than 5 at a window edge)
};

constexpr uint32_t kMinuteSeconds = 60;
constexpr uint32_t kDisplaySeconds = 300;

// Groups records (ascending epoch) into 5-minute buckets. Returns points written.
size_t decimate(const Record* in, size_t n, DisplayPoint* out, size_t outCap);

// Streaming form of decimate, so the trend can be written without holding every point.
// A bucket is emitted when the first record of the next bucket is pushed; decimatorFinish
// emits the last open bucket.
struct Decimator {
    uint32_t bucket;
    int64_t sumT, sumV, sumI, sumP;
    uint8_t count;       // 0 means no open bucket
};
void decimatorReset(Decimator& d);
bool decimatorPush(Decimator& d, const Record& r, DisplayPoint& out);
bool decimatorFinish(Decimator& d, DisplayPoint& out);
// Same point decimatorFinish would emit, without closing the open bucket. False if none is open.
bool decimatorPeek(const Decimator& d, DisplayPoint& out);

// Trend channel codes (design 11.7). kChannelNone means the channel is not shown.
enum : uint8_t {
    kChannelNone = 0,
    kChannelTemp = 1,
    kChannelVolts = 2,
    kChannelAmps = 3,
    kChannelPower = 4,
};
// Value of a channel in its stored unit (centi-C, mV, mA, dW). False for kChannelNone or unknown codes.
bool channelValue(const DisplayPoint& p, uint8_t channel, int32_t& value);
// Stored units per display unit: 100 (C), 1000 (V), 1000 (A), 10 (W). 0 for kChannelNone.
int32_t channelScale(uint8_t channel);

struct Summary {
    uint32_t minutes;        // records in the window
    uint32_t onSeconds;      // sum of on-seconds
    uint32_t cycles;         // OFF to ON changes at minute closes (design 9.5)
    double onPercent;        // onSeconds / (minutes * 60) * 100
    int16_t minTempCentiC;   // valid when tempMinutes > 0
    int16_t maxTempCentiC;   // valid when tempMinutes > 0
    uint32_t tempMinutes;    // records with a valid temperature (no kFlagTempInvalid)
};

// Summary over records with epoch in [fromEpoch, toEpoch). Records must be ascending.
// A cycle is counted when a record's bit 0 is ON and the previous minute record
// (contiguous, one minute earlier) had bit 0 OFF. The previous record may lie before the window.
Summary summarize(const Record* in, size_t n, uint32_t fromEpoch, uint32_t toEpoch);

// Fixed-capacity RAM copy of the newest minute records, so the Trend page and summary
// never scan flash (design 11.7). The caller owns the storage. Records must be pushed in
// ascending epoch order. When full, push overwrites the oldest record.
// T must have an `epoch` member.
template <typename T>
class Ring {
public:
    Ring(T* storage, size_t capacity)
        : store_(storage), cap_(storage == nullptr ? 0 : capacity), head_(0), count_(0) {}
    void clear() {
        head_ = 0;
        count_ = 0;
    }
    void push(const T& v) {
        if (cap_ == 0) {
            return;
        }
        if (count_ < cap_) {
            store_[(head_ + count_) % cap_] = v;
            count_++;
        } else {
            store_[head_] = v;
            head_ = (head_ + 1) % cap_;
        }
    }
    size_t size() const { return count_; }
    size_t capacity() const { return cap_; }
    // Index 0 is the oldest entry. Requires i < size().
    const T& at(size_t i) const { return store_[(head_ + i) % cap_]; }
    // Index of the first entry with epoch >= epoch, or size() if none.
    size_t firstAtOrAfter(uint32_t epoch) const {
        size_t lo = 0;
        size_t hi = count_;
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            if (at(mid).epoch < epoch) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        return lo;
    }

private:
    T* store_;
    size_t cap_;
    size_t head_;
    size_t count_;
};

using RecordRing = Ring<Record>;
using DisplayRing = Ring<DisplayPoint>;

// Running summary for one local day (design 9.5, 11.7). Fed every record in ascending order, so
// the summary needs no flash scan. Gives the same result as summarize() over the same records.
struct DayAccumulator {
    uint32_t fromEpoch;
    uint32_t toEpoch;
    uint32_t minutes;
    uint32_t onSeconds;
    uint32_t cycles;
    int16_t minTempCentiC;
    int16_t maxTempCentiC;
    uint32_t tempMinutes;
    // Previous record, kept even when it lies outside the window (cycle rule, design 9.5).
    bool havePrev;
    uint32_t prevEpoch;
    bool prevOn;
};

// Starts a window [fromEpoch, toEpoch). Clears the stats but keeps the previous-record state,
// so a cycle at the first minute of the window is still counted.
void dayWindow(DayAccumulator& a, uint32_t fromEpoch, uint32_t toEpoch);
void dayAdd(DayAccumulator& a, const Record& r);
Summary dayResult(const DayAccumulator& a);

// Same result as summarize() over the records held by the ring.
Summary summarizeRing(const RecordRing& ring, uint32_t fromEpoch, uint32_t toEpoch);

// UTC bounds [fromEpoch, toEpoch) of the local calendar day `dayIndex` (from tzone::localDayIndex).
// A 23 h or 25 h DST day gives its real length. A midnight that falls in a spring-forward gap
// uses the standard offset (N4-13).
void localDayBounds(int64_t dayIndex, const tzone::Parsed& zone, uint32_t& fromEpoch,
                    uint32_t& toEpoch);

// Trend axis range (N4-14): min and max of the visible values, each extended by a margin of
// a tenth of the span (at least 1). Returns false when n is 0.
bool autoscale(const int32_t* values, size_t n, int32_t& lo, int32_t& hi);

// Two-file rotation (design 9.2). `current` is 0 or 1; `count` is the records in it.
struct Rotation {
    uint8_t current;
    uint32_t count;
};

struct Append {
    uint8_t target;      // file to write the record into
    bool eraseTarget;    // true when the target is the older file, to erase before writing
};

// Adds one record. When the current file already holds `recordsPerFile` records,
// the other file becomes current and is erased first.
Append rotationAppend(Rotation& r, uint32_t recordsPerFile);

// Batch buffer for the records not yet written to flash (design 9.2, 9.4).
struct BatchBuffer {
    Sample samples[kMaxSamples];
    uint32_t firstEpoch;
    uint8_t count;
};

// Adds a record. Returns true when the buffer is full and should be flushed.
bool batchPush(BatchBuffer& b, uint32_t epoch, const Sample& s);

// Encodes the pending records (1 to 10, a partial batch is allowed) into `out` and clears
// the buffer. Returns bytes written, or 0 if empty or `outCap` is too small (buffer unchanged).
size_t batchFlush(BatchBuffer& b, uint8_t* out, size_t outCap);

// True when a partial-batch flush may run: there are pending records, and either no flush
// has happened yet or at least `minIntervalS` seconds have passed since the last one (risk 33).
bool flushDue(bool pendingRecords, bool hasFlushed, uint32_t nowS, uint32_t lastFlushS,
              uint32_t minIntervalS);

// CSV export (design 9.5, D-106, D-112). Lines are ended with '\n'. `offsetS` is the local
// UTC offset in seconds at that instant, from the running zone rules.
// `cap` must be at least kCsvLineMax bytes.
constexpr size_t kCsvLineMax = 96;
size_t csvHeader(char* out, size_t cap);
// Version 1 rows have no setpoint data, so their setpoint and mode columns are empty.
size_t csvRow(const Record& r, int32_t offsetS, char* out, size_t cap);

// Reads `n` bytes at file `offset` into `buf`. Returns the bytes actually read.
typedef size_t (*ReadFn)(void* ctx, uint32_t offset, uint8_t* buf, size_t n);

// Streaming state for one log file. Holds one decoded batch, so RAM use is fixed (N4-12).
struct CsvCursor {
    uint32_t offset;                  // file offset of the next batch to read
    uint8_t raw[kMaxBatchBytes];      // bytes of the batch being decoded
    Sample samples[kMaxSamples];
    uint32_t firstEpoch;
    uint8_t count;
    uint8_t next;                     // index of the next sample to emit
    bool headerDone;
    bool ended;
};

// Yields the next valid record in file order. Returns false at the end of the valid data;
// a batch that fails its length or CRC check ends the stream (N4-16, N4-19).
bool recordNext(CsvCursor& c, ReadFn read, void* ctx, Record& out);

// Writes the next line (header first, then one row per record) into `out`.
// Returns the line length, or 0 at the end of the valid data. A batch that fails its
// length or CRC check ends the stream, so a torn batch at the end is never emitted (N4-16).
// `offsetOf` returns the local UTC offset (seconds) at a given UTC epoch, so each row
// follows the DST rules in force at its own instant.
typedef int32_t (*OffsetFn)(void* ctx, uint32_t epoch);
size_t csvNext(CsvCursor& c, ReadFn read, void* ctx, OffsetFn offsetOf, void* offsetCtx,
               char* out, size_t cap);

}  // namespace logrec
