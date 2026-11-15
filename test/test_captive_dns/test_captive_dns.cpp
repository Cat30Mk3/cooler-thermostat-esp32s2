// Captive DNS reply rules: A queries get the AP address, other types get an empty answer.
#include <unity.h>

#include <string.h>

#include "captive_dns.h"

namespace {

constexpr uint8_t kApIp[4] = {192, 168, 4, 1};
constexpr uint32_t kTtl = 60;

// Builds a standard query for one name. Returns the query length.
size_t makeQuery(uint8_t* buf, uint16_t qtype, uint16_t flags = 0x0100) {
  size_t p = 0;
  buf[p++] = 0x12; buf[p++] = 0x34;          // ID
  buf[p++] = static_cast<uint8_t>(flags >> 8);
  buf[p++] = static_cast<uint8_t>(flags & 0xFF);
  buf[p++] = 0; buf[p++] = 1;                // QDCOUNT
  buf[p++] = 0; buf[p++] = 0;                // ANCOUNT
  buf[p++] = 0; buf[p++] = 0;                // NSCOUNT
  buf[p++] = 0; buf[p++] = 0;                // ARCOUNT
  const char* name = "www.msftconnecttest.com";
  const char* label = name;
  while (*label) {
    const char* dot = strchr(label, '.');
    const size_t n = dot ? static_cast<size_t>(dot - label) : strlen(label);
    buf[p++] = static_cast<uint8_t>(n);
    memcpy(&buf[p], label, n);
    p += n;
    label += n;
    if (*label == '.') ++label;
  }
  buf[p++] = 0;
  buf[p++] = static_cast<uint8_t>(qtype >> 8);
  buf[p++] = static_cast<uint8_t>(qtype & 0xFF);
  buf[p++] = 0; buf[p++] = 1;                // QCLASS IN
  return p;
}

void test_a_query_gets_ap_address(void) {
  uint8_t q[captive_dns::kMaxPacket];
  uint8_t r[captive_dns::kMaxPacket];
  const size_t qLen = makeQuery(q, 1);
  const size_t rLen = captive_dns::buildReply(q, qLen, kApIp, kTtl, r, sizeof(r));
  TEST_ASSERT_EQUAL_UINT32(qLen + 16, rLen);
  TEST_ASSERT_EQUAL_HEX8(0x12, r[0]);
  TEST_ASSERT_EQUAL_HEX8(0x34, r[1]);
  TEST_ASSERT_EQUAL_HEX8(0x80, r[2] & 0x80);  // response bit
  TEST_ASSERT_EQUAL_HEX8(0, r[3] & 0x0F);     // RCODE 0
  TEST_ASSERT_EQUAL_UINT8(1, r[7]);           // ANCOUNT = 1
  const uint8_t* a = &r[qLen];
  TEST_ASSERT_EQUAL_HEX8(0xC0, a[0]);         // name pointer to the question
  TEST_ASSERT_EQUAL_HEX8(0x0C, a[1]);
  TEST_ASSERT_EQUAL_HEX8(0, a[2]);
  TEST_ASSERT_EQUAL_HEX8(1, a[3]);            // TYPE A
  TEST_ASSERT_EQUAL_HEX8(0, a[6]);
  TEST_ASSERT_EQUAL_HEX8(0, a[7]);
  TEST_ASSERT_EQUAL_HEX8(0, a[8]);
  TEST_ASSERT_EQUAL_HEX8(60, a[9]);           // TTL
  TEST_ASSERT_EQUAL_HEX8(4, a[11]);           // RDLENGTH
  TEST_ASSERT_EQUAL_HEX8(192, a[12]);
  TEST_ASSERT_EQUAL_HEX8(168, a[13]);
  TEST_ASSERT_EQUAL_HEX8(4, a[14]);
  TEST_ASSERT_EQUAL_HEX8(1, a[15]);
}

void test_aaaa_query_gets_empty_answer_not_ipv4(void) {
  uint8_t q[captive_dns::kMaxPacket];
  uint8_t r[captive_dns::kMaxPacket];
  const size_t qLen = makeQuery(q, 28);
  const size_t rLen = captive_dns::buildReply(q, qLen, kApIp, kTtl, r, sizeof(r));
  TEST_ASSERT_EQUAL_UINT32(qLen, rLen);
  TEST_ASSERT_EQUAL_UINT8(0, r[6]);           // ANCOUNT = 0
  TEST_ASSERT_EQUAL_UINT8(0, r[7]);
  TEST_ASSERT_EQUAL_HEX8(0x80, r[2] & 0x80);  // still a response
  TEST_ASSERT_EQUAL_HEX8(0, r[3] & 0x0F);     // RCODE 0, so it is NODATA, not NXDOMAIN
}

void test_recursion_desired_is_copied(void) {
  uint8_t q[captive_dns::kMaxPacket];
  uint8_t r[captive_dns::kMaxPacket];
  const size_t qLen = makeQuery(q, 1, 0x0000);
  captive_dns::buildReply(q, qLen, kApIp, kTtl, r, sizeof(r));
  TEST_ASSERT_EQUAL_HEX8(0, r[2] & 0x01);
  const size_t qLen2 = makeQuery(q, 1, 0x0100);
  captive_dns::buildReply(q, qLen2, kApIp, kTtl, r, sizeof(r));
  TEST_ASSERT_EQUAL_HEX8(0x01, r[2] & 0x01);
}

void test_response_packet_is_ignored(void) {
  uint8_t q[captive_dns::kMaxPacket];
  uint8_t r[captive_dns::kMaxPacket];
  const size_t qLen = makeQuery(q, 1, 0x8100);
  TEST_ASSERT_EQUAL_UINT32(0, captive_dns::buildReply(q, qLen, kApIp, kTtl, r, sizeof(r)));
}

void test_non_query_opcode_is_ignored(void) {
  uint8_t q[captive_dns::kMaxPacket];
  uint8_t r[captive_dns::kMaxPacket];
  const size_t qLen = makeQuery(q, 1, 0x2800);  // opcode 5 (UPDATE)
  TEST_ASSERT_EQUAL_UINT32(0, captive_dns::buildReply(q, qLen, kApIp, kTtl, r, sizeof(r)));
}

void test_short_or_truncated_packet_is_ignored(void) {
  uint8_t q[captive_dns::kMaxPacket];
  uint8_t r[captive_dns::kMaxPacket];
  const size_t qLen = makeQuery(q, 1);
  TEST_ASSERT_EQUAL_UINT32(0, captive_dns::buildReply(q, 11, kApIp, kTtl, r, sizeof(r)));
  TEST_ASSERT_EQUAL_UINT32(0, captive_dns::buildReply(q, qLen - 5, kApIp, kTtl, r, sizeof(r)));
}

void test_compression_pointer_in_question_is_ignored(void) {
  uint8_t q[captive_dns::kMaxPacket];
  uint8_t r[captive_dns::kMaxPacket];
  const size_t qLen = makeQuery(q, 1);
  q[12] = 0xC0;
  q[13] = 0x0C;
  TEST_ASSERT_EQUAL_UINT32(0, captive_dns::buildReply(q, qLen, kApIp, kTtl, r, sizeof(r)));
}

void test_small_output_buffer_is_refused(void) {
  uint8_t q[captive_dns::kMaxPacket];
  uint8_t r[captive_dns::kMaxPacket];
  const size_t qLen = makeQuery(q, 1);
  TEST_ASSERT_EQUAL_UINT32(0, captive_dns::buildReply(q, qLen, kApIp, kTtl, r, qLen + 15));
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_a_query_gets_ap_address);
  RUN_TEST(test_aaaa_query_gets_empty_answer_not_ipv4);
  RUN_TEST(test_recursion_desired_is_copied);
  RUN_TEST(test_response_packet_is_ignored);
  RUN_TEST(test_non_query_opcode_is_ignored);
  RUN_TEST(test_short_or_truncated_packet_is_ignored);
  RUN_TEST(test_compression_pointer_in_question_is_ignored);
  RUN_TEST(test_small_output_buffer_is_refused);
  return UNITY_END();
}
