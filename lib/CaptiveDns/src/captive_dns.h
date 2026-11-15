#pragma once
// Captive-portal DNS reply rules. Pure logic, no network calls, so it runs in the native tests.

#include <stddef.h>
#include <stdint.h>

namespace captive_dns {

// Classic DNS over UDP limit. Queries and replies both fit in this buffer.
constexpr size_t kMaxPacket = 512;

// Builds the reply to one DNS query. Every A question gets `ip`. Every other type gets an empty
// answer with no error, so an IPv6 (AAAA) lookup fails cleanly instead of receiving an IPv4 address.
// Returns the reply length in bytes, or 0 if the packet is not a usable query or `outCap` is too small.
size_t buildReply(const uint8_t* query, size_t queryLen, const uint8_t ip[4], uint32_t ttlS,
                  uint8_t* out, size_t outCap);

}  // namespace captive_dns
