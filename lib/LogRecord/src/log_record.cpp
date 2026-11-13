#include "log_record.h"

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

size_t batchLength(uint8_t count) {
    if (count < 1 || count > kMaxSamples) {
        return 0;
    }
    return kHeaderBytes + static_cast<size_t>(count) * kSampleBytes + kCrcBytes;
}

size_t encodeBatch(uint32_t firstEpoch, const Sample* samples, uint8_t count,
                   uint8_t* out, size_t outCap) {
    const size_t total = batchLength(count);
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
    if (in[0] != kMagic0 || in[1] != kMagic1 || in[2] != kVersion) {
        return 0;
    }

    const uint8_t n = in[7];
    const size_t total = batchLength(n);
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
        p += kSampleBytes;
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

}  // namespace logrec
