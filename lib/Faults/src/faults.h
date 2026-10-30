#pragma once
// Input validity checks and the alarm code set (design sections 5 and 7).

#include <stdint.h>

namespace faults {

// Alarm code k is bit k of an AlarmMask. Bit 0 is unused.
enum AlarmCode : uint8_t {
  kAlarmSensor = 1,       // DS18B20 sensor fault
  kAlarmLvc = 2,          // low-voltage cutoff active
  kAlarmTempLow = 3,      // temperature below lowHard
  kAlarmTempHigh = 4,     // above highHard for 30 min
  kAlarmFailToCool = 5,   // cooler ON 60 min with no 0.5 C fall
  kAlarmClock = 6,        // clock year invalid
  kAlarmVoltage = 7,      // 12 V outside 6-16 V
  kAlarmWatchdogLatch = 8,  // reset by a task watchdog; cleared after 1 min uptime (D-75)
};

using AlarmMask = uint32_t;

constexpr AlarmMask alarmBit(uint8_t code) { return static_cast<AlarmMask>(1u) << code; }
constexpr bool alarmActive(AlarmMask mask, uint8_t code) { return (mask & alarmBit(code)) != 0u; }

// Display priority: the red LED cycle and the web alarm list both use this order.
constexpr uint8_t kAlarmPriority[] = {kAlarmWatchdogLatch, kAlarmSensor, kAlarmLvc, kAlarmTempLow,
                                      kAlarmTempHigh,      kAlarmFailToCool, kAlarmClock, kAlarmVoltage};
constexpr uint8_t kAlarmCount = sizeof(kAlarmPriority) / sizeof(kAlarmPriority[0]);

// Short name for the serial STATUS line, e.g. "SENSOR".
const char* alarmName(uint8_t code);
// Full title for the web page, e.g. "Temperature sensor fault".
const char* alarmTitle(uint8_t code);

bool isTempReadValid(float tempC);
bool isVoltsValid(float volts);
bool isCurrentValid(float amps);
bool isClockValid(int year);

// Counts consecutive bad sensor reads. A single good read clears the count.
class SensorFaultCounter {
 public:
  void report(bool readValid);
  bool faulted() const;
  uint8_t badCount() const;

 private:
  uint8_t bad_ = 0;
};

}  // namespace faults
