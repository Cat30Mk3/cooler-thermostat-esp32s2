# Cooler Thermostat Test Plan

Status: **draft, awaiting approval** (design section 17 gate: the risk review and test plan must be approved before Phase 1 firmware).
Inputs: [design.md](./design.md) (sections 4–10, 13, 15), [requirements.md](./requirements.md), [requirements-input.md](./requirements-input.md) (section 15 acceptance).

---

## 0. How results are reported

Every test is recorded as one of these statuses (CLAUDE rule 10). Never claim more than the status shows.

| Status | Meaning |
|---|---|
| **Compiled** | Builds with warnings on (`-Wall -Wextra`), zero warnings. |
| **Unit tested** | Passes in the PlatformIO `native` environment (Unity), with fake inputs. |
| **Verified on hardware** | Passes on the board, using the method and pass criterion below. |
| **Not tested** | Not run. Each milestone report lists these, with the reason (CLAUDE rule 9). |

A test passes only when every pass criterion is met. A failed test is recorded with the observed value.

Test IDs: `N` = native unit test, `B` = bench test on the board, `A` = requirement acceptance test.

### Equipment (user has all of this)

- Digital multimeter: DCV at 0.001 V resolution, DCA on the 20 A range.
- Reference thermometer (for DS18B20 cross-checks).
- Bench PSU (for the low-voltage and dip tests). The user's 12 V boat supply is not used for these tests.
- 12 V bulb (about 21 W, about 1.75 A) for the third ACS712 point (optional, see B1-15).
- Ice water, and a container of warm water (for threshold tests).
- USB serial monitor (baud rate as set in `platformio.ini`).

### Test build (design 8.6)

Tests that need widened limits or the LVC simulation use the `TEST_BUILD` image. A test-build image must never be used in the field and is refused by OTA (Phase 5). Each bench report states which build was used. Release-build tests use the release limits unchanged.

---

## 1. Phase 1: control, safety, settings and serial

### 1.1 Native unit tests (pure logic: Control, Faults, AlarmLed, Settings, Scheduler)

| ID | Module | Test | Pass criterion |
|---|---|---|---|
| N1-01 | Control 4.4 | AUTO, OFF, temperature 5.0 °C | turns ON. At 4.99 °C it stays OFF. |
| N1-02 | Control 4.4 | AUTO, ON, temperature 3.0 °C | turns OFF. At 3.01 °C it stays ON. |
| N1-03 | Control 4.4 | Temperature between 3.0 and 5.0 °C (both 4.0 °C cases) | previous state held, in both directions. |
| N1-04 | Control 4.4 | Boot at 4.0 °C in AUTO. Boot at 5.0 °C in AUTO. | OFF at 4.0 °C. ON at 5.0 °C (boot starts OFF, then follows the threshold). |
| N1-05 | Control 4.2 | Table test: each precedence row true alone, then with all lower rows also true | the highest row that is true decides the cooler and the alarm. |
| N1-06 | Control 4.2 | Sensor fault, MANUAL ON | OFF. |
| N1-07 | Control 4.2 | LVC active, MANUAL ON | OFF. |
| N1-08 | Control 4.2 | Temperature below low hard limit, MANUAL ON | OFF, low-temperature alarm. |
| N1-09 | Control 4.2 | MANUAL with rows 1–5 clear | state equals `manualOn` (ON or OFF). |
| N1-10 | Control 4.3 | 11.4 V held 9.9 s, then 11.4 V held 10.0 s | no trip at 9.9 s. Trip at 10.0 s. |
| N1-11 | Control 4.3 | Restore: 12.5 V held 9.9 s, then 10.0 s. Between 11.5 and 12.5 V, lockout active. | no restore at 9.9 s. Restore at 10.0 s. Lockout holds between the two values. |
| N1-12 | Control 4.3 | 11.5 V exactly | not below the cut-off (no trip). |
| N1-13 | Faults 5 | 9 consecutive bad reads, then 10 | no fault at 9. Sensor fault at 10. One valid read clears the count and the fault. |
| N1-14 | Faults 5 | Bad read classes: CRC error, −127, 85, −56, 126 | each counted as bad. |
| N1-15 | Faults 5 | 12 V reading 5.9, 6.0, 16.0, 16.1 V | 5.9 and 16.1 invalid. 6.0 and 16.0 valid. |
| N1-16 | Control 4.5 | Above high limit for 29 min, then 30 min. Then drop to the limit. Then rise again. | no alarm at 29 min. Alarm at 30 min. Clears at or below the limit. Timer restarts on the next rise. |
| N1-17 | Control 4.5 | Failure to cool: no 0.5 °C fall for 60 min. Separate case: fall of 0.5 °C at 59 min. Separate case: cooler OFF. | alarm at 60 min. The 59-min fall restarts the reference and timer. Cooler OFF clears the alarm. |
| N1-18 | Faults 5 | Clock before 2024-01-01 | clock fault. A valid time clears it. |
| N1-19 | AlarmLed 7 | No alarms. One alarm (code 3). Two alarms (codes 2 and 5). | No alarms: LED off. Code 3 gives 3 blinks at 250 ms on/off, then 2 s pause. Two alarms: 2 blinks, pause, then 5 blinks, in one cycle, priority order. |
| N1-20 | Faults / AlarmLed | Alarm list output and LED code list, same inputs | the two lists are identical (same source). |
| N1-21 | Settings 8.1 | Each rule in 8.1: minSet ≥ lowHard + 1.0, maxSet ≤ highHard − 1.0, maxSet ≥ minSet + 1.0, lvcRestore ≥ lvcCut + 0.5, offset within ±3.0 in 0.1 steps. Invalid value on load. | Every violation rejected on save. On load: default value used and boot warning set. |
| N1-22 | Calibration 8.5 | Two-point gain and offset; `corrected = gain × nominal + offset`; defaults (gain 1.0, offset 0) | correct gain and offset to 0.001. Defaults leave values unchanged. |
| N1-23 | Calibration 8.5 | Current `(mV − zero) / 185` with zero 2525 mV | 0 A at zero. Sign correct at both sides. |
| N1-24 | Faults 5 | Current out-of-range limit | **pending decision Q-T1** (see section 8). |
| N1-25 | Scheduler 3 | Task periods, and millis wrap at 2^32 | each task runs at its period and not more often. Elapsed-time comparison stays correct across the wrap. |

### 1.2 Compile checks

| ID | Test | Pass criterion |
|---|---|---|
| B1-C1 | Release build compiles (`-Wall -Wextra`) | zero warnings. Status: Compiled. |
| B1-C2 | Test build compiles | zero warnings. Version string contains `TEST`. Status: Compiled. |

### 1.3 Bench tests

Use the release build unless the method says TEST build.

| ID | Test | Method | Pass criterion |
|---|---|---|---|
| B1-01 | Gate at power-up, no firmware | Power the board with no firmware drive. Measure gate-to-source with the multimeter in the first 1 s. | ≤ 0.1 V. Closes risk 4 in design section 15. |
| B1-02 | Serial status and heartbeat | Watch the serial status line for 1 min. Watch the built-in LED. | Status line every 5 s with temperature, 12 V, current and output state. LED toggles every 500 ms. |
| B1-03 | Hysteresis cycle | TEST build with setpoints max 24.0 °C and min 22.0 °C at about 25 °C ambient. Log transitions. Check the sensor against the reference thermometer. | Output ON when reading ≥ 24.0 °C and OFF when ≤ 22.0 °C. Each transition within 1 s of the threshold. Sensor within 0.5 °C of the reference. Blue LED follows the output. |
| B1-04 | Sensor fault | Release build with defaults. Unplug the DS18B20. Reconnect after 60 s. | Output OFF within 25 s, red LED shows code 1. Alarm clears within 25 s of reconnect. |
| B1-05 | Low-voltage lockout (real) | Set the bench PSU to 11.0 V. Put MANUAL ON, then back to AUTO at 5 °C. Raise the PSU to 12.6 V after 30 s. | Output OFF after 10 s at 11.0 V, code 2. Output stays OFF while MANUAL ON is set. Restores after 10 s at 12.6 V. |
| B1-06 | Low-voltage lockout (simulated) | TEST build, `lvc-sim 11.0`, then `lvc-sim 12.6`. | Same results as B1-05. Status shows `SIM`. |
| B1-07 | Inrush dip does not trip | Cycle the cooler ON and OFF 20 times with 12 V supply normal. Watch the lockout flag. | No lockout in 20 starts. Dip of 11.25–11.37 V does not trip. |
| B1-08 | Low hard limit | Release build. Sensor in ice water (about 0 °C), MANUAL ON. | Output OFF, code 3, within 10 s. Stays OFF while the sensor is below 1.0 °C. Clears above 1.0 °C. |
| B1-09 | High temperature alarm | TEST build with highHard 22.0 °C. Sensor at about 25 °C, MANUAL OFF. Hold for 30 min. | Code 4 at 30 min ±1 min. Output state unchanged (OFF). |
| B1-10 | Failure to cool | **Method to agree with the user.** Needs a load the TEC cannot cool within 60 min. Unit test N1-17 is the primary test for this phase. | Alarm at 60 min without a 0.5 °C fall. Status: Not tested on hardware until a method is agreed. |
| B1-11 | 12 V sensor fault | Release build. Connect the 12 V sense pin (GPIO2) to GND with a wire for 30 s, then remove. | Output OFF, code 7. Clears when the wire is removed. |
| B1-12 | Clock fault | Disconnect the DS3231 SDA wire for 30 s, then reconnect. | Code 6 within 2 s. Clears after reconnect. No watchdog reset. |
| B1-13 | Settings persist | Set min, max, LVC cut and restore, mode MANUAL, manual ON, time zone and offset by serial. Save. Remove 12 V and 5 V. Restore power. Read values with `get`. Repeat 5 times. | Every value identical after every cycle. Mode and manual state resume (A2). |
| B1-14 | Factory reset | Serial `factory-reset`. Test three inputs: `no`, Enter, then `RESET`. | `no` and Enter cancel with no change. `RESET` restores defaults (A17), keeps calibration and clock time, and reboots. |
| B1-15 | Calibration | Serial `cal`. 12 V: PSU at 11.0, 12.0 and 13.0 V against the meter. Current: 0 A, then the 12 V bulb (about 1.75 A) on the 20 A meter range. | 12 V corrected reading within ±0.05 V of the meter at all three points. Current within ±0.1 A of the meter at 0 A and at the bulb. (The bulb point is for calibration; see risk 9.) |
| B1-16 | Temperature offset | Set offset +1.0 °C by serial, compare with the reference thermometer, then reset to 0.0. | Displayed temperature changes by 1.0 °C ±0.1 °C. |
| B1-17 | Watchdog reset | TEST build, `wdt-hang` (**proposed command, decision Q-T3**). | Reset within 10 s. Reset reason printed at boot. Gate reads low during and after the reset. Cooler resumes only per precedence. |
| B1-18 | Supply dip (brownout characterisation) | Cooler ON. Dip the PSU feeding the buck from 12 V to 8 V for 100 ms, then 1 s, then 3 s. | Any reset: output OFF during it, reset reason printed, no boot loop. Record the dip depth and duration at which a reset first happens. |
| B1-19 | Power loss while ON | Cooler ON. Remove 12 V. Restore after 10 s. | Output OFF while unpowered. After restore, output follows precedence (AUTO starts OFF unless ≥ max). |
| B1-20 | Soak, watchdog stability | 1 h with the cooler cycling and sensors connected. | No unexpected reset. |

### 1.4 Phase 1 limits to report

- PSRAM is not enabled, so PSRAM is not tested.
- The brownout threshold value is not checked from the TRM. B1-18 measures the behaviour only.
- Invalid stored settings on boot (N1-21) are unit tested only. Not tested on hardware.
- Failure to cool (B1-10) is unit tested only until a method is agreed.

---

## 2. Phase 2: access point, captive portal, main page

### 2.1 Native unit tests

| ID | Test | Pass criterion |
|---|---|---|
| N2-01 | PIN check (correct, wrong, empty) | only the correct PIN gives a session. |
| N2-02 | Status JSON (fixed buffer) | fields as design 11.3. Alarm list in LED priority order. Empty list gives the single line "No Alarm". Output fits the buffer. |
| N2-03 | Settings POST | same rules as N1-21. A rejected save changes nothing. |
| N2-04 | AP timing | 30 s with no client closes the AP. 5 min of inactivity closes it after a client connects. |

### 2.2 Bench tests

| ID | Test | Method | Pass criterion |
|---|---|---|---|
| B2-01 | AP opens | Press the AP button. | Yellow LED on. AP visible on the phone. |
| B2-02 | AP 30 s timeout | Press the button, connect nothing. | AP closes at 30 s ±2 s. Yellow LED off. |
| B2-03 | Login | Connect, get the captive redirect, enter a wrong PIN, then the correct one. | Wrong PIN refused. Correct PIN opens the main page. |
| B2-04 | Inactivity and session | Leave the page idle for 5 min. | AP closes after 5 min of inactivity. |
| B2-05 | Live values | Watch the main page for 1 min. | Values update every 2 s and match the serial status. |
| B2-06 | Alarm list | Main page with no alarm, then unplug the DS18B20. | "No Alarm" when clear. Lists "1 · Temperature sensor fault" within 2 s, and the red LED shows code 1. Clears when reconnected. |
| B2-07 | Settings persist | Change min and max on the temperature page. Power cycle. | New values after reboot. |
| B2-08 | Clock page | Set time zone, date and time. Power cycle. Compare with the DS3231. | Time matches the DS3231 after reboot. Visual check against the matrix clock page (user). |
| B2-09 | Factory reset page | Trigger reset, then cancel, then accept. | Cancel changes nothing. Accept restores defaults (A17). |
| B2-10 | Exit and reboot | Trigger exit and reboot, then cancel, then accept. | Cancel changes nothing. Accept reboots. |
| B2-11 | Heap | Read the free heap before, after 100 page loads, and after the AP closes. | Free heap returns to within 2 KB of the baseline. |

**Layout gate:** the main page layout (design 11.2) must be approved before B2-05 and B2-06 are run.

---

## 3. Phase 3: energy

### 3.1 Native unit tests

| ID | Test | Pass criterion |
|---|---|---|
| N3-01 | Integration: 12 V × 4 A for 3600 one-second steps | 48 Wh ±0.001 Wh. |
| N3-02 | Day boundary at local midnight (tzIndex Eastern and one other zone) | totals move to "yesterday" at 00:00:00 local. |
| N3-03 | DST change day (23 h and 25 h days) | "today" follows the local calendar day length. |
| N3-04 | Reset today, reset yesterday, reset continuous | each clears its actual and theoretical totals only. |
| N3-05 | Theoretical energy (A19): cooler ON 25% of the time at 48 W | theoretical = mean ON power × elapsed time, from the same samples. |
| N3-06 | Flush every 10 min | an NVS write per 10 min, never on the 1 s path. |
| N3-07 | Power cut between flushes | totals restored to the last flush value. Loss ≤ 10 min of energy. |

### 3.2 Bench tests

| ID | Test | Method | Pass criterion |
|---|---|---|---|
| B3-01 | Energy against the meter | Fixed 12 V bulb load, 2 h. Compare the firmware continuous total against V × I from the meter readings over the same 2 h. | Within ±3% of the meter. |
| B3-02 | Energy reset | Reset each total with confirmation. | Each clears only its own totals. |
| B3-03 | Power cut | Power cut 30 min into a run, then restore. | Totals restored to at least the last flush. Loss ≤ 10 min. |

---

## 4. Phase 4: minute log, graphs, summary, CSV

### 4.1 Native unit tests (LogStore and Energy)

| ID | Test | Pass criterion |
|---|---|---|
| N4-01 | Record encode/decode round trip, 1 and 10 samples | identical values after decode. |
| N4-02 | Batch size | 120 bytes for 10 samples (design 9.3). |
| N4-03 | CRC16 | detects a single-bit change in any byte of a batch. |
| N4-04 | Bad last batch on boot | ignored. File cut back to the last good batch. |
| N4-05 | Minute accumulator, design 9.1 examples | ON 00:00:10–00:00:50 gives on-seconds 40 and bit 0 = 0 in the 00:00 record. ON 00:00:10–00:01:50 gives on-seconds 50 and bit 0 = 1 in the 00:00 record, and on-seconds 50 and bit 0 = 0 in the 00:01 record. |
| N4-06 | Cycle counting (design 9.5) | an OFF → ON change between minute closes is one cycle. An ON period that starts and ends inside one minute is not counted, but its seconds appear in on-seconds. A period spanning a minute close is counted. |
| N4-07 | Summary on-time | sum of on-seconds ÷ (minutes × 60). |
| N4-08 | Summary min and max | equal to the window min and max. |
| N4-09 | Decimation | 5-minute averages from minute records. |
| N4-10 | Retention rotation | file switches at 1440 records. The other file is erased. Window is 24–48 h. |
| N4-11 | Partial batch flush | the pending batch is written before a CSV or graph request (D-38). |
| N4-12 | CSV streaming | buffer size constant as the file grows. The whole file is never loaded. |

### 4.2 Bench tests

| ID | Test | Method | Pass criterion |
|---|---|---|---|
| B4-01 | 24 h soak (requirements section 15, Phase 4) | Run 24 h with the cooler cycling. | 1440 minute records. Every batch CRC valid on download. No reset. |
| B4-02 | Power cut mid-batch | Cut power at three random times during a batch. | Earlier batches present. The cut batch dropped. Loss ≤ 10 min. |
| B4-03 | Graph against CSV | Spot-check 10 points on the graph against the CSV. | Each point matches its 5-minute average. |
| B4-04 | Retention over 48 h | Run 50 h (in addition to B4-01 if time allows). | File window is between 24 and 48 h. |
| B4-05 | Flash wear (risk 13) | Desk check of write count (144 per day) against the flash endurance figure. | **Not tested on the board.** Desk check only. |

**Graph layout gate:** the Phase 4 graph page design (design 11.2) must be approved before B4-03.

---

## 5. Phase 5: OTA update over the AP (design 16)

| ID | Test | Pass criterion |
|---|---|---|
| N5-01 | Image header check | a wrong device image is refused (native). |
| N5-02 | TEST version refused | an image whose version contains `TEST` is refused (design 8.6, 16). |
| B5-01 | Good image | updates. Settings, energy totals and the log are kept. |
| B5-02 | Wrong image | refused. Old firmware still runs. |
| B5-03 | Truncated image (cut at about 50%) | refused. Old firmware still runs. |
| B5-04 | Power cut during upload | old firmware boots. |
| B5-05 | Failed health check | rolls back on reset. |

---

## 6. Requirement acceptance tests (requirements-input section 15)

| ID | Requirement | Method | Pass criterion |
|---|---|---|---|
| A-1 | Holds 4.0 °C ± 1.0 °C for 24 h at 25 °C ambient with 10 door openings | Cooler in its enclosure, 24 h, 10 door openings. Reference thermometer logged alongside the DS18B20. Run after Phase 2. | **Pass criterion pending decision Q-T2** (section 8). |
| A-2 | Reliable real-time temperature display and setting of adjustable variables | Main page values against the reference thermometer and the meter over 1 h. | Temperature within ±0.5 °C of the reference. 12 V within ±0.05 V of the meter. Settings accepted and persisted (B2-07). |
| A-3 | Reliable monitoring of data logging with graphics | B4-01 to B4-04. | As in section 4.2. |
| A-4 | Reliable Captive Portal access | Ten connect, login and disconnect cycles from one phone. | All ten succeed. |

---

## 7. Milestone sign-off

For each phase (CLAUDE rule 9), the report lists:
1. What was built.
2. What was tested, with status (Compiled, Unit tested, Verified on hardware).
3. What was **not** tested, with the reason (section 0 table).
4. Known limitations.

Before any field installation: release build (no `TEST_BUILD`), OTA image check (N5-02) passing, and the Phase 1 to Phase 4 bench tests passing.

---

## 8. Decisions needed before Phase 1 firmware

| Q | Topic | Question | Default |
|---|---|---|---|
| Q-T1 | Current out-of-range limit | Two conflicting values are recorded. Design section 5 says current outside **−1 to 7 A** is logged as invalid. Decision D-45 says the out-of-range limit is **5.0 A**. Which applies? | 5.0 A (D-45, the recorded decision). Section 5 would be corrected to match. |
| Q-T2 | Pass criterion for A-1 | Strict: every reading between 3.0 and 5.0 °C for 24 h. Or: readings between 3.0 and 5.0 °C, except door-opening excursions that return to 5.0 °C within a set time. If excursions are allowed, what is the return time? | Allow door-opening excursions that return within 30 min. |
| Q-T3 | Watchdog test command | Add a TEST-build-only serial command `wdt-hang` (stops feeding the watchdog) to test B1-17. This adds one command to design 8.6. | Yes, TEST build only. |
| Q-T4 | Sensor fault timing | Design 4.2 says "10 consecutive bad reads". Design 5 also says "no read for 10 s". With a 2 s read rate, 10 consecutive reads take about 20 s. Use 10 consecutive bad reads (about 20 s), and treat a read with no response as a bad read? | Yes, 10 consecutive bad reads. Tests B1-04 use a 25 s window. |
