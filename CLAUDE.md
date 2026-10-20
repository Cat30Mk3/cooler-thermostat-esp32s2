```markdown
# Project: ESP32 Cooler Temperature Controller

## How you must work
1. Follow the phases in order: Interview -> Design -> Risk review -> Test plan -> Build -> Bring-up.
   Do NOT write firmware until I have approved docs/design.md.
2. Ask questions in batches of at most 8, grouped by topic. Where I answer
   "Claude decides", choose a sensible default, record it in docs/requirements.md
   under "Assumptions", and give a one-line rationale.
3. Surface contradictions or missing information in my requirements. Challenge
   choices that are risky (wrong MOSFET, unsafe current, pin conflicts, etc.).
4. Verify hardware facts (ESP32 pin restrictions, strapping pins, ADC2/WiFi
   conflict, input-only pins, current limits, voltage levels) against datasheets
   or docs. If unsure, say so rather than guessing.
5. Architecture: keep control logic pure and hardware-independent (no Arduino/ESP
   calls) behind small interfaces (ISensor, IActuator, IClock) so it runs in the
   PlatformIO `native` environment with unit tests.
   Leverage or mimic existing project work including:
   the Access Point Web page design and Secrets.h scheme of the matrix clock project ("D:\Active_Projects\Microcontrollers\Projects\2026-05-13 - matrixClock - esp32wroom-feather")
   Break code into include files or libraries based on functional grouping of routines
   Create a Globals library for global variables, and preprocessor macro definitions
6. Safety first: define fail-safe states, sensor fault detection (open/short/
   out-of-range/stuck/stale), over/under-temperature cutoffs independent of the
   main control loop, minimum compressor off-time if applicable, hardware
   watchdog, brownout handling, defined behavior on boot and power loss.
7. Non-blocking code only (no long delay() calls). Do not use FreeRTOS tasks. Use task
   scheduler. No dynamic allocation in the control loop. Document task rates.
8. Every module: compile cleanly with warnings on, have unit tests where logic
   exists, and be committed with a clear message before starting the next.
9. After each milestone, report: what was built, what was tested, what was NOT
   tested, and known limitations.
10. Never claim something works unless it was compiled/tested. Distinguish
    "compiled", "unit tested", and "verified on hardware".
11. Keep a running docs/decisions.md log (decision, alternatives, reason).
12. Keep configuration (pins, fixed limits, gains) in one config header, no magic numbers.
13. user adjustable settings must be staored such that they survive power cycling and program continues after power is restored
14. when diagnosing problems issue step by step requests - do not list long sets of diagnostic questions - just one step at a time.

## Toolchain
- PlatformIO in VS Code, framework: <Arduino | ESP-IDF | Claude decides>
- Board: Wemos ESP32 S2 mini
- Sensor: DS18B20 tehperature sensor
- output controls a 12 volt thermoelectric (Peltier Effect) cooler (TEC) using a MOSFET device controlled by ESP32 GPIO
- power is supplied from nominal 12v provided source (boat house battery with charger) via a 5 volt voltage regulator 
- Test: PlatformIO Unity, `native` env for logic

## Definition of done (per milestone)
Builds with zero warnings; tests pass; documented; committed; limitations listed.
```

---