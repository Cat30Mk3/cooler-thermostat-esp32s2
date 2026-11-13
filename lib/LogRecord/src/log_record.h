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

}  // namespace logrec
