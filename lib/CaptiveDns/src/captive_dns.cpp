#include "captive_dns.h"

namespace captive_dns {
namespace {

constexpr size_t kHeaderLen = 12;
constexpr size_t kQuestionTail = 4;  // QTYPE and QCLASS after the name
constexpr size_t kAnswerLen = 16;    // name pointer, type, class, TTL, RDLENGTH, IPv4 address
constexpr uint16_t kTypeA = 1;
constexpr uint16_t kClassIn = 1;

// Walks the question name (no compression pointers allowed). Returns the offset just past the
// terminating zero label, or 0 if the name is malformed or runs past the packet.
size_t skipName(const uint8_t* p, size_t len, size_t pos) {
  while (pos < len) {
    const uint8_t labelLen = p[pos];
    if ((labelLen & 0xC0) != 0) return 0;
    if (labelLen == 0) return pos + 1;
    pos += 1u + labelLen;
  }
  return 0;
}

uint16_t readU16(const uint8_t* p) {
  return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

void writeU16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v >> 8);
  p[1] = static_cast<uint8_t>(v & 0xFF);
}

}  // namespace

size_t buildReply(const uint8_t* query, size_t queryLen, const uint8_t ip[4], uint32_t ttlS,
                  uint8_t* out, size_t outCap) {
  if (query == nullptr || out == nullptr || ip == nullptr) return 0;
  if (queryLen < kHeaderLen) return 0;

  const uint16_t flags = readU16(&query[2]);
  const bool isResponse = (flags & 0x8000) != 0;
  const uint8_t opcode = static_cast<uint8_t>((flags >> 11) & 0x0F);
  if (isResponse || opcode != 0) return 0;
  if (readU16(&query[4]) < 1) return 0;

  const size_t nameEnd = skipName(query, queryLen, kHeaderLen);
  if (nameEnd == 0 || nameEnd + kQuestionTail > queryLen) return 0;
  const size_t questionEnd = nameEnd + kQuestionTail;

  const uint16_t qtype = readU16(&query[nameEnd]);
  const uint16_t qclass = readU16(&query[nameEnd + 2]);
  const bool answer = (qtype == kTypeA && qclass == kClassIn);

  const size_t outLen = questionEnd + (answer ? kAnswerLen : 0);
  if (outLen > outCap) return 0;

  // Header: same ID, response bit set, opcode and RD copied from the query, AA set, RCODE 0.
  writeU16(&out[0], readU16(&query[0]));
  out[2] = static_cast<uint8_t>(0x80 | 0x04 | (query[2] & 0x79));
  out[3] = 0;
  writeU16(&out[4], 1);                     // QDCOUNT
  writeU16(&out[6], answer ? 1 : 0);        // ANCOUNT
  writeU16(&out[8], 0);                     // NSCOUNT
  writeU16(&out[10], 0);                    // ARCOUNT

  for (size_t i = kHeaderLen; i < questionEnd; ++i) out[i] = query[i];

  if (answer) {
    uint8_t* a = &out[questionEnd];
    writeU16(&a[0], 0xC00C);                // name: pointer back to the question name at offset 12
    writeU16(&a[2], kTypeA);
    writeU16(&a[4], kClassIn);
    a[6] = static_cast<uint8_t>(ttlS >> 24);
    a[7] = static_cast<uint8_t>(ttlS >> 16);
    a[8] = static_cast<uint8_t>(ttlS >> 8);
    a[9] = static_cast<uint8_t>(ttlS);
    writeU16(&a[10], 4);                    // RDLENGTH
    a[12] = ip[0];
    a[13] = ip[1];
    a[14] = ip[2];
    a[15] = ip[3];
  }
  return outLen;
}

}  // namespace captive_dns
