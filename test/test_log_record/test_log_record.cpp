// N4-01 to N4-04 (test-plan section 4.1): batch round trip, 160-byte maximum batch,
// CRC single-bit detection and cut-back of a torn last batch. Plus a CRC known-answer check.
#include <unity.h>

#include <cstring>

#include "log_record.h"
#include "config.h"

using namespace logrec;

void setUp(void) {}
void tearDown(void) {}

static Sample makeSample(uint8_t i) {
  Sample s{};
  s.flags = static_cast<uint16_t>(i & 1);
  s.tempCentiC = static_cast<int16_t>(-500 + i * 37);
  s.milliVolts = static_cast<uint16_t>(12000 + i);
  s.milliAmps = static_cast<int16_t>(-(i * 11));
  s.deciWatts = static_cast<uint16_t>(480 + i);
  s.onSeconds = static_cast<uint8_t>(i * 6);
  s.minCentiC = static_cast<int16_t>(1000 + i);
  s.maxCentiC = static_cast<int16_t>(1200 - i);
  return s;
}

static void expectSampleEq(const Sample& a, const Sample& b) {
  TEST_ASSERT_EQUAL_UINT16(a.flags, b.flags);
  TEST_ASSERT_EQUAL_INT16(a.tempCentiC, b.tempCentiC);
  TEST_ASSERT_EQUAL_UINT16(a.milliVolts, b.milliVolts);
  TEST_ASSERT_EQUAL_INT16(a.milliAmps, b.milliAmps);
  TEST_ASSERT_EQUAL_UINT16(a.deciWatts, b.deciWatts);
  TEST_ASSERT_EQUAL_UINT8(a.onSeconds, b.onSeconds);
  TEST_ASSERT_EQUAL_INT16(a.minCentiC, b.minCentiC);
  TEST_ASSERT_EQUAL_INT16(a.maxCentiC, b.maxCentiC);
}

void test_crc16_known_answer(void) {
  const uint8_t msg[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  TEST_ASSERT_EQUAL_HEX16(0x29B1, crc16(msg, sizeof(msg)));
}

void test_n4_01_batch_round_trip_restores_every_field(void) {
  Sample in[kMaxSamples];
  for (uint8_t i = 0; i < kMaxSamples; i++) in[i] = makeSample(i);

  uint8_t buf[kMaxBatchBytes];
  const size_t written = encodeBatch(1700000000u, in, kMaxSamples, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_UINT32(batchLength(kMaxSamples), written);

  Sample out[kMaxSamples];
  uint32_t epoch = 0;
  uint8_t count = 0;
  const size_t read = decodeBatch(buf, written, epoch, out, count);
  TEST_ASSERT_EQUAL_UINT32(written, read);
  TEST_ASSERT_EQUAL_UINT32(1700000000u, epoch);
  TEST_ASSERT_EQUAL_UINT8(kMaxSamples, count);
  for (uint8_t i = 0; i < kMaxSamples; i++) expectSampleEq(in[i], out[i]);
}

void test_n4_02_full_batch_is_160_bytes_and_partial_batch_sizes_match(void) {
  TEST_ASSERT_EQUAL_UINT32(160, kMaxBatchBytes);
  TEST_ASSERT_EQUAL_UINT32(160, batchLength(10));
  TEST_ASSERT_EQUAL_UINT32(8 + 15 + 2, batchLength(1));
  TEST_ASSERT_EQUAL_UINT32(8 + 3 * 11 + 2, batchLength(3, kVersionV1));
  TEST_ASSERT_EQUAL_UINT32(0, batchLength(0));
  TEST_ASSERT_EQUAL_UINT32(0, batchLength(11));
  TEST_ASSERT_EQUAL_UINT32(0, batchLength(1, 3));
}

// A version 1 batch (no setpoints) written as the old firmware did must still decode,
// with its setpoints reported as absent.
void test_n4_20_v1_batch_decodes_with_absent_setpoints(void) {
  Sample in[3];
  for (uint8_t i = 0; i < 3; i++) in[i] = makeSample(i);
  uint8_t v2[kMaxBatchBytes];
  const size_t v2Len = encodeBatch(1700000000u, in, 3, v2, sizeof(v2));
  TEST_ASSERT_EQUAL_UINT32(batchLength(3), v2Len);

  uint8_t v1[kMaxBatchBytes];
  memcpy(v1, v2, kHeaderBytes);
  v1[2] = kVersionV1;
  for (uint8_t i = 0; i < 3; i++) {
    memcpy(v1 + kHeaderBytes + i * kSampleBytesV1, v2 + kHeaderBytes + i * kSampleBytes, kSampleBytesV1);
  }
  const size_t v1Len = batchLength(3, kVersionV1);
  const uint16_t crc = crc16(v1, v1Len - kCrcBytes);
  v1[v1Len - 2] = static_cast<uint8_t>(crc & 0xFF);
  v1[v1Len - 1] = static_cast<uint8_t>(crc >> 8);

  Sample out[3];
  uint32_t epoch = 0;
  uint8_t count = 0;
  TEST_ASSERT_EQUAL_UINT32(v1Len, decodeBatch(v1, v1Len, epoch, out, count));
  TEST_ASSERT_EQUAL_UINT32(1700000000u, epoch);
  TEST_ASSERT_EQUAL_UINT8(3, count);
  for (uint8_t i = 0; i < 3; i++) {
    TEST_ASSERT_EQUAL_UINT16(in[i].flags, out[i].flags);
    TEST_ASSERT_EQUAL_INT16(in[i].tempCentiC, out[i].tempCentiC);
    TEST_ASSERT_EQUAL_UINT16(in[i].milliVolts, out[i].milliVolts);
    TEST_ASSERT_EQUAL_INT16(in[i].milliAmps, out[i].milliAmps);
    TEST_ASSERT_EQUAL_UINT16(in[i].deciWatts, out[i].deciWatts);
    TEST_ASSERT_EQUAL_UINT8(in[i].onSeconds, out[i].onSeconds);
    TEST_ASSERT_EQUAL_INT16(kSetpointAbsent, out[i].minCentiC);
    TEST_ASSERT_EQUAL_INT16(kSetpointAbsent, out[i].maxCentiC);
  }
}

void test_n4_03_single_bit_flip_is_detected_by_crc(void) {
  Sample in[kMaxSamples];
  for (uint8_t i = 0; i < kMaxSamples; i++) in[i] = makeSample(i);
  uint8_t buf[kMaxBatchBytes];
  const size_t n = encodeBatch(42u, in, kMaxSamples, buf, sizeof(buf));
  TEST_ASSERT_TRUE(n > 0);

  // Flip one bit in every byte position of the body (not the CRC itself).
  for (size_t pos = 0; pos < n - kCrcBytes; pos++) {
    for (int bit = 0; bit < 8; bit++) {
      buf[pos] ^= static_cast<uint8_t>(1u << bit);
      uint32_t epoch = 0;
      uint8_t count = 0;
      Sample out[kMaxSamples];
      TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, decodeBatch(buf, n, epoch, out, count),
                                       "corrupt batch accepted");
      buf[pos] ^= static_cast<uint8_t>(1u << bit);
    }
  }
}

void test_n4_04_torn_last_batch_is_cut_back_to_last_good_batch(void) {
  Sample in[kMaxSamples];
  for (uint8_t i = 0; i < kMaxSamples; i++) in[i] = makeSample(i);

  uint8_t file[kMaxBatchBytes * 3];
  size_t len = 0;
  for (int b = 0; b < 2; b++) {
    len += encodeBatch(static_cast<uint32_t>(1000 + b * 10), in, kMaxSamples, file + len,
                       sizeof(file) - len);
  }
  const size_t goodEnd = len;
  const size_t third = encodeBatch(1020u, in, kMaxSamples, file + len, sizeof(file) - len);
  len += third;

  // Power cut part-way through the third batch.
  TEST_ASSERT_EQUAL_UINT32(goodEnd, lastGoodEnd(file, goodEnd + third / 2));
  // Intact file: nothing cut.
  TEST_ASSERT_EQUAL_UINT32(len, lastGoodEnd(file, len));
  // Corrupted CRC in the third batch: cut back to the end of the second.
  file[len - 1] ^= 0x01;
  TEST_ASSERT_EQUAL_UINT32(goodEnd, lastGoodEnd(file, len));
  // Empty file.
  TEST_ASSERT_EQUAL_UINT32(0, lastGoodEnd(file, 0));
}

static Reading secondAt(bool on, int16_t temp = 1000, uint16_t mv = 12000, int16_t ma = 4000,
                        uint16_t dw = 480) {
  Reading r{};
  r.tempCentiC = temp;
  r.milliVolts = mv;
  r.milliAmps = ma;
  r.deciWatts = dw;
  r.on = on;
  return r;
}

// Feeds seconds [0, 60) of a minute where ON is true for seconds in [onFrom, onTo).
static void feedMinute(MinuteAcc& acc, uint32_t minuteEpoch, int onFrom, int onTo) {
  accReset(acc, minuteEpoch, 0);
  for (int s = 0; s < 60; s++) {
    accAddSecond(acc, secondAt(s >= onFrom && s < onTo));
  }
}

void test_n4_05_on_seconds_and_bit0_examples(void) {
  MinuteAcc acc{};
  Sample rec{};

  // ON 00:00:10 to 00:00:50: on-seconds 40, output OFF at close.
  feedMinute(acc, 0, 10, 50);
  TEST_ASSERT_TRUE(accClose(acc, rec));
  TEST_ASSERT_EQUAL_UINT8(40, rec.onSeconds);
  TEST_ASSERT_EQUAL_UINT16(0, rec.flags & 1);

  // ON 00:00:10 to 00:01:50, minute 00:00: on-seconds 50, ON at close.
  feedMinute(acc, 0, 10, 60);
  TEST_ASSERT_TRUE(accClose(acc, rec));
  TEST_ASSERT_EQUAL_UINT8(50, rec.onSeconds);
  TEST_ASSERT_EQUAL_UINT16(1, rec.flags & 1);

  // Same period, minute 00:01: on-seconds 50, OFF at close.
  feedMinute(acc, 60, 0, 50);
  TEST_ASSERT_TRUE(accClose(acc, rec));
  TEST_ASSERT_EQUAL_UINT8(50, rec.onSeconds);
  TEST_ASSERT_EQUAL_UINT16(0, rec.flags & 1);
}

void test_n4_05_averages_round_to_nearest_and_flags_or(void) {
  MinuteAcc acc{};
  accReset(acc, 0, 0);
  // Temperatures 1000 and 1001 average to 1000.5, which rounds to 1001.
  accAddSecond(acc, secondAt(false, 1000));
  Reading hot = secondAt(false, 1001);
  hot.flags = 1u << 4;  // temperature sensor fault in one second
  accAddSecond(acc, hot);
  Sample rec{};
  TEST_ASSERT_TRUE(accClose(acc, rec));
  TEST_ASSERT_EQUAL_INT16(1001, rec.tempCentiC);
  // Bit 4 from the reading, plus bit 1 because only 2 of 60 seconds were added.
  TEST_ASSERT_EQUAL_UINT16((1u << 4) | (1u << 1), rec.flags);

  MinuteAcc empty{};
  accReset(empty, 0, 0);
  TEST_ASSERT_FALSE(accClose(empty, rec));
}

void test_n4_06_cycle_counting_at_minute_closes(void) {
  // Minute records: OFF, ON, ON, OFF, OFF, ON.
  // A cycle is counted at each OFF to ON change between minute closes: two here.
  Record recs[6];
  const uint8_t onAtClose[6] = {0, 1, 1, 0, 0, 1};
  for (int i = 0; i < 6; i++) {
    recs[i].epoch = static_cast<uint32_t>(i) * 60;
    recs[i].sample = Sample{};
    recs[i].sample.flags = onAtClose[i];
    recs[i].sample.onSeconds = 30;
  }
  Summary s = summarize(recs, 6, 0, 360);
  TEST_ASSERT_EQUAL_UINT32(2, s.cycles);

  // A period that starts and ends inside one minute leaves bit 0 OFF at both closes,
  // so it is not counted, but its seconds are in on-seconds.
  Record inside[2];
  inside[0] = {0, Sample{0, 0, 0, 0, 0, 20, 0, 0}};
  inside[1] = {60, Sample{0, 0, 0, 0, 0, 0, 0, 0}};
  Summary t = summarize(inside, 2, 0, 120);
  TEST_ASSERT_EQUAL_UINT32(0, t.cycles);
  TEST_ASSERT_EQUAL_UINT32(20, t.onSeconds);

  // A gap in the records breaks contiguity, so a change across it is not counted.
  Record gap[2];
  gap[0] = {0, Sample{0, 0, 0, 0, 0, 0, 0, 0}};
  gap[1] = {300, Sample{1, 0, 0, 0, 0, 0, 0, 0}};
  TEST_ASSERT_EQUAL_UINT32(0, summarize(gap, 2, 0, 600).cycles);
}

void test_n4_07_summary_on_time_percentage(void) {
  // 3 minutes: 30 + 60 + 0 on-seconds = 90 of 180 possible = 50 %.
  Record recs[3];
  const uint8_t on[3] = {30, 60, 0};
  for (int i = 0; i < 3; i++) {
    recs[i].epoch = static_cast<uint32_t>(i) * 60;
    recs[i].sample = Sample{};
    recs[i].sample.onSeconds = on[i];
  }
  Summary s = summarize(recs, 3, 0, 180);
  TEST_ASSERT_EQUAL_UINT32(3, s.minutes);
  TEST_ASSERT_EQUAL_UINT32(90, s.onSeconds);
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 50.0, s.onPercent);

  // Window with no records: no division by zero.
  Summary none = summarize(recs, 3, 1000, 2000);
  TEST_ASSERT_EQUAL_UINT32(0, none.minutes);
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.0, none.onPercent);
}

void test_n4_08_summary_min_and_max_temperature(void) {
  Record recs[4];
  const int16_t temp[4] = {-300, 2500, 1800, 900};
  for (int i = 0; i < 4; i++) {
    recs[i].epoch = static_cast<uint32_t>(i) * 60;
    recs[i].sample = Sample{};
    recs[i].sample.tempCentiC = temp[i];
  }
  Summary s = summarize(recs, 4, 0, 240);
  TEST_ASSERT_EQUAL_INT16(-300, s.minTempCentiC);
  TEST_ASSERT_EQUAL_INT16(2500, s.maxTempCentiC);
}

// Sensor-fault and low-voltage records keep their on-time but do not set min or max.
void test_n4_08b_summary_ignores_invalid_temperature_flags(void) {
  Record recs[4];
  const int16_t temp[4] = {0, 1000, 1200, 0};
  const uint16_t flags[4] = {kFlagSensorFault, 0, 0, kFlagLowVoltage};
  for (int i = 0; i < 4; i++) {
    recs[i].epoch = static_cast<uint32_t>(i) * 60;
    recs[i].sample = Sample{};
    recs[i].sample.tempCentiC = temp[i];
    recs[i].sample.flags = flags[i];
    recs[i].sample.onSeconds = 60;
  }
  Summary s = summarize(recs, 4, 0, 240);
  TEST_ASSERT_EQUAL_UINT32(4, s.minutes);
  TEST_ASSERT_EQUAL_UINT32(2, s.tempMinutes);
  TEST_ASSERT_EQUAL_INT16(1000, s.minTempCentiC);
  TEST_ASSERT_EQUAL_INT16(1200, s.maxTempCentiC);
}

void test_n4_08c_day_accumulator_ignores_invalid_temperature_flags(void) {
  DayAccumulator a{};
  dayWindow(a, 0, 240);
  Record recs[3];
  const int16_t temp[3] = {0, 1000, 1200};
  const uint16_t flags[3] = {kFlagSensorFault, 0, 0};
  for (int i = 0; i < 3; i++) {
    recs[i].epoch = static_cast<uint32_t>(i) * 60;
    recs[i].sample = Sample{};
    recs[i].sample.tempCentiC = temp[i];
    recs[i].sample.flags = flags[i];
    dayAdd(a, recs[i]);
  }
  Summary s = dayResult(a);
  TEST_ASSERT_EQUAL_UINT32(2, s.tempMinutes);
  TEST_ASSERT_EQUAL_INT16(1000, s.minTempCentiC);
  TEST_ASSERT_EQUAL_INT16(1200, s.maxTempCentiC);
}

void test_n4_09_decimation_gives_five_minute_averages(void) {
  // Two full buckets of minute records (epochs 0..299 and 300..599), each with a
  // constant temperature, plus one partial bucket with one record at 600.
  Record recs[11];
  for (int i = 0; i < 11; i++) {
    recs[i].epoch = static_cast<uint32_t>(i) * 60;
    recs[i].sample = Sample{};
    recs[i].sample.tempCentiC = static_cast<int16_t>(i < 5 ? 1000 : (i < 10 ? 2000 : 3000));
    recs[i].sample.milliVolts = 12000;
    recs[i].sample.milliAmps = 4000;
    recs[i].sample.deciWatts = 480;
  }
  DisplayPoint pts[3];
  size_t n = decimate(recs, 11, pts, 3);
  TEST_ASSERT_EQUAL_UINT32(3, n);
  TEST_ASSERT_EQUAL_UINT32(0, pts[0].epoch);
  TEST_ASSERT_EQUAL_UINT8(5, pts[0].count);
  TEST_ASSERT_EQUAL_INT16(1000, pts[0].tempCentiC);
  TEST_ASSERT_EQUAL_UINT32(300, pts[1].epoch);
  TEST_ASSERT_EQUAL_INT16(2000, pts[1].tempCentiC);
  TEST_ASSERT_EQUAL_UINT32(600, pts[2].epoch);
  TEST_ASSERT_EQUAL_UINT8(1, pts[2].count);
  TEST_ASSERT_EQUAL_INT16(3000, pts[2].tempCentiC);
}

void test_n4_10_rotation_switches_at_1440_records_and_erases_the_other_file(void) {
  Rotation r{0, 0};
  const uint32_t perFile = cfg::kLogRecordsPerFile;
  for (uint32_t i = 0; i < perFile; i++) {
    Append a = rotationAppend(r, perFile);
    TEST_ASSERT_EQUAL_UINT8(0, a.target);
    TEST_ASSERT_FALSE(a.eraseTarget);
  }
  // Record 1441 goes to file 1, which is erased first.
  Append sw = rotationAppend(r, perFile);
  TEST_ASSERT_EQUAL_UINT8(1, sw.target);
  TEST_ASSERT_TRUE(sw.eraseTarget);
  for (uint32_t i = 1; i < perFile; i++) {
    Append a = rotationAppend(r, perFile);
    TEST_ASSERT_EQUAL_UINT8(1, a.target);
    TEST_ASSERT_FALSE(a.eraseTarget);
  }
  // Next switch back to file 0.
  sw = rotationAppend(r, perFile);
  TEST_ASSERT_EQUAL_UINT8(0, sw.target);
  TEST_ASSERT_TRUE(sw.eraseTarget);
}

void test_n4_11_partial_batch_flush_writes_pending_records(void) {
  BatchBuffer b{};
  Sample s[3];
  for (uint8_t i = 0; i < 3; i++) s[i] = makeSample(i);
  TEST_ASSERT_FALSE(batchPush(b, 600u, s[0]));
  TEST_ASSERT_FALSE(batchPush(b, 660u, s[1]));
  TEST_ASSERT_FALSE(batchPush(b, 720u, s[2]));

  uint8_t out[kMaxBatchBytes];
  // Too small an output buffer: nothing is written and the pending records stay.
  TEST_ASSERT_EQUAL_UINT32(0, batchFlush(b, out, 10));
  TEST_ASSERT_EQUAL_UINT8(3, b.count);

  const size_t n = batchFlush(b, out, sizeof(out));
  TEST_ASSERT_EQUAL_UINT32(batchLength(3), n);
  TEST_ASSERT_EQUAL_UINT8(0, b.count);

  Sample back[kMaxSamples];
  uint32_t epoch = 0;
  uint8_t count = 0;
  TEST_ASSERT_EQUAL_UINT32(n, decodeBatch(out, n, epoch, back, count));
  TEST_ASSERT_EQUAL_UINT32(600u, epoch);
  TEST_ASSERT_EQUAL_UINT8(3, count);
  for (uint8_t i = 0; i < 3; i++) expectSampleEq(s[i], back[i]);

  // Empty buffer: nothing to write.
  TEST_ASSERT_EQUAL_UINT32(0, batchFlush(b, out, sizeof(out)));
}

void test_n4_11_full_buffer_signals_flush_at_ten_records(void) {
  BatchBuffer b{};
  Sample s = makeSample(1);
  for (uint32_t i = 0; i < kMaxSamples - 1; i++) {
    TEST_ASSERT_FALSE(batchPush(b, 60u * i, s));
  }
  TEST_ASSERT_TRUE(batchPush(b, 60u * (kMaxSamples - 1), s));
}

void test_n4_11_flush_rate_limit_needs_new_records_and_interval(void) {
  const uint32_t min = cfg::kLogFlushMinIntervalS;
  TEST_ASSERT_FALSE(flushDue(false, false, 1000, 0, min));  // nothing pending
  TEST_ASSERT_TRUE(flushDue(true, false, 1000, 0, min));    // first flush ever
  TEST_ASSERT_FALSE(flushDue(true, true, 1030, 1000, min)); // inside the interval
  TEST_ASSERT_TRUE(flushDue(true, true, 1000 + min, 1000, min));
}

struct FakeFile {
  const uint8_t* data;
  size_t len;
  size_t maxRequest;
};

static size_t fakeRead(void* ctx, uint32_t offset, uint8_t* buf, size_t n) {
  FakeFile* f = static_cast<FakeFile*>(ctx);
  if (n > f->maxRequest) f->maxRequest = n;
  if (offset >= f->len) return 0;
  const size_t avail = f->len - offset;
  const size_t take = n < avail ? n : avail;
  memcpy(buf, f->data + offset, take);
  return take;
}

// Writes `batches` full batches of consecutive minutes starting at `baseEpoch`.
static size_t buildFile(uint8_t* data, size_t cap, uint32_t baseEpoch, size_t batches) {
  size_t len = 0;
  for (size_t b = 0; b < batches; b++) {
    Sample s[kMaxSamples];
    for (uint8_t i = 0; i < kMaxSamples; i++) s[i] = makeSample(i);
    const uint32_t first = baseEpoch + static_cast<uint32_t>(b * kMaxSamples) * kMinuteSeconds;
    const size_t w = encodeBatch(first, s, kMaxSamples, data + len, cap - len);
    if (w == 0) return 0;
    len += w;
  }
  return len;
}

static int32_t fixedOffset(void* ctx, uint32_t) { return *static_cast<int32_t*>(ctx); }

// UTC+1 from 01:30 local onward, UTC+0 before (a DST-style change inside one file).
static int32_t stepOffset(void* ctx, uint32_t epoch) {
  const uint32_t switchAt = *static_cast<uint32_t*>(ctx);
  return epoch >= switchAt ? 3600 : 0;
}

static size_t countCsvRows(CsvCursor& c, FakeFile& f, int32_t offsetS, char* line, size_t cap) {
  size_t lines = 0;
  size_t n;
  while ((n = csvNext(c, fakeRead, &f, fixedOffset, &offsetS, line, cap)) > 0) {
    lines++;
  }
  return lines;
}

void test_n4_12_csv_streams_a_full_day_with_fixed_reads(void) {
  static uint8_t data[144 * kMaxBatchBytes];  // 1440 records, 144 batches (one day)
  const uint32_t base = 1704067200u;          // 2024-01-01 00:00 UTC
  const size_t len = buildFile(data, sizeof(data), base, 144);
  TEST_ASSERT_EQUAL_UINT32(144 * kMaxBatchBytes, len);

  FakeFile f{data, len, 0};
  CsvCursor c{};
  char line[kCsvLineMax];
  size_t lines = 0;
  size_t lastLen = 0;
  size_t n;
  int32_t zero = 0;
  while ((n = csvNext(c, fakeRead, &f, fixedOffset, &zero, line, sizeof(line))) > 0) {
    lines++;
    lastLen = n;
  }
  TEST_ASSERT_EQUAL_UINT32(1 + 1440, lines);     // header + one row per minute record
  TEST_ASSERT_TRUE(f.maxRequest <= kMaxBatchBytes);  // never asks for more than one batch
  TEST_ASSERT_TRUE(sizeof(CsvCursor) < 512);     // fixed-size cursor, independent of file length
  TEST_ASSERT_TRUE(lastLen > 0);
  TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(c.offset), static_cast<uint32_t>(len));
}

// N4-12b: the offset is looked up per row, so rows either side of a DST change differ by an hour.
void test_n4_12_csv_offset_follows_each_rows_instant(void) {
  static uint8_t data[4 * kMaxBatchBytes];  // 4 batches = 40 records, covers records 0..30
  const uint32_t base = 1704067200u;        // 2024-01-01 00:00 UTC
  const size_t len = buildFile(data, sizeof(data), base, 4);
  TEST_ASSERT_EQUAL_UINT32(4 * kMaxBatchBytes, len);

  FakeFile f{data, len, 0};
  CsvCursor c{};
  uint32_t switchAt = base + 30 * kMinuteSeconds;
  char line[kCsvLineMax];
  size_t n = csvNext(c, fakeRead, &f, stepOffset, &switchAt, line, sizeof(line));  // header
  TEST_ASSERT_TRUE(n > 0);
  n = csvNext(c, fakeRead, &f, stepOffset, &switchAt, line, sizeof(line));          // record 0
  TEST_ASSERT_EQUAL_STRING_LEN("2024-01-01 00:00,", line, 17);
  for (int i = 1; i <= 30; i++) {                                                   // records 1..30
    n = csvNext(c, fakeRead, &f, stepOffset, &switchAt, line, sizeof(line));
    TEST_ASSERT_TRUE(n > 0);
  }
  TEST_ASSERT_EQUAL_STRING_LEN("2024-01-01 01:30,", line, 17);                      // record 30
}

void test_n4_15_csv_local_timestamp_and_signed_fields(void) {
  char line[kCsvLineMax];
  TEST_ASSERT_EQUAL_UINT32(
      strlen("timestamp_local,flags,temp_c,volts_v,current_a,power_w,on_seconds,min_set_c,max_set_c,mode\n"),
      csvHeader(line, sizeof(line)));

  Record r{};
  r.epoch = 1704067200u;  // 2024-01-01 00:00 UTC
  r.sample.flags = 3;
  r.sample.tempCentiC = -1250;
  r.sample.milliVolts = 12050;
  r.sample.milliAmps = -2500;
  r.sample.deciWatts = 1234;
  r.sample.onSeconds = 40;
  r.sample.minCentiC = 1000;
  r.sample.maxCentiC = 1200;

  // UTC-5 (EST) crosses midnight back to the previous day.
  TEST_ASSERT_TRUE(csvRow(r, -18000, line, sizeof(line)) > 0);
  TEST_ASSERT_EQUAL_STRING("2023-12-31 19:00,3,-12.50,12.050,-2.500,123.4,40,10.00,12.00,AUTO\n", line);

  // UTC+1 stays on the same date.
  TEST_ASSERT_TRUE(csvRow(r, 3600, line, sizeof(line)) > 0);
  TEST_ASSERT_EQUAL_STRING("2024-01-01 01:00,3,-12.50,12.050,-2.500,123.4,40,10.00,12.00,AUTO\n", line);

  // A negative value between 0 and -1 keeps its sign.
  r.sample.tempCentiC = -5;
  TEST_ASSERT_TRUE(csvRow(r, 0, line, sizeof(line)) > 0);
  TEST_ASSERT_EQUAL_STRING("2024-01-01 00:00,3,-0.05,12.050,-2.500,123.4,40,10.00,12.00,AUTO\n", line);

  // Output buffer too small returns 0.
  TEST_ASSERT_EQUAL_UINT32(0, csvRow(r, 0, line, 10));
}

// Version 1 rows (absent setpoints) leave the setpoint and mode columns blank.
void test_n4_21_csv_row_without_setpoints_is_blank(void) {
  char line[kCsvLineMax];
  Record r{};
  r.epoch = 1704067200u;
  r.sample.flags = 1;
  r.sample.onSeconds = 60;
  r.sample.minCentiC = kSetpointAbsent;
  r.sample.maxCentiC = kSetpointAbsent;
  TEST_ASSERT_TRUE(csvRow(r, 0, line, sizeof(line)) > 0);
  TEST_ASSERT_EQUAL_STRING("2024-01-01 00:00,1,0.00,0.000,0.000,0.0,60,,\n", line);
}

// Mode column: AUTO, MANUAL-ON and MANUAL-OFF come from the flag bits 13 and 14.
void test_n4_22_csv_mode_column_follows_flags(void) {
  char line[kCsvLineMax];
  Record r{};
  r.epoch = 1704067200u;
  r.sample.minCentiC = 1000;
  r.sample.maxCentiC = 1200;

  r.sample.flags = kFlagManualMode | kFlagManualOn;
  TEST_ASSERT_TRUE(csvRow(r, 0, line, sizeof(line)) > 0);
  TEST_ASSERT_EQUAL_STRING("2024-01-01 00:00,24576,0.00,0.000,0.000,0.0,0,10.00,12.00,MANUAL-ON\n", line);

  r.sample.flags = kFlagManualMode;
  TEST_ASSERT_TRUE(csvRow(r, 0, line, sizeof(line)) > 0);
  TEST_ASSERT_EQUAL_STRING("2024-01-01 00:00,8192,0.00,0.000,0.000,0.0,0,10.00,12.00,MANUAL-OFF\n", line);
}

void test_n4_16_reader_stops_at_torn_or_corrupt_batch(void) {
  static uint8_t data[3 * kMaxBatchBytes];
  const uint32_t base = 1704067200u;
  char line[kCsvLineMax];

  // Last batch torn: only the header and the two complete batches (20 rows) are returned.
  size_t len = buildFile(data, sizeof(data), base, 3);
  FakeFile torn{data, len - 5, 0};
  CsvCursor c1{};
  TEST_ASSERT_EQUAL_UINT32(1 + 20, countCsvRows(c1, torn, 0, line, sizeof(line)));

  // Last batch has a flipped byte: CRC fails, so the stream ends there too.
  len = buildFile(data, sizeof(data), base, 3);
  data[2 * kMaxBatchBytes + 20] ^= 0x01;
  FakeFile corrupt{data, len, 0};
  CsvCursor c2{};
  TEST_ASSERT_EQUAL_UINT32(1 + 20, countCsvRows(c2, corrupt, 0, line, sizeof(line)));
}

void test_n4_13_local_day_split_and_dst_day_lengths(void) {
  const tzone::Parsed east = tzone::parse("EST5EDT,M3.2.0,M11.1.0");
  TEST_ASSERT_TRUE(east.valid);

  // Spring forward 2024-03-10: local midnight EST is 05:00 UTC, next midnight is EDT 04:00 UTC.
  // The day is 23 h long and is one local day.
  const int64_t mar10 = tzone::daysFromCivil(2024, 3, 10);
  uint32_t from = 0, to = 0;
  localDayBounds(mar10, east, from, to);
  TEST_ASSERT_EQUAL_UINT32(1710046800u, from);
  TEST_ASSERT_EQUAL_UINT32(23u * 3600u, to - from);

  // Records one minute either side of local midnight, plus one just before the next midnight.
  Record recs[3];
  recs[0] = Record{from - 60, Sample{}};   // 2024-03-09 23:59 EST: previous day
  recs[1] = Record{from, Sample{}};        // 2024-03-10 00:00 EST: this day
  recs[2] = Record{to - 60, Sample{}};     // 2024-03-10 23:59 EDT: this day
  for (auto& r : recs) r.sample.onSeconds = 60;
  const Summary s = summarize(recs, 3, from, to);
  TEST_ASSERT_EQUAL_UINT32(2, s.minutes);
  TEST_ASSERT_EQUAL_UINT32(120, s.onSeconds);
  TEST_ASSERT_EQUAL_INT64(mar10, tzone::localDayIndex(from, east));
  TEST_ASSERT_EQUAL_INT64(mar10 - 1, tzone::localDayIndex(from - 60, east));

  // Fall back 2024-11-03: the day is 25 h long.
  const int64_t nov3 = tzone::daysFromCivil(2024, 11, 3);
  localDayBounds(nov3, east, from, to);
  TEST_ASSERT_EQUAL_UINT32(25u * 3600u, to - from);
}

void test_n4_14_autoscale_covers_visible_data_with_margin(void) {
  int32_t lo = 0, hi = 0;
  const int32_t a[] = {100, 200, 150};
  TEST_ASSERT_TRUE(autoscale(a, 3, lo, hi));
  TEST_ASSERT_EQUAL_INT32(90, lo);    // min 100, span 100, margin 10
  TEST_ASSERT_EQUAL_INT32(210, hi);   // max 200 + 10

  const int32_t flat[] = {5, 5};
  TEST_ASSERT_TRUE(autoscale(flat, 2, lo, hi));
  TEST_ASSERT_EQUAL_INT32(4, lo);     // flat data still gets a 1-unit margin
  TEST_ASSERT_EQUAL_INT32(6, hi);

  TEST_ASSERT_FALSE(autoscale(a, 0, lo, hi));
}

void test_n4_17_channel_values_and_scales_for_trend(void) {
  DisplayPoint p{};
  p.tempCentiC = -1250;
  p.milliVolts = 12480;
  p.milliAmps = -3000;
  p.deciWatts = 375;
  int32_t v = 0;
  TEST_ASSERT_TRUE(channelValue(p, kChannelTemp, v));
  TEST_ASSERT_EQUAL_INT32(-1250, v);
  TEST_ASSERT_TRUE(channelValue(p, kChannelVolts, v));
  TEST_ASSERT_EQUAL_INT32(12480, v);
  TEST_ASSERT_TRUE(channelValue(p, kChannelAmps, v));
  TEST_ASSERT_EQUAL_INT32(-3000, v);
  TEST_ASSERT_TRUE(channelValue(p, kChannelPower, v));
  TEST_ASSERT_EQUAL_INT32(375, v);
  TEST_ASSERT_FALSE(channelValue(p, kChannelNone, v));
  TEST_ASSERT_FALSE(channelValue(p, 9, v));

  TEST_ASSERT_EQUAL_INT32(100, channelScale(kChannelTemp));
  TEST_ASSERT_EQUAL_INT32(1000, channelScale(kChannelVolts));
  TEST_ASSERT_EQUAL_INT32(1000, channelScale(kChannelAmps));
  TEST_ASSERT_EQUAL_INT32(10, channelScale(kChannelPower));
  TEST_ASSERT_EQUAL_INT32(0, channelScale(kChannelNone));
}

// Streaming decimation must give the same points as the batch decimate, including the
// partial last bucket, and must honour the output cap.
void test_n4_18_streaming_decimator_matches_batch(void) {
  Record recs[23];
  for (int i = 0; i < 23; i++) {
    // Gaps in the epochs (minutes 0-6, then 9, 10, 14, 20-22) so buckets have 1 to 5 records.
    static const uint32_t kMinutes[23] = {0, 1, 2, 3, 4, 5, 6, 9, 10, 14, 20, 21, 22,
                                          23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
    recs[i].epoch = kMinutes[i] * 60u;
    recs[i].sample = Sample{};
    recs[i].sample.tempCentiC = static_cast<int16_t>(1000 + i * 7);
    recs[i].sample.milliVolts = static_cast<uint16_t>(12000 + i * 3);
    recs[i].sample.milliAmps = static_cast<int16_t>(-500 + i * 11);
    recs[i].sample.deciWatts = static_cast<uint16_t>(100 + i);
  }

  DisplayPoint batch[8];
  const size_t nb = decimate(recs, 23, batch, 8);

  DisplayPoint streamed[8];
  size_t ns = 0;
  Decimator d;
  decimatorReset(d);
  DisplayPoint p{};
  for (int i = 0; i < 23; i++) {
    if (decimatorPush(d, recs[i], p)) {
      streamed[ns++] = p;
    }
  }
  if (decimatorFinish(d, p)) {
    streamed[ns++] = p;
  }

  TEST_ASSERT_EQUAL_UINT32(nb, ns);
  for (size_t i = 0; i < ns; i++) {
    TEST_ASSERT_EQUAL_UINT32(batch[i].epoch, streamed[i].epoch);
    TEST_ASSERT_EQUAL_UINT8(batch[i].count, streamed[i].count);
    TEST_ASSERT_EQUAL_INT16(batch[i].tempCentiC, streamed[i].tempCentiC);
    TEST_ASSERT_EQUAL_UINT16(batch[i].milliVolts, streamed[i].milliVolts);
    TEST_ASSERT_EQUAL_INT16(batch[i].milliAmps, streamed[i].milliAmps);
    TEST_ASSERT_EQUAL_UINT16(batch[i].deciWatts, streamed[i].deciWatts);
  }

  // The cap stops output early and leaves the rest unwritten.
  DisplayPoint capped[2];
  TEST_ASSERT_EQUAL_UINT32(2, decimate(recs, 23, capped, 2));
  TEST_ASSERT_EQUAL_UINT32(batch[1].epoch, capped[1].epoch);

  decimatorReset(d);
  TEST_ASSERT_FALSE(decimatorFinish(d, p));
}

void test_n4_19_record_reader_yields_in_order_and_stops_at_torn_batch(void) {
  static uint8_t data[2 * kMaxBatchBytes];
  const uint32_t base = 1704067200u;
  const size_t len = buildFile(data, sizeof(data), base, 2);
  TEST_ASSERT_EQUAL_UINT32(2 * kMaxBatchBytes, len);

  {
    FakeFile f{data, len, 0};
    CsvCursor c{};
    Record r;
    uint32_t count = 0;
    while (recordNext(c, fakeRead, &f, r)) {
      TEST_ASSERT_EQUAL_UINT32(base + count * kMinuteSeconds, r.epoch);
      count++;
    }
    TEST_ASSERT_EQUAL_UINT32(2 * kMaxSamples, count);
    TEST_ASSERT_FALSE(recordNext(c, fakeRead, &f, r));  // stays ended
  }
  {
    // Cut the second batch short: only the first batch's 10 records are valid.
    FakeFile f{data, len - 1, 0};
    CsvCursor c{};
    Record r;
    uint32_t count = 0;
    while (recordNext(c, fakeRead, &f, r)) {
      count++;
    }
    TEST_ASSERT_EQUAL_UINT32(kMaxSamples, count);
  }
}

void test_ring_wraps_and_keeps_newest_in_order(void) {
  Record store[4];
  RecordRing ring(store, 4);
  TEST_ASSERT_EQUAL_UINT32(0, static_cast<uint32_t>(ring.size()));
  for (uint32_t i = 0; i < 6; i++) {
    Record r{};
    r.epoch = i * 60;
    ring.push(r);
  }
  TEST_ASSERT_EQUAL_UINT32(4, static_cast<uint32_t>(ring.size()));
  TEST_ASSERT_EQUAL_UINT32(4, static_cast<uint32_t>(ring.capacity()));
  TEST_ASSERT_EQUAL_UINT32(120, ring.at(0).epoch);
  TEST_ASSERT_EQUAL_UINT32(180, ring.at(1).epoch);
  TEST_ASSERT_EQUAL_UINT32(300, ring.at(3).epoch);

  ring.clear();
  TEST_ASSERT_EQUAL_UINT32(0, static_cast<uint32_t>(ring.size()));
}

void test_ring_first_at_or_after_uses_epoch_order(void) {
  Record store[4];
  RecordRing ring(store, 4);
  for (uint32_t i = 0; i < 6; i++) {
    Record r{};
    r.epoch = i * 60;
    ring.push(r);  // holds 120, 180, 240, 300
  }
  TEST_ASSERT_EQUAL_UINT32(0, static_cast<uint32_t>(ring.firstAtOrAfter(0)));
  TEST_ASSERT_EQUAL_UINT32(0, static_cast<uint32_t>(ring.firstAtOrAfter(120)));
  TEST_ASSERT_EQUAL_UINT32(2, static_cast<uint32_t>(ring.firstAtOrAfter(200)));
  TEST_ASSERT_EQUAL_UINT32(4, static_cast<uint32_t>(ring.firstAtOrAfter(1000)));
}

void test_ring_summary_matches_array_summary_across_wrap(void) {
  // Bit 0 of Sample::flags is output-on (log_record.cpp kFlagOutputOn).
  constexpr uint16_t kOutputOnBit = 1u << 0;
  // Six minutes: ON at 180 s and 300 s, OFF elsewhere. Both ON minutes start a cycle.
  // The 180 s edge needs the OFF minute at 120 s, which lies before the window; the ring
  // still holds it (capacity 4 keeps 120, 180, 240, 300).
  Record all[6];
  const bool on[6] = {false, false, false, true, false, true};
  for (int i = 0; i < 6; i++) {
    all[i] = Record{};
    all[i].epoch = static_cast<uint32_t>(i) * 60;
    all[i].sample.onSeconds = on[i] ? 60 : 0;
    all[i].sample.tempCentiC = static_cast<int16_t>(2000 + i * 10);
    all[i].sample.flags = on[i] ? kOutputOnBit : 0;
  }
  Record store[4];
  RecordRing ring(store, 4);
  for (int i = 0; i < 6; i++) {
    ring.push(all[i]);
  }
  Summary fromArray = summarize(all, 6, 180, 360);
  Summary fromRing = summarizeRing(ring, 180, 360);
  TEST_ASSERT_EQUAL_UINT32(fromArray.minutes, fromRing.minutes);
  TEST_ASSERT_EQUAL_UINT32(fromArray.onSeconds, fromRing.onSeconds);
  TEST_ASSERT_EQUAL_UINT32(fromArray.cycles, fromRing.cycles);
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, fromArray.onPercent, fromRing.onPercent);
  TEST_ASSERT_EQUAL_INT16(fromArray.minTempCentiC, fromRing.minTempCentiC);
  TEST_ASSERT_EQUAL_INT16(fromArray.maxTempCentiC, fromRing.maxTempCentiC);
  TEST_ASSERT_EQUAL_UINT32(2, fromRing.cycles);  // edges at 180 s and 300 s
}

void test_day_accumulator_matches_summarize_across_window_reset(void) {
  constexpr uint16_t kOutputOnBit = 1u << 0;
  // ON at 180 s and 300 s, OFF elsewhere. The first window [0, 180) ends just before the 180 s edge,
  // so the second window must still count that cycle from the OFF minute at 120 s.
  Record all[6];
  const bool on[6] = {false, false, false, true, false, true};
  for (int i = 0; i < 6; i++) {
    all[i] = Record{};
    all[i].epoch = static_cast<uint32_t>(i) * 60;
    all[i].sample.onSeconds = on[i] ? 60 : 0;
    all[i].sample.tempCentiC = static_cast<int16_t>(2000 + i * 10);
    all[i].sample.flags = on[i] ? kOutputOnBit : 0;
  }
  DayAccumulator acc{};
  dayWindow(acc, 0, 180);
  for (int i = 0; i < 6; i++) {
    dayAdd(acc, all[i]);
  }
  Summary first = dayResult(acc);
  Summary firstRef = summarize(all, 6, 0, 180);
  TEST_ASSERT_EQUAL_UINT32(firstRef.cycles, first.cycles);
  TEST_ASSERT_EQUAL_UINT32(firstRef.minutes, first.minutes);

  dayWindow(acc, 180, 360);
  for (int i = 0; i < 6; i++) {
    dayAdd(acc, all[i]);
  }
  Summary second = dayResult(acc);
  Summary secondRef = summarize(all, 6, 180, 360);
  TEST_ASSERT_EQUAL_UINT32(secondRef.minutes, second.minutes);
  TEST_ASSERT_EQUAL_UINT32(secondRef.onSeconds, second.onSeconds);
  TEST_ASSERT_EQUAL_UINT32(secondRef.cycles, second.cycles);
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, secondRef.onPercent, second.onPercent);
  TEST_ASSERT_EQUAL_INT16(secondRef.minTempCentiC, second.minTempCentiC);
  TEST_ASSERT_EQUAL_INT16(secondRef.maxTempCentiC, second.maxTempCentiC);
  TEST_ASSERT_EQUAL_UINT32(2, second.cycles);
}

void test_day_accumulator_empty_window_reports_no_minutes(void) {
  DayAccumulator acc{};
  dayWindow(acc, 1000, 2000);
  Summary s = dayResult(acc);
  TEST_ASSERT_EQUAL_UINT32(0, s.minutes);
  TEST_ASSERT_EQUAL_UINT32(0, s.cycles);
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.0, s.onPercent);
}

void test_decimator_peek_matches_finish_and_keeps_bucket_open(void) {
  Decimator d{};
  decimatorReset(d);
  for (uint32_t i = 0; i < 3; i++) {
    Record r{};
    r.epoch = 600 + i * 60;  // bucket starting at 600
    r.sample.tempCentiC = static_cast<int16_t>(2000 + i * 100);
    DisplayPoint ignored{};
    TEST_ASSERT_FALSE(decimatorPush(d, r, ignored));
  }
  DisplayPoint peeked{};
  TEST_ASSERT_TRUE(decimatorPeek(d, peeked));
  TEST_ASSERT_EQUAL_UINT8(3, peeked.count);
  TEST_ASSERT_EQUAL_UINT32(600, peeked.epoch);
  TEST_ASSERT_EQUAL_INT16(2100, peeked.tempCentiC);
  // Peek leaves the bucket open, so finish still emits the same point.
  DisplayPoint finished{};
  TEST_ASSERT_TRUE(decimatorFinish(d, finished));
  TEST_ASSERT_EQUAL_UINT32(peeked.epoch, finished.epoch);
  TEST_ASSERT_EQUAL_INT16(peeked.tempCentiC, finished.tempCentiC);
  TEST_ASSERT_EQUAL_UINT8(peeked.count, finished.count);
  DisplayPoint none{};
  TEST_ASSERT_FALSE(decimatorPeek(d, none));
}

void test_display_ring_keeps_newest_points_in_order(void) {
  DisplayPoint store[3];
  DisplayRing ring(store, 3);
  for (uint32_t i = 0; i < 5; i++) {
    DisplayPoint p{};
    p.epoch = i * 300;
    ring.push(p);
  }
  TEST_ASSERT_EQUAL_UINT32(3, static_cast<uint32_t>(ring.size()));
  TEST_ASSERT_EQUAL_UINT32(600, ring.at(0).epoch);
  TEST_ASSERT_EQUAL_UINT32(1200, ring.at(2).epoch);
  TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(ring.firstAtOrAfter(900)));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_day_accumulator_matches_summarize_across_window_reset);
  RUN_TEST(test_day_accumulator_empty_window_reports_no_minutes);
  RUN_TEST(test_decimator_peek_matches_finish_and_keeps_bucket_open);
  RUN_TEST(test_display_ring_keeps_newest_points_in_order);
  RUN_TEST(test_ring_wraps_and_keeps_newest_in_order);
  RUN_TEST(test_ring_first_at_or_after_uses_epoch_order);
  RUN_TEST(test_ring_summary_matches_array_summary_across_wrap);
  RUN_TEST(test_crc16_known_answer);
  RUN_TEST(test_n4_01_batch_round_trip_restores_every_field);
  RUN_TEST(test_n4_02_full_batch_is_160_bytes_and_partial_batch_sizes_match);
  RUN_TEST(test_n4_20_v1_batch_decodes_with_absent_setpoints);
  RUN_TEST(test_n4_21_csv_row_without_setpoints_is_blank);
  RUN_TEST(test_n4_22_csv_mode_column_follows_flags);
  RUN_TEST(test_n4_03_single_bit_flip_is_detected_by_crc);
  RUN_TEST(test_n4_04_torn_last_batch_is_cut_back_to_last_good_batch);
  RUN_TEST(test_n4_05_on_seconds_and_bit0_examples);
  RUN_TEST(test_n4_05_averages_round_to_nearest_and_flags_or);
  RUN_TEST(test_n4_06_cycle_counting_at_minute_closes);
  RUN_TEST(test_n4_07_summary_on_time_percentage);
  RUN_TEST(test_n4_08_summary_min_and_max_temperature);
  RUN_TEST(test_n4_08b_summary_ignores_invalid_temperature_flags);
  RUN_TEST(test_n4_08c_day_accumulator_ignores_invalid_temperature_flags);
  RUN_TEST(test_n4_09_decimation_gives_five_minute_averages);
  RUN_TEST(test_n4_10_rotation_switches_at_1440_records_and_erases_the_other_file);
  RUN_TEST(test_n4_11_partial_batch_flush_writes_pending_records);
  RUN_TEST(test_n4_11_full_buffer_signals_flush_at_ten_records);
  RUN_TEST(test_n4_11_flush_rate_limit_needs_new_records_and_interval);
  RUN_TEST(test_n4_12_csv_streams_a_full_day_with_fixed_reads);
  RUN_TEST(test_n4_12_csv_offset_follows_each_rows_instant);
  RUN_TEST(test_n4_15_csv_local_timestamp_and_signed_fields);
  RUN_TEST(test_n4_16_reader_stops_at_torn_or_corrupt_batch);
  RUN_TEST(test_n4_13_local_day_split_and_dst_day_lengths);
  RUN_TEST(test_n4_14_autoscale_covers_visible_data_with_margin);
  RUN_TEST(test_n4_17_channel_values_and_scales_for_trend);
  RUN_TEST(test_n4_18_streaming_decimator_matches_batch);
  RUN_TEST(test_n4_19_record_reader_yields_in_order_and_stops_at_torn_batch);
  return UNITY_END();
}


