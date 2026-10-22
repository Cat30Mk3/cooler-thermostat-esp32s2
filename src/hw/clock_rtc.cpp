#include "clock_rtc.h"

bool ClockRtc::begin() {
  present_ = rtc_.begin(&Wire);
  return present_;
}

bool ClockRtc::read(DateTime& out) {
  if (!present_) return false;
  out = rtc_.now();
  return true;
}

void ClockRtc::set(const DateTime& t) {
  if (present_) rtc_.adjust(t);
}
