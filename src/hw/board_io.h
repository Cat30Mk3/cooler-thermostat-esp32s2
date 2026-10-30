#pragma once
// Board pins that are driven directly, the heartbeat, the AP button, the hardware
// watchdog and the reset reason.

#include <stdint.h>

namespace board_io {

// Drives the cooler gate LOW and sets the LED outputs off. Call first in setup().
void driveSafeOutputs();

// Starts the task watchdog (config kWatchdogTimeoutS, panic on timeout) for the loop task.
void startWatchdog();
void feedWatchdog();

const char* resetReasonText();

// True if the last reset was a task watchdog (the loop stopped feeding it).
bool resetWasTaskWatchdog();

// Raw read of the AP button (active LOW) for boot-time choices. Call before attachApButton().
bool apButtonHeldNow();

// Configures the AP button (INPUT_PULLUP) and its falling-edge interrupt.
void attachApButton();

// Returns true once per confirmed press. The interrupt only sets a flag; the press
// is confirmed kApDebounceMs later, when the pin is still LOW.
bool apButtonPressed(uint32_t nowMs);

void setCooler(bool on);
void setAlarmLed(bool on);
void setHeartbeat(bool on);
void setApLed(bool on);  // yellow: on while the web AP is open (design 11.1)

}  // namespace board_io
