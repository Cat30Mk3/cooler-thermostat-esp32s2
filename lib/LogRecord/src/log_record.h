#pragma once
// Minute-log batch encoding (design §9.3). Pure logic, no Arduino/ESP calls.
#include <stddef.h>
#include <stdint.h>

namespace logrec {

constexpr uint8_t kMagic0 = 'C';
constexpr uint8_t kMagic1 = 'L';
constexpr uint8_t kVersion = 1;            // version 1 = five channels
constexpr size_t kHeaderBytes = 8;         // magic(2) version(1) epoch(4) count(1)
constexpr size_t kSampleBytes = 11;        // flags(2) temp(2) mV(2) mA(2) power(2) on-seconds(1)
constexpr size_t kCrcBytes = 2;
constexpr uint8_t kMaxSamples = 10;        // 10 minutes per batch
constexpr size_t kMaxBatchBytes = kHeaderBytes + kMaxSamples * kSampleBytes + kCrcBytes; // 120

struct Sample {
    uint16_t flags;      // bit 0 = output state at minute close (§9.1)
    int16_t tempCentiC;  // 0.01 °C
    uint16_t milliVolts; // 12 V supply
    int16_t milliAmps;   // TEC current
    uint16_t deciWatts;  // 0.1 W
    uint8_t onSeconds;   // 0..60 seconds the output was ON in the minute
};

// CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no xor-out.
uint16_t crc16(const uint8_t* data, size_t len);

// Total bytes of a batch holding `count` samples (0 if count is out of range).
size_t batchLength(uint8_t count);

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
};

// Minute accumulator (design 9.1). Averages are rounded to the nearest integer.
struct MinuteAcc {
    uint32_t minuteEpoch;
    uint8_t seconds;
    uint8_t onSeconds;
    bool lastOn;
    uint16_t flags;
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

struct Summary {
    uint32_t minutes;        // records in the window
    uint32_t onSeconds;      // sum of on-seconds
    uint32_t cycles;         // OFF to ON changes at minute closes (design 9.5)
    double onPercent;        // onSeconds / (minutes * 60) * 100
    int16_t minTempCentiC;   // valid when minutes > 0
    int16_t maxTempCentiC;   // valid when minutes > 0
};

// Summary over records with epoch in [fromEpoch, toEpoch). Records must be ascending.
// A cycle is counted when a record's bit 0 is ON and the previous minute record
// (contiguous, one minute earlier) had bit 0 OFF. The previous record may lie before the window.
Summary summarize(const Record* in, size_t n, uint32_t fromEpoch, uint32_t toEpoch);

}  // namespace logrec
