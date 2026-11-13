#pragma once
// Minute log on the LittleFS "log" partition (design 9.2, 9.4). Two files hold the minute
// records. All calls run from loop() (tasks and the web server), so no locking is needed.

#include <stddef.h>
#include <stdint.h>

#include "log_record.h"

namespace minute_log {

class Log {
 public:
  // Mounts the partition (formats it if it cannot be mounted), checks both files, cuts off any
  // torn tail and selects the current file. `bootFlags` (for example bit 2, watchdog reset) are
  // added to the first minute recorded after boot. Returns false if the partition is unusable.
  bool begin(uint16_t bootFlags);

  // Adds one 1 s reading for UTC second `utcS`. A change of minute closes the previous minute.
  void addSecond(uint32_t utcS, const logrec::Reading& r);

  // Writes the pending partial batch when a flush is due (D-38, risk 33). Returns true if written.
  bool flushPartial(uint32_t nowS);

  // Path of file `index` (0 or 1).
  static const char* path(uint8_t index);

  // Reads `n` bytes at `offset` of file `index` into `buf`. Used by the CSV and trend readers.
  size_t readFile(uint8_t index, uint32_t offset, uint8_t* buf, size_t n) const;

  // File that receives new records, its record count, and the count of failed flash writes.
  uint8_t currentFile() const { return rotation_.current; }
  uint32_t recordsInCurrent() const { return rotation_.count; }
  uint32_t writeErrors() const { return writeErrors_; }

 private:
  struct FileInfo {
    uint32_t records;
    uint32_t lastEpoch;   // UTC epoch of the last record
    uint32_t goodBytes;   // length up to the last batch with a valid CRC
    bool torn;            // true when bytes follow the last good batch
  };

  FileInfo scan(uint8_t index);
  void closeMinute();
  void appendRecord(uint32_t epoch, const logrec::Sample& s);
  void writeBatch(uint8_t index);

  logrec::MinuteAcc acc_{};
  bool accActive_ = false;
  logrec::BatchBuffer batch_{};
  logrec::Rotation rotation_{};
  uint8_t batchFile_ = 0;
  uint16_t bootFlags_ = 0;
  bool hasFlushed_ = false;
  uint32_t lastFlushS_ = 0;
  uint32_t writeErrors_ = 0;
};

}  // namespace minute_log
