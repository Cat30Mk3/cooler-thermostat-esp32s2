#pragma once
// DS3231 real-time clock on I2C (design section 1, 5 and 6.2).

#include <RTClib.h>

class ClockRtc {
 public:
  // Returns true if the DS3231 acknowledges on the bus. Wire must already be started.
  bool begin();
  bool present() const { return present_; }

  // False if the device is absent. out holds the time on success.
  bool read(DateTime& out);

  void set(const DateTime& t);

 private:
  RTC_DS3231 rtc_;
  bool present_ = false;
};
