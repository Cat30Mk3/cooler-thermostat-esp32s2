#pragma once
// Readers over the minute log for the web portal: CSV download, trend data and the
// Today/Yesterday summary (design 9.5, 11.7). Output goes through a sink callback so the
// portal can send it in chunks. Trend and summary read RAM only; the CSV reads flash.

#include <stddef.h>
#include <stdint.h>

#include "log_record.h"
#include "minute_log.h"

namespace log_export {

// Receives output in order. `data` is valid only for the duration of the call.
typedef void (*SinkFn)(void* ctx, const char* data, size_t n);

// Writes the whole minute log as CSV: the header, then one line per stored record.
void streamCsv(const minute_log::Log& log, const tzone::Parsed& zone, SinkFn sink, void* ctx);

// Writes the trend JSON for records in [fromEpoch, toEpoch), averaged into 5-minute points.
// `ch1` and `ch2` are channel codes (kChannelNone to skip). `nowEpoch` is the UTC time of
// the request (0 if the clock is not valid); the labels use the offset at that time.
void writeTrendJson(const minute_log::Log& log, const tzone::Parsed& zone, uint32_t nowEpoch,
                    uint32_t fromEpoch, uint32_t toEpoch, uint8_t ch1, uint8_t ch2,
                    SinkFn sink, void* ctx);

// Summary of today or yesterday (dayIndex from tzone::localDayIndex), read from the running
// day accumulators. Today's figures are "so far". Returns false for any other day or while the
// day state is not ready.
bool daySummary(const minute_log::Log& log, int64_t dayIndex, logrec::Summary& out);

}  // namespace log_export
