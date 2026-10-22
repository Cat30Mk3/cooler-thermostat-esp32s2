#include "temp_sensor.h"

#include <Arduino.h>

#include "config.h"

TempSensor::TempSensor()
    : oneWire_(cfg::kPinDs18b20),
      sensors_(&oneWire_),
      requestTask_(cfg::kSensorRequestMs, 0),
      rescanTask_(cfg::kSensorRescanMs, 0),
      awaiting_(false),
      readAtMs_(0),
      rawC_(cfg::kTempDisconnectedC),
      valid_(false) {}

void TempSensor::begin() {
  sensors_.begin();
  sensors_.setWaitForConversion(false);  // keeps the loop responsive during conversion
}

bool TempSensor::service(uint32_t nowMs) {
  if (!awaiting_) {
    if (sensors_.getDeviceCount() == 0 && rescanTask_.due(nowMs)) {
      sensors_.begin();
      sensors_.setWaitForConversion(false);
    }
    if (requestTask_.due(nowMs)) {
      sensors_.requestTemperatures();
      readAtMs_ = nowMs + cfg::kSensorReadDelayMs;
      awaiting_ = true;
    }
    return false;
  }

  if (static_cast<int32_t>(nowMs - readAtMs_) < 0) return false;

  awaiting_ = false;
  rawC_ = sensors_.getTempCByIndex(0);
  valid_ = faults::isTempReadValid(rawC_);
  faults_.report(valid_);
  return true;
}
