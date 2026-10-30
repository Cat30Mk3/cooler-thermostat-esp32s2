#include "board_io.h"

#include <Arduino.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

#include "config.h"

namespace board_io {
namespace {

volatile bool g_apEdge = false;
bool g_apPending = false;
uint32_t g_apEdgeMs = 0;

void IRAM_ATTR onApFalling() { g_apEdge = true; }

}  // namespace

void driveSafeOutputs() {
  pinMode(cfg::kPinCoolerGate, OUTPUT);
  digitalWrite(cfg::kPinCoolerGate, LOW);
  pinMode(cfg::kPinAlarmLed, OUTPUT);
  digitalWrite(cfg::kPinAlarmLed, LOW);
  pinMode(cfg::kPinApLed, OUTPUT);
  digitalWrite(cfg::kPinApLed, LOW);
  pinMode(cfg::kPinHeartbeatLed, OUTPUT);
  digitalWrite(cfg::kPinHeartbeatLed, LOW);
}

void startWatchdog() {
  // The Arduino core may already run the task watchdog with its own timeout.
  // Deinit fails harmlessly if it is not running.
  esp_task_wdt_deinit();
  const esp_err_t err = esp_task_wdt_init(cfg::kWatchdogTimeoutS, true);
  if (err != ESP_OK) Serial.printf("Watchdog init failed (%d)\n", static_cast<int>(err));
  esp_task_wdt_add(nullptr);  // subscribe the loop task; harmless if already subscribed
}

void feedWatchdog() { esp_task_wdt_reset(); }

const char* resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "external reset";
    case ESP_RST_SW: return "software reset";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "SDIO";
    default: return "unknown";
  }
}

bool resetWasTaskWatchdog() { return esp_reset_reason() == ESP_RST_TASK_WDT; }

bool apButtonHeldNow() {
  pinMode(cfg::kPinApButton, INPUT_PULLUP);
  return digitalRead(cfg::kPinApButton) == LOW;
}

void attachApButton() {
  pinMode(cfg::kPinApButton, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(cfg::kPinApButton), onApFalling, FALLING);
}

bool apButtonPressed(uint32_t nowMs) {
  if (g_apEdge) {
    g_apEdge = false;
    g_apEdgeMs = nowMs;
    g_apPending = true;
  }
  if (g_apPending && nowMs - g_apEdgeMs >= cfg::kApDebounceMs) {
    g_apPending = false;
    return digitalRead(cfg::kPinApButton) == LOW;
  }
  return false;
}

void setCooler(bool on) { digitalWrite(cfg::kPinCoolerGate, on ? HIGH : LOW); }
void setAlarmLed(bool on) { digitalWrite(cfg::kPinAlarmLed, on ? HIGH : LOW); }
void setHeartbeat(bool on) { digitalWrite(cfg::kPinHeartbeatLed, on ? HIGH : LOW); }
void setApLed(bool on) { digitalWrite(cfg::kPinApLed, on ? HIGH : LOW); }

}  // namespace board_io
