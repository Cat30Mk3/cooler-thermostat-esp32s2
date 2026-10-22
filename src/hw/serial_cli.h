#pragma once
// Serial command line (design section 8.4) and the periodic status line (design section 6.4).
// Non-blocking: service() reads whatever bytes are waiting and runs complete lines.

#include <stddef.h>

#include "app_state.h"
#include "clock_rtc.h"
#include "nvs_store.h"

namespace serial_cli {

class Console {
 public:
  Console(app::Live& live, NvsStore& store, ClockRtc& clock);

  void service();

 private:
  void runLine(char* line);
  void cmdGet(char* tok[], size_t n);
  void cmdSet(char* tok[], size_t n);
  void cmdCal(char* tok[], size_t n);
  void cmdClock(char* tok[], size_t n);
  void cmdFactoryReset();
  void doFactoryReset();

  app::Live& live_;
  NvsStore& store_;
  ClockRtc& clock_;
  char line_[96];
  size_t len_;
  bool overflow_;
  bool awaitingReset_;
};

// One line: time, temperature, 12 V, current, power, cooler, mode, alarms, clock.
void printStatus(const app::Live& live);

}  // namespace serial_cli
