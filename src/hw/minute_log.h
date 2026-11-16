#pragma once
// Minute log on the LittleFS "log" partition (design 9.2, 9.4). Two files hold the minute
// records. All calls run from loop() (tasks and the web server), so no locking is needed.

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "log_record.h"
#include "timezone.h"

namespace minute_log {

// The Log is a single global object: the trend ring points into its own storage, so it must not be copied.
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

  // Writes the pending batch now, ignoring the flush interval. Used before a planned reboot.
  // The minute still open in RAM is not written. Returns true if written.
  bool flushNow(uint32_t nowS);

  // Sets the zone used for the local-day summaries. They are rebuilt from flash on the next addSecond.
  void setZone(const tzone::Parsed& zone);

  // Path of file `index` (0 or 1).
  static const char* path(uint8_t index);

  // Reads `n` bytes at `offset` of file `index` into `buf`. Used by the CSV reader.
  size_t readFile(uint8_t index, uint32_t offset, uint8_t* buf, size_t n) const;

  // File that receives new records, its record count, and the count of failed flash writes.
  uint8_t currentFile() const { return rotation_.current; }
  uint32_t recordsInCurrent() const { return rotation_.count; }
  uint32_t writeErrors() const { return writeErrors_; }

  // Closed 5-minute trend points, oldest first (RAM copy, no flash read).
  const logrec::DisplayRing& trend() const { return trend_; }
  // The open 5-minute bucket, not yet in trend(). False if none is open.
  bool trendOpenPoint(logrec::DisplayPoint& out) const;

  // True once the day summaries match the stored records. False after setZone until the next addSecond.
  bool dayReady() const { return haveDay_; }
  // Local day index of today, and the summaries for today and yesterday.
  int64_t todayIndex() const { return todayIdx_; }
  const logrec::DayAccumulator& today() const { return today_; }
  const logrec::DayAccumulator& yesterday() const { return yesterday_; }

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
  // Feeds one record to the trend ring and the day summaries. Records must be ascending.
  void feed(const logrec::Record& r);
  // Moves the day state to the day of `nowS`. A backward step of the clock triggers a rebuild.
  void syncDay(uint32_t nowS);
  void startDay(int64_t dayIdx);
  // Rebuilds the trend ring and the day summaries from flash and the pending batch.
  void rebuild(uint32_t nowS);

  logrec::MinuteAcc acc_{};
  bool accActive_ = false;
  logrec::BatchBuffer batch_{};
  logrec::Rotation rotation_{};
  uint8_t batchFile_ = 0;
  uint16_t bootFlags_ = 0;
  bool hasFlushed_ = false;
  uint32_t lastFlushS_ = 0;
  uint32_t writeErrors_ = 0;

  tzone::Parsed zone_{};
  logrec::DisplayPoint trendStore_[cfg::kTrendPointsMax]{};
  logrec::DisplayRing trend_{trendStore_, cfg::kTrendPointsMax};
  logrec::Decimator dec_{};
  logrec::DayAccumulator today_{};
  logrec::DayAccumulator yesterday_{};
  int64_t todayIdx_ = 0;
  bool haveDay_ = false;
};

}  // namespace minute_log
