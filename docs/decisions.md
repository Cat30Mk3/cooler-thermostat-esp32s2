# Decision Log

Format: decision, alternatives considered, reason.

| ID | Date | Decision | Alternatives | Reason |
|---|---|---|---|---|
| D-01 | 2026-10 | Arduino framework on PlatformIO (`espressif32@6.3.2`) | ESP-IDF | User preference. Reuses matrix clock project code. |
| D-02 | 2026-10 | Local git repo now. GitHub later. | GitHub repo now | User decision. |
| D-03 | 2026-10 | On/off hysteresis control, band 3.0–5.0 °C default | PWM, PID, auto-tuning | Simple and robust (section 13). Auto-tuning rejected (section 10). |
| D-04 | 2026-10 | Low-voltage cut-off in Phase 1, default 11.5 V | Phase 2 (section 6) | User decision. Battery protection is needed early. |
| D-05 | 2026-10 | DS18B20 data line on GPIO 6 | GPIO 5 (earlier label) | Bench test showed the wiring was on GPIO 6. The label was wrong. |
| D-06 | 2026-10 | Replacement ACS712 sensor (5 A, 185 mV/A) | Keep original | Original read about 148 mV/A, which fits no ACS712 variant. Likely defective clone. |
| D-07 | 2026-10 | Control logic kept pure and hardware-independent. Tested in PlatformIO `native` env. | Logic mixed with Arduino calls | CLAUDE.md rule 5. |
| D-08 | 2026-10 | Blue cooling LED wired to MOSFET drain, no GPIO | Driven from a GPIO | User decision. Shows MOSFET state without using a pin. |
| D-09 | 2026-10 | No FreeRTOS tasks. Cooperative scheduler on `millis()`. | FreeRTOS tasks | CLAUDE.md rule 7. |
| D-10 | 2026-10 | Settings stored in flash so they survive power loss | RAM only | Section 14 Phase 1 and CLAUDE.md rule 13. |
| D-11 | 2026-10 | Heating never used. Slide switch stays in COOL. | Heat mode | Section 2. |
| D-12 | 2026-10 | Hard limits (1.0 °C, 6.0 °C) adjustable, stored in flash, defaults on first startup | Hard-coded in Globals | User decision. Lets the user change safety limits without reflashing. |
| D-13 | 2026-10 | Min setpoint ≥ low hard + 1.0 °C; max setpoint ≤ high hard − 1.0 °C | Free range | User decision. Keeps the control band inside the hard limits. |
| D-14 | 2026-10 | Low-voltage cut-off 11.5 V, restore at 12.5 V | Single threshold | Gap avoids rapid cycling when the battery sags under load. |
| D-15 | 2026-10 | 48 h log kept in flash, written in batches | RAM only, reset on power loss | User decision. Batch writes limit flash wear. |
| D-16 | 2026-10 | Sensor fault after 10 consecutive failed or invalid DS18B20 reads | 3 reads | User decision. Avoids false alarms from single bad reads. |
| D-17 | 2026-10 | Failure-to-cool alarm after 60 min of cooler ON without a 0.5 °C fall | 30 or 90 min | User decision. |
| D-18 | 2026-10 | Built-in LED (GPIO 15) shows a heartbeat | Mirror cooling state, off | User decision. |
| D-19 | 2026-10 | Six settings survive power loss (setpoints, safety limits, LVC, mode, manual state, time zone) | Subset | User decision. Matches section 10 resume requirement. |
| D-20 | 2026-10 | Phase 4 narrowed: graphs of temperature, 12 V, current, power at 5-min resolution, duty-cycle summary, CSV export. Ambient sensor deferred. | Full Phase 4 as written; summary and CSV only | User decision. Minute data still stored. Hand-written canvas plot because no internet for a chart library. |
| D-21 | 2026-10 | (proposed) 48 h log in flash: two alternating LittleFS files of 24 h each, batch append every 10 min, CRC per batch. Supersedes A9 (RAM). | Log in RAM (29 KB); NVS blobs | Board has 4 MB flash and 320 KB RAM. Flash survives a reset. Batch append limits wear. Design section 9. Batch length set by D-38. |
| D-22 | 2026-10 | (proposed) Pure control with fixed precedence: boot, sensor fault, voltage fault, LVC lockout, low hard limit, manual, auto hysteresis. First match wins. | Manual overrides safety | Fail-safe rule (section 12). Design section 4.2. |
| D-23 | 2026-10 | (proposed) LVC trip and restore require 10 s continuous condition. | Instant trip | Bring-up shows 11.25–11.37 V dips at switch-on. Design section 4.3. |
| D-24 | 2026-10 | (proposed) Alarm LED flash codes: count of blinks, priority order, cycled. Seven codes plus boot warning. Confirmed Q8. | Single code only; colour codes | User requires multiple simultaneous alarms. Design section 7. |
| D-25 | 2026-10 | (proposed) Watchdog: task WDT, 10 s, fed each pass. Reset reason logged, not alarmed. MOSFET default-off by pull-down. | RTC WDT; no watchdog | CLAUDE rule 6 and section 12. Design section 6. API to check at build. |
| D-26 | 2026-10 | (proposed) Non-blocking DS18B20: conversion requested, read 800 ms later. No `requestTemperatures()` blocking call. | Reuse matrix clock blocking read | Loop must not block (CLAUDE rule 7). Design section 3. |
| D-27 | 2026-10 | (proposed) AP: 30 s open waiting for first client, 5 min inactivity after. Fixed PIN and WPA2 passphrase in `secrets.h`. Confirmed Q1, Q2. | Random PIN shown on display (matrix clock) | No display on the cooler. Design section 11.1. |
| D-28 | 2026-10 | (proposed) Portal engine copied from matrix clock `AP_Config_Portal`. | Shared library across repos | Separate repos. Engine contract forbids project globals, so it ports cleanly. |
| D-29 | 2026-10 | (proposed) Phase 1 adjusts settings by serial command. Phase 2 adds web pages. | Web pages in Phase 1 | Lets Phase 1 prove persistence without the AP. Design section 8.4. |
| D-30 | 2026-10 | (proposed) Failure to cool: alarm only, control continues. Confirmed Q7. | Force OFF on failure to cool | A dead cooler should not drain the battery. Design section 4.5. |
| D-31 | 2026-10 | (proposed) Stuck-sensor detector omitted. Failure-to-cool covers the realistic case. | Stuck-value rule | Cooler cycles in a 2 °C band, so a stuck-value rule risks false alarms. Design section 5. |
| D-32 | 2026-10 | (proposed) Temperature offset (±3.0 °C) added as a seventh persisted setting, applied to control and display. Confirmed Q3. | No offset | Section 11 requires calibration. Design section 8.2. |
| D-33 | 2026-10 | Factory reset restores all settings to firmware defaults (hard limits, LVC, offset and time zone included). Energy totals, log and DS3231 time are kept. Confirmation required. | Control settings only | User decision (Q4). Design section 8.3. |
| D-34 | 2026-10 | Energy totals survive power loss, saved every 15 min. "No-control energy" = mean measured ON power × elapsed time. | Totals in RAM only; other definitions of no-control energy | User decisions (Q5, Q6). |
| D-35 | 2026-10 | (proposed) Main page shows the active alarm list in LED priority order, or "No Alarm". Read from the same alarm set as the LED. Page polls a JSON status endpoint every 2 s. | Separate alarm page; server push | User requirement (alarm list on the web page, main page preferred). Design section 11.3. |
| D-36 | 2026-10 | OTA firmware update is required, Phase 5. Upload over the AP (login required), two app slots with rollback, settings, energy and log untouched. Partition layout fixed in Phase 1 so no later erase is needed. | OTA optional (requirement section 9 "nice to have"); USB-only updates | User decision (final review): physical reprogramming will be difficult after installation. Design section 16. |
| D-37 | 2026-10 | (proposed) Secure boot and flash encryption not enabled. OTA images unsigned. Protection is the AP login only. | Enable secure boot and/or flash encryption | On the ESP32-S2 these burn eFuses irreversibly and fix the device to one signing key. Design section 16.5. |
| D-38 | 2026-10 | CSV and graph requests first flush the partial batch to flash. Fan shares the MOSFET-switched 12 V supply with the TEC, so it is off whenever cooling is off (requirement met, no hardware change). Enclosure keeps USB reachable for recovery. Log batch length 10 min (144 appends/day, at most 10 min lost on power cut). | 15 min (96/day), 5 min (288/day), 1 min (1440/day) | User decisions (review points 4, 10, 11; section 10; OTA recovery). The 15-min value was recorded in error before the user chose; corrected. |
| D-39 | 2026-10 | Cooling is logged per minute as on-seconds (uint8, 0–60) plus an output-ON bit at the minute close. Cycles per day are counted from minute-close states. ON periods inside one clock minute are not counted (user chose this limitation over a per-minute ON-start count). | Per-minute ON-start count byte (exact cycles, 130-byte batch) | User decision on cooling representation and cycle counting. Design 9.3 and 9.5. |
