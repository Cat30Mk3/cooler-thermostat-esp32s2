#include "log_export.h"

#include <stdio.h>
#include <string.h>

namespace log_export {
namespace {

struct FileReader {
    const minute_log::Log* log;
    uint8_t index;
};

size_t readThunk(void* ctx, uint32_t offset, uint8_t* buf, size_t n) {
    const FileReader* f = static_cast<const FileReader*>(ctx);
    return f->log->readFile(f->index, offset, buf, n);
}

// Yields every stored record in time order: the older file first, then the current file.
class RecordStream {
 public:
    explicit RecordStream(const minute_log::Log& log) {
        const uint8_t current = log.currentFile();
        readers_[0].log = &log;
        readers_[0].index = static_cast<uint8_t>(1 - current);
        readers_[1].log = &log;
        readers_[1].index = current;
    }

    bool next(logrec::Record& r) {
        while (stage_ < 2) {
            if (logrec::recordNext(cursors_[stage_], readThunk, &readers_[stage_], r)) {
                return true;
            }
            stage_++;
        }
        return false;
    }

 private:
    logrec::CsvCursor cursors_[2]{};
    FileReader readers_[2]{};
    uint8_t stage_ = 0;
};

// Local UTC offset in seconds at a UTC instant. Offsets are derived from the zone rules,
// so each CSV row uses the offset in force at its own time.
int32_t offsetAt(const tzone::Parsed& zone, uint32_t epoch) {
    const tzone::Civil local = tzone::utcToLocal(epoch, zone);
    return static_cast<int32_t>(tzone::civilToEpochNaive(local) - static_cast<int64_t>(epoch));
}

// Writes a value, or null when the channel has no value.
int fmtValue(bool has, int32_t v, char* out, size_t cap) {
    if (!has) {
        return snprintf(out, cap, "null");
    }
    return snprintf(out, cap, "%ld", static_cast<long>(v));
}

void emitPoint(const logrec::DisplayPoint& p, uint8_t ch1, uint8_t ch2, bool first,
               log_export::SinkFn sink, void* ctx) {
    int32_t v1 = 0;
    int32_t v2 = 0;
    const bool has1 = logrec::channelValue(p, ch1, v1);
    const bool has2 = logrec::channelValue(p, ch2, v2);
    char s1[16];
    char s2[16];
    fmtValue(has1, v1, s1, sizeof(s1));
    fmtValue(has2, v2, s2, sizeof(s2));
    char buf[64];
    const int n = snprintf(buf, sizeof(buf), "%s[%lu,%s,%s]", first ? "" : ",",
                           static_cast<unsigned long>(p.epoch), s1, s2);
    if (n > 0) {
        sink(ctx, buf, static_cast<size_t>(n));
    }
}

logrec::Record g_summaryRecords[kSummaryRecordsMax];

}  // namespace

void streamCsv(const minute_log::Log& log, const tzone::Parsed& zone, SinkFn sink, void* ctx) {
    char line[logrec::kCsvLineMax];
    size_t n = logrec::csvHeader(line, sizeof(line));
    sink(ctx, line, n);

    RecordStream records(log);
    logrec::Record r;
    while (records.next(r)) {
        n = logrec::csvRow(r, offsetAt(zone, r.epoch), line, sizeof(line));
        sink(ctx, line, n);
    }
}

void writeTrendJson(const minute_log::Log& log, const tzone::Parsed& zone, uint32_t nowEpoch,
                    uint32_t fromEpoch, uint32_t toEpoch, uint8_t ch1, uint8_t ch2,
                    SinkFn sink, void* ctx) {
    char head[128];
    const int n = snprintf(head, sizeof(head), "{\"now\":%lu,\"o\":%ld,\"s1\":%ld,\"s2\":%ld,\"p\":[",
                           static_cast<unsigned long>(nowEpoch),
                           static_cast<long>(offsetAt(zone, nowEpoch)),
                           static_cast<long>(logrec::channelScale(ch1)),
                           static_cast<long>(logrec::channelScale(ch2)));
    if (n > 0) {
        sink(ctx, head, static_cast<size_t>(n));
    }

    logrec::Decimator dec;
    logrec::decimatorReset(dec);
    RecordStream records(log);
    logrec::Record r;
    logrec::DisplayPoint p;
    bool first = true;
    while (records.next(r)) {
        if (r.epoch < fromEpoch) {
            continue;
        }
        if (r.epoch >= toEpoch) {
            break;
        }
        if (logrec::decimatorPush(dec, r, p)) {
            emitPoint(p, ch1, ch2, first, sink, ctx);
            first = false;
        }
    }
    if (logrec::decimatorFinish(dec, p)) {
        emitPoint(p, ch1, ch2, first, sink, ctx);
    }
    sink(ctx, "]}", 2);
}

bool daySummary(const minute_log::Log& log, const tzone::Parsed& zone, int64_t dayIndex,
                logrec::Summary& out) {
    uint32_t from = 0;
    uint32_t to = 0;
    logrec::localDayBounds(dayIndex, zone, from, to);
    const uint32_t leadFrom = from >= logrec::kMinuteSeconds ? from - logrec::kMinuteSeconds : 0;

    size_t count = 0;
    RecordStream records(log);
    logrec::Record r;
    while (records.next(r)) {
        if (r.epoch < leadFrom) {
            continue;
        }
        if (r.epoch >= to) {
            break;
        }
        if (count == kSummaryRecordsMax) {
            return false;
        }
        g_summaryRecords[count++] = r;
    }
    out = logrec::summarize(g_summaryRecords, count, from, to);
    return true;
}

}  // namespace log_export
