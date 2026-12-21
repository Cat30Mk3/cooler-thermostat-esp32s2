# Enhancement 001: Startup success indicator

- **Issue:** [#1 Startup Success Indicator](https://github.com/Cat30Mk3/cooler-thermostat-esp32s2/issues/1)
- **Status:** done (verified on hardware 2026-12-21)
- **Version:** 0.6.0
- **Branch:** main

## Problem

After a restart or power cycle there is no visible sign that the system booted.

## Proposed solution

On start or reboot, alternate the red and yellow LEDs:

1. Red on for 500 ms
2. Red off for 500 ms
3. Yellow on for 500 ms
4. Yellow off for 500 ms

Repeat until initialization completes, then hold for 5 s. After the hold, the LEDs run as designed (alarm code on red, AP state on yellow).

## Scope

- In scope: startup LED pattern, timing constants, native tests.
- Out of scope: a separate startup-complete tone, a web page status, and any change to alarm logic.

## Design notes

- Pure logic: `lib/StartupIndicator` (`startup_indicator.h`/`.cpp`), no Arduino calls.
- Constants: `kStartupStepMs = 500`, `kStartupHoldMs = 5000` in `lib/Globals/src/config.h`.
- `setup()` records `g_initDoneMs` at the end of init. `loop()` drives the LEDs while the indicator is active and skips the alarm LED task during that window. When the window ends, the AP LED is resynced to the AP state.

## Risks

- The web portal calls `setApLed` when the AP opens or closes. During the hold, the indicator overrides yellow. The resync after the hold corrects it.
- Time before `g_initDoneMs` reads as inactive (unsigned arithmetic), so it cannot run early.

## Verification

- [x] Compiled: `lolin_esp32s2_mini`, no project warnings (OneWire third-party warnings only)
- [x] Unit tested: `test_startup_indicator` 6/6, full native suite passes
- [x] Verified on hardware (user, 2026-12-21: LEDs flash on startup)

## Limitations

- The LEDs are off during `setup()` itself. The indicator starts when `setup()` finishes, so the visible pattern begins a short time after power-on.
- The alternation was not measured with a scope; the user confirmed it visually.
