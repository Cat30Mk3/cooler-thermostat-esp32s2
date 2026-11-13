// N4-01 to N4-04 (test-plan section 4.1): batch round trip, 120-byte maximum batch,
// CRC single-bit detection and cut-back of a torn last batch. Plus a CRC known-answer check.
#include <unity.h>

#include <cstring>

#include "log_record.h"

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
  return s;
}

static void expectSampleEq(const Sample& a, const Sample& b) {
  TEST_ASSERT_EQUAL_UINT16(a.flags, b.flags);
  TEST_ASSERT_EQUAL_INT16(a.tempCentiC, b.tempCentiC);
  TEST_ASSERT_EQUAL_UINT16(a.milliVolts, b.milliVolts);
  TEST_ASSERT_EQUAL_INT16(a.milliAmps, b.milliAmps);
  TEST_ASSERT_EQUAL_UINT16(a.deciWatts, b.deciWatts);
  TEST_ASSERT_EQUAL_UINT8(a.onSeconds, b.onSeconds);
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

void test_n4_02_full_batch_is_120_bytes_and_partial_batch_sizes_match(void) {
  TEST_ASSERT_EQUAL_UINT32(120, kMaxBatchBytes);
  TEST_ASSERT_EQUAL_UINT32(120, batchLength(10));
  TEST_ASSERT_EQUAL_UINT32(8 + 11 + 2, batchLength(1));
  TEST_ASSERT_EQUAL_UINT32(0, batchLength(0));
  TEST_ASSERT_EQUAL_UINT32(0, batchLength(11));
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

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_crc16_known_answer);
  RUN_TEST(test_n4_01_batch_round_trip_restores_every_field);
  RUN_TEST(test_n4_02_full_batch_is_120_bytes_and_partial_batch_sizes_match);
  RUN_TEST(test_n4_03_single_bit_flip_is_detected_by_crc);
  RUN_TEST(test_n4_04_torn_last_batch_is_cut_back_to_last_good_batch);
  return UNITY_END();
}
