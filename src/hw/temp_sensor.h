#pragma once
// DS18B20 on the 1-Wire bus, read without blocking (design section 3, D-50).
// A request is sent every kSensorRequestMs and read kSensorReadDelayMs later.

#include <DallasTemperature.h>
#include <OneWire.h>
#include <stdint.h>

#include "faults.h"
#include "scheduler.h"

class TempSensor {
 public:
  TempSensor();

  void begin();

  // Runs the request/read cycle. Returns true on the call that finishes a read;
  // lastRawC() and lastValid() then describe that read.
  bool service(uint32_t nowMs);

  float lastRawC() const { return rawC_; }
  bool lastValid() const { return valid_; }
  bool faulted() const { return faults_.faulted(); }

 private:
  OneWire oneWire_;
  DallasTemperature sensors_;
  scheduler::PeriodicTask requestTask_;
  scheduler::PeriodicTask rescanTask_;
  faults::SensorFaultCounter faults_;
  bool awaiting_;
  uint32_t readAtMs_;
  float rawC_;
  bool valid_;
};
