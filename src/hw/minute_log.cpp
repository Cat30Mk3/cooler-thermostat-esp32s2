#include "minute_log.h"

#include <Arduino.h>
#include <LittleFS.h>

#include "config.h"

namespace minute_log {
namespace {

constexpr const char* kMountPoint = "/littlefs";
constexpr const char* kPartition = "log";
constexpr const char* kFiles[2] = {"/m0.bin", "/m1.bin"};
constexpr const char* kTempFile = "/tmp.bin";

// Copies the first `keep` bytes of `from` into `to`. Returns false on any error.
bool copyPrefix(const char* from, const char* to, uint32_t keep) {
  File in = LittleFS.open(from, FILE_READ);
  if (!in) return false;
  File out = LittleFS.open(to, FILE_WRITE);
  if (!out) return false;
  uint8_t buf[logrec::kMaxBatchBytes];
  uint32_t left = keep;
  bool ok = true;
  while (left > 0 && ok) {
    const size_t want = left < sizeof(buf) ? left : sizeof(buf);
    const size_t got = in.read(buf, want);
    ok = got == want && out.write(buf, got) == got;
    left -= static_cast<uint32_t>(want);
  }
  in.close();
  out.close();
  return ok;
}

}  // namespace

const char* Log::path(uint8_t index) { return kFiles[index & 1u]; }

bool Log::begin(uint16_t bootFlags) {
  bootFlags_ = bootFlags;
  // Formats on first use, so a blank or damaged partition starts empty.
  if (!LittleFS.begin(true, kMountPoint, 5, kPartition)) {
    Serial.println("WARNING: log partition not mounted");
    return false;
  }
  FileInfo info[2];
  for (uint8_t i = 0; i < 2; i++) {
    info[i] = scan(i);
    if (info[i].torn) {
      // LittleFS has no truncate: copy the good prefix over the file (boot only).
      const bool ok = copyPrefix(kFiles[i], kTempFile, info[i].goodBytes) &&
                      LittleFS.remove(kFiles[i]) && LittleFS.rename(kTempFile, kFiles[i]);
      Serial.printf("Log file %u: torn tail cut to %lu bytes%s\n", static_cast<unsigned>(i),
                    static_cast<unsigned long>(info[i].goodBytes), ok ? "" : " (repair FAILED)");
      if (!ok) LittleFS.remove(kTempFile);
    }
  }
  // The file with the newer last record is current. An empty file is never current.
  uint8_t cur = 0;
  if (info[1].records > 0 && (info[0].records == 0 || info[1].lastEpoch > info[0].lastEpoch)) {
    cur = 1;
  }
  rotation_.current = cur;
  rotation_.count = info[cur].records;
  batchFile_ = cur;
  accActive_ = false;
  return true;
}

// Reads the batches in order, keeping one batch in RAM. The first batch that fails its
// length or CRC check ends the scan; the bytes after it count as torn.
Log::FileInfo Log::scan(uint8_t index) {
  FileInfo info{0, 0, 0, false};
  File f = LittleFS.open(kFiles[index], FILE_READ);
  if (!f) return info;
  const size_t total = f.size();
  uint8_t buf[logrec::kMaxBatchBytes];
  logrec::Sample samples[logrec::kMaxSamples];
  uint32_t offset = 0;
  while (offset + logrec::kHeaderBytes <= total) {
    if (f.read(buf, logrec::kHeaderBytes) != logrec::kHeaderBytes) break;
    const uint8_t count = buf[logrec::kHeaderBytes - 1];
    const size_t len = logrec::batchLength(count);
    if (len == 0 || offset + len > total) break;
    if (f.read(buf + logrec::kHeaderBytes, len - logrec::kHeaderBytes) != len - logrec::kHeaderBytes) break;
    uint32_t epoch = 0;
    uint8_t n = 0;
    if (logrec::decodeBatch(buf, len, epoch, samples, n) == 0) break;
    info.records += n;
    info.lastEpoch = epoch + (n - 1u) * logrec::kMinuteSeconds;
    offset += static_cast<uint32_t>(len);
  }
  info.goodBytes = offset;
  info.torn = offset < total;
  f.close();
  return info;
}

void Log::addSecond(uint32_t utcS, const logrec::Reading& r) {
  const uint32_t minute = utcS - utcS % logrec::kMinuteSeconds;
  if (accActive_ && minute != acc_.minuteEpoch) closeMinute();
  if (!accActive_) {
    logrec::accReset(acc_, minute, bootFlags_);
    bootFlags_ = 0;  // boot flags apply to the first minute only
    accActive_ = true;
  }
  logrec::accAddSecond(acc_, r);
}

void Log::closeMinute() {
  logrec::Sample s{};
  if (logrec::accClose(acc_, s)) appendRecord(acc_.minuteEpoch, s);
  accActive_ = false;
}

// Records go to the batch buffer. A switch of file first writes the buffer to the old file, so
// a batch never straddles two files. The older file is erased before the switch (design 9.2).
void Log::appendRecord(uint32_t epoch, const logrec::Sample& s) {
  const logrec::Append a = logrec::rotationAppend(rotation_, cfg::kLogRecordsPerFile);
  if (a.target != batchFile_ && batch_.count > 0) writeBatch(batchFile_);
  if (a.eraseTarget) LittleFS.remove(kFiles[a.target]);
  batchFile_ = a.target;
  if (logrec::batchPush(batch_, epoch, s)) writeBatch(batchFile_);
}

void Log::writeBatch(uint8_t index) {
  uint8_t buf[logrec::kMaxBatchBytes];
  const size_t n = logrec::batchFlush(batch_, buf, sizeof(buf));
  if (n == 0) return;
  File f = LittleFS.open(kFiles[index], FILE_APPEND);
  if (!f || f.write(buf, n) != n) {
    writeErrors_++;
    Serial.println("WARNING: minute log write failed");
  }
  f.close();
}

bool Log::flushPartial(uint32_t nowS) {
  if (!logrec::flushDue(batch_.count > 0, hasFlushed_, nowS, lastFlushS_, cfg::kLogFlushMinIntervalS)) {
    return false;
  }
  writeBatch(batchFile_);
  hasFlushed_ = true;
  lastFlushS_ = nowS;
  return true;
}

size_t Log::readFile(uint8_t index, uint32_t offset, uint8_t* buf, size_t n) const {
  File f = LittleFS.open(kFiles[index & 1u], FILE_READ);
  if (!f || !f.seek(offset)) return 0;
  return f.read(buf, n);
}

}  // namespace minute_log
