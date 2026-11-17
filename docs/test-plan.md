# Cooler Thermostat Test Plan

Status: **revision 2 (2026-10-22) after the user's Phase 1 review. Battery is now 12 V, 65 Ah conventional deep-cycle lead-acid. Reference thermometer is MEATER Pro/2. Native method rewritten. Awaiting user sign-off on the revisions. Decisions Q-T1 to Q-T6 (D-47 to D-52) stand, except where marked as revised.**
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
- Reference thermometer: MEATER Pro/2 wireless cooking probe. The user states it is certified to ±0.1 °C. The spec sheet range is not verified (see the check below). Used for DS18B20 cross-checks, offset tests (B1-16) and A-1.
- Reference check before any temperature test: stirred ice-water slurry. Both the MEATER and the DS18B20 should read 0.0 °C within ±0.1 °C. If the MEATER does not read 0.0 °C within ±0.1 °C, do not use it as the reference for this plan. Confirm the probe's stated accuracy range against its documentation; a cooking probe is often rated for cooking temperatures, not 0–5 °C.
- Reference placement: put the MEATER and the DS18B20 in the same water bath or the same spot, and allow 2 min to settle before comparing.
- Bench supplies (see the supply mapping below), plus a 65 Ah lead-acid battery for the inrush test B1-07 (Q-T5, revised by Q-T7).
- 12 V lamps, 1–2 A each, for the ACS712 second point (see B1-15). The user is sourcing them (2026-10-22).
- Ice water, and a container of warm water (for threshold tests).
- USB serial monitor (baud rate as set in `platformio.ini`).

### Supply mapping (revised 2026-10-22)

| Supply | Limit | Used for | Not used for |
|---|---|---|---|
| Variable 1 A bench PSU | 1 A, adjustable | ESP32, buck and 12 V sense tests with the cooler and lamp disconnected: B1-04, B1-05, B1-06, B1-08, B1-11, B1-15 (11.0 V point) | Any load on the MOSFET (cooler 3.85 A, lamp 1–2 A) |
| High-power variable bench PSU | Not available (user, 2026-10-22). | None | — |
| 12 V lead-acid battery, conventional deep-cycle, 65 Ah at 20 h, 120 min reserve capacity, 675 CCA at 0 °C (user, 2026-10-22) | Battery, not a regulated supply. Lowest reading drifts with state of charge. | Inrush dip source for B1-07 (Q-T5, revised by Q-T7). Cooler load only, with a fuse in each battery lead. | Any test that needs a set voltage |
| Fixed 12.8 V, 3 A | 3 A | Lamp load for the ACS712 second point (B1-15), brownout test (B1-18), persistence test (B1-13) | Cooler (3.85 A is above the 3 A limit) |
| Fixed 13.8 V, 10 A | 10 A | Cooler load tests: B1-03, B1-19, B1-20 | Dip or variable-voltage tests (fixed output) |
| Adjustable 5 V buck (LM2596) | Adjustable output | Lowers the 5 V rail for the brownout test (B1-18) | Not a 12 V source |

Fixed supplies cannot make a voltage dip, so the 12 V dip test (old B1-18) is replaced by a 5 V rail test. The battery is the only source that dips under the cooler's inrush, so B1-07 uses it (Q-T5). A 65 Ah battery has lower internal resistance than the 24 Ah one, so its dip is expected to be smaller. The result stays qualitative (Q-T7). Variable-voltage tests under the cooler load are not possible, because there is no high-power variable PSU (Q-T6).

**Default supply rule (added 2026-10-22):** any bench test that does not name a supply uses the 1 A variable PSU with the cooler and lamp disconnected. A test that needs the MOSFET loaded must name a supply from the table above.

### Test build (design 8.6)

Tests that need widened limits or the LVC simulation use the `TEST_BUILD` image. A test-build image must never be used in the field and is refused by OTA (Phase 5). Each bench report states which build was used. Release-build tests use the release limits unchanged.

---

## 1. Phase 1: control, safety, settings and serial

### 1.0 Native test method and test code

Native tests run on the PC under PlatformIO's `native` environment with Unity. They compile only the pure modules. No test touches Arduino, GPIO, I2C or the real clock. Each test passes its inputs and the current time as arguments, then checks the outputs with `TEST_ASSERT_*`.

**Where the test code goes (revised 2026-10-22 to match the Phase 1 build; decisions D-53, D-54):**

| Location | Contents | Nature of the code |
|---|---|---|
| `lib/Control/`, `lib/Faults/`, `lib/AlarmLed/`, `lib/Settings/`, `lib/Calibration/`, `lib/Scheduler/` | Pure logic (Phase 1). Built: committed. | Code under test. No Arduino calls, no globals. |
| `lib/Energy/`, `lib/LogStore/` | Pure logic (Phases 3–4). Not built yet. | Code under test. LogStore reads and writes through an abstract file interface. |
| `lib/Globals/` (`config.h`) | Constants only | Read by the code under test. No logic. |
| `test/test_alarm_led/`, `test_calibration/`, `test_control/`, `test_faults/`, `test_scheduler/`, `test_settings/` | One `.cpp` per module. Each has `setUp`/`tearDown` (empty where unused), a `main()` that calls `UNITY_BEGIN`, `RUN_TEST` and `UNITY_END`, and the test functions. | Unity test functions. This is the test code. Each file has its own `main()` (D-53). |
| Fakes (inside each test file) | Fake inputs as local structs or arrays (scripted temperatures, volts, read results), and an in-RAM settings store | Test doubles. No shared `lib/Interfaces` or `lib/TestFakes` (D-54). |
| `src/hw/` | DS18B20, DS3231, ADC, GPIO, LED, NVS, serial CLI | Hardware adapters. Not compiled in `native`. Tested only on the bench (section 1.3). |
| `platformio.ini`, `[env:native]` | Host build of the pure modules | Build config. Run with `pio test -e native`. |

**Host compiler (verified 2026-10-22):** the `native` environment uses WinLibs MinGW-w64 GCC 16.2. Its `bin` folder must be on PATH in each new shell. Without it, every suite fails with `'gcc' is not recognized`. This is an environment problem, not a code problem. Phase 1 result: 52/52 tests pass with `-Wall -Wextra -Werror`.

**Test method by group.** Each test in section 1.1 uses the method for its group:

| Group | Tests | Method | Check |
|---|---|---|---|
| Hysteresis | N1-01 to N1-04 | Feed temperatures one step at a time (1 s apart) with the previous output state. N1-04 is a boot call with no previous state (output starts OFF). | Output state after each step |
| Precedence | N1-05 to N1-09 | Table-driven. Each row sets one condition true and the others false. Then repeat with all lower rows also true. | Output and the alarm chosen by the table |
| Low-voltage lockout | N1-10 to N1-12 | Feed 11.4 V once per second. Record the second when the trip flag rises. Repeat for the restore at 12.5 V. Test 11.5 V exactly, expecting no trip. | Trip at 10 s, not 9 s |
| Sensor and 12 V validity | N1-13 to N1-15 | Feed a sequence of reads (value or CRC error) into the fault counter. Test each bad class. For 12 V, feed the boundary values. | Fault flag and count after each read |
| High-temperature and failure-to-cool timers | N1-16, N1-17 | Step time in 1 s increments with a scripted temperature trace. N1-16: 6.1 °C for 1799 s, then for 1800 s. N1-17: cooler ON, no 0.5 °C fall for 3600 s. Separate traces: a 0.5 °C fall at 3540 s, and cooler OFF. | Alarm at the right second |
| Clock | N1-18 | Feed a clock year of 2023, then 2024. | Clock fault flag |
| AlarmLed | N1-19, N1-20 | Call the pattern function with a fixed alarm mask. Sample the LED state every 50 ms over 5 s and compare with the expected timeline. For N1-20, build the list and the code from the same mask. | LED on/off timeline. List equals code list. |
| Settings | N1-21 | Call the validation function with each rule violated in turn. For load-on-boot, put invalid bytes in `MemFileStore`. | Rejected value, default used, warning set |
| Calibration and current | N1-22 to N1-24 | Known inputs with known outputs, using the design values. | Result within 0.001 |
| Scheduler | N1-25 | Start the fake millis at 0xFFFFFFF0 and step 1 ms at a time. Count task runs over 60 s. | Runs at each period, none extra, no error at the wrap |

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
| N1-21 | Settings 8.1 | Each rule in 8.1: minSet ≥ lowHard + 1.0, maxSet ≤ highHard − 1.0, maxSet ≥ minSet + 1.0, lvcRestore ≥ lvcCut + 0.5, offset within ±3.0. Invalid value on load. | Every violation rejected on save. On load: default value used and boot warning set. |
| N1-22 | Calibration 8.5 | Two-point gain and offset; `corrected = gain × nominal + offset`; defaults (gain 1.0, offset 0) | correct gain and offset to 0.001. Defaults leave values unchanged. |
| N1-23 | Calibration 8.5 | Current `(mV − zero) / 185` with zero 2525 mV | 0 A at zero. Sign correct at both sides. |
| N1-24 | Faults 5 | Current out-of-range limit: −5.0 to 5.0 A is valid, outside is logged invalid | Decision D-47. Test: 5.0 A valid, 5.1 A and −5.1 A invalid. |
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
| B1-01 | Gate at power-up, no firmware | Power the board with no firmware drive. Measure gate-to-source with the multimeter in the first 1 s. | ≤ 0.1 V. Closes risk 4 in design section 15. Status: **Verified on hardware (2026-10-22), by scope.** Method A (agreed): scope on the gate, rising-edge trigger at 50 mV, single-shot, 12 V power cycled with the load disconnected. The trigger was checked with a positive test before the run. No trigger, so the gate stayed below 50 mV through the power-up window. The firmware was loaded, so the test covers the power-up window before firmware sets the pin, not a blank build. |
| B1-02 | Serial status and heartbeat | Watch the serial status line for 1 min. Watch the built-in LED. | Status line every 5 s with temperature, 12 V, current and output state. LED toggles every 500 ms. Status: **Status line verified on hardware** (every 5 s, 2026-10-22, with the fields listed). LED period: code sets 500 ms per toggle. Stopwatch check (2026-10-22, two runs): 10 full blinks in 10.01 s each time, which is about 1.0 s per cycle, so the 500 ms toggle is confirmed. Status: **Verified on hardware.** |
| B1-03 | Hysteresis cycle | TEST build, fixed 13.8 V 10 A supply with the cooler connected. Setpoints max 24.0 °C and min 22.0 °C at about 25 °C ambient. Log transitions. Check the sensor against the reference thermometer. | Output ON when reading ≥ 24.0 °C and OFF when ≤ 22.0 °C. Each transition within 1 s of the threshold. Sensor within 0.5 °C of the reference. Blue LED follows the output. Open: the board reads about 0.5 °C below the MEATER reference at tempOffset 0.0 (approximate, see B1-08). Resolve before this test. |
| B1-04 | Sensor fault | Release build with defaults. Unplug the DS18B20. Reconnect after 60 s. | Output OFF within 25 s, red LED shows code 1. Alarm clears within 25 s of reconnect. Status: **Verified on hardware (2026-10-23).** Release build, defaults, AUTO, COOL ON at 26.56 °C. Disconnect at 10:31:23 (logger output). The last ON status line was 10:31:38 and the first `SENSOR-FAULT`, `COOL=OFF`, `ALARMS=SENSOR` line was 10:31:43, so output OFF came 15–20 s after the unplug (within 25 s). Reconnect at 10:32:58. The line at 10:32:58 still showed the fault and the line at 10:33:03 showed `ALARMS=none`, `COOL=ON`, new reading 26.44 °C, so the clear came 0–5 s after reconnect (within 25 s). During the fault, `T` held the last good value (26.56 °C). Red LED showed one flash for code 1 and stopped flashing after the reconnect. All times are from the board clock in the logger output. |
| B1-05 | Low-voltage lockout (real) | Supply: variable 1 A PSU with the cooler and lamp disconnected. Set 12.6 V and MANUAL ON. Set 11.0 V and time the trip. Then set 12.6 V and time the restore. | Output OFF 10 s (±1 s) after 12 V falls below 11.50 V (lvcCut), code 2 shown. Output stays OFF while MANUAL ON is set (lockout has precedence). Restores 10 s (±1 s) after 12 V rises to 12.50 V (lvcRestore), and then returns to ON (MANUAL ON). Timing measured on the board clock with 5 s logger resolution, so the result is ±5 s. | Status: **Trip and restore verified on hardware (2026-10-23) to logger resolution (±5 s).** Trip, MANUAL ON, cooler and lamp disconnected, PSU taken down to 11.0 V. Board clock: 12V first below 11.50 V at CLK 10:59:39 (12.53 V at 10:59:34), COOL=OFF and `ALARMS=LVC` first at CLK 10:59:49. About 10 s from the cut-off, within the ±5 s logger resolution. A stopwatch from the moment 11.0 V was set read 5.01 s, which started after the reading had already been below 11.50 V. Pass wording now matches the design (from the 11.50 V cut-off, as the user chose on 2026-10-23). The 11.0 V wording was dropped. The 10 s trip result is recorded above. Output stayed OFF in MANUAL ON, as specified. Restore: 12 V first at or above 12.50 V at CLK 11:11:29 (11.92 V at 11:11:24), COOL=ON and `ALARMS=none` first at CLK 11:11:39. About 10 s, within the ±5 s logger resolution. The ±1 s limit cannot be resolved with 5 s status lines. |
| B1-06 | Low-voltage lockout (simulated) | TEST build, `lvc-sim 11.0`, then `lvc-sim 12.6`. | Same results as B1-05. Status shows `SIM`. | Status: **Verified on hardware (2026-10-23), TEST build, to logger resolution (±5 s).** MANUAL ON, cooler and lamp disconnected. `lvc-sim 11.0`: first `SIM` line at 11:21:05 showed 11.00 V, COOL=OFF with `ALARMS=LVC` at 11:21:15, about 10 s. Output stayed OFF in MANUAL ON. `lvc-sim 12.6`: first `SIM` line at 11:22:20 showed 12.60 V (`ALARMS=LVC`), COOL=ON with `ALARMS=none` at 11:22:30, 10 s (between 10 and 15 s, given the 5 s resolution). Status line showed `SIM` throughout. Test build only; the release build must be reflashed before field use. |
| B1-07 | Inrush dip does not trip | **Dropped 2026-10-26 (user, D-72).** The fuse rating is settled by D-46 (T5A, years of field use), so it is not a test question. The LVC debounce is covered by native tests and the TEST-build LVC simulation. The bench cannot reproduce the production battery's dip, and the bring-up dip source is unknown. | Not run. |
| B1-08 | Low hard limit | Release build. Sensor in ice water (about 0 °C), MANUAL ON. Output OFF, code 3, within 10 s. Stays OFF while the sensor is below 1.0 °C. Clears above 1.0 °C. Status: **Verified on hardware (2026-10-23), to logger resolution (±5 s).** Release build, MANUAL ON, cooler and lamp disconnected, probe in ice slurry. The slurry was hard to hold below 1.0 °C. Trip: the last sample at 1.00 °C (CLK 11:46:19) was still `ALARMS=none`, `COOL=ON`. The first sample below 1.0 °C was 0.94 °C at CLK 11:46:24, with `COOL=OFF` and `ALARMS=TEMP-LOW` on the same line, so the trip was within 5 s of the crossing. Output stayed OFF while the reading was 0.69–0.94 °C through 11:47:14. Clear: 1.00 °C at CLK 11:47:19 (previous sample 0.69 °C) gave `ALARMS=none`, `COOL=ON`. The code clears at ≥ 1.0 °C (`tempC < lowHardC` trips, with no hysteresis band). The spec's "above 1.0 °C" differs only at exactly 1.000 °C, which the 0.01 °C display cannot resolve. The slurry was checked with a MEATER probe (updates every second, tracks well). The board reads about 0.5 °C below the MEATER, the same gap seen before (see B1-03). The slurry was not constant and the board reads every 5 s, so the offset is approximate. The trip and clear use the board's own reading, so this does not change the B1-08 result. |
| B1-09 | High temperature alarm | TEST build with highHard 22.0 °C. Sensor at about 25 °C, MANUAL OFF. Hold for 30 min. | Code 4 at 30 min ±1 min. Output state unchanged (OFF). Status: **Verified on hardware (2026-10-23), to logger resolution (±5 s).** TEST build, highHard 22.0, maxSet 5.0, MANUAL(OFF), tempOffset 0.0 (RAM only). First sample above 22.0 °C at `[410 s]` (22.88 °C, CLK 19:50:44). Probe held in hand, warmed to about 35 °C. TEMP-HIGH first shown at `[2210 s]` (CLK 20:20:45), exactly 1800 s after the start. `COOL=OFF` on every line. Clear: ice added. `[2461 s]` still 24.50 °C with TEMP-HIGH. `[2466 s]` 21.12 °C with `ALARMS=none`, `COOL=OFF`. The alarm cleared on the first sample at or below 22.0 °C. A dip-and-recover during the 30 min hold was not tested. Release build re-flashed after the test. tempOffset 0.0 saved to NVS with highHard 6.0 and manualOn ON. `get` confirmed the saved values, and `help` showed no TEST-only commands. |
| B1-10 | Failure to cool | Agreed method: release build, MANUAL ON, blue LED on the MOSFET output as the load (no cooling path), 1 A variable supply at 12.72 V (D-65). Probe held steady in still air, then warmed by hand to stay above the reference minus 0.5 °C. Unit test N1-17 is the primary test for this phase. | Alarm at 60 min without a 0.5 °C fall. COOL stays ON. Status: **Verified on hardware (2026-10-23), to logger resolution (±5 s).** COOL turned ON between [590 s] and [595 s] (CLK 21:02:23 to 21:02:28), reference 22.25 °C. The 3600 s timer and the first FAIL-TO-COOL line at [4191 s] (CLK 22:02:25) place the switch at about 591 s, so the trip was on time. Log window [595 s] to [4191 s]: min 22.06 °C, max 27.31 °C, no line at or below 21.75 °C, so no 0.5 °C fall and no reset. COOL=ON on every line. TEMP-HIGH also showed, from the high-temp timer running since boot. LED code 5 showed about 10 s before the logged line; this is within the ±1 min tolerance. Clear: `set manualOn OFF` turned COOL OFF. FAIL-TO-COOL was present at [4342 s] (COOL=ON) and absent at [4447 s] (COOL=OFF). The logger file has no lines between those two points, so the exact clearing line was not captured. Earlier run (about 15:18 to 16:30, no logger): FAIL-TO-COOL latched before 16:30, COOL stayed ON. |
| B1-11 | 12 V sensor fault | Release build. Connect the 12 V sense pin (GPIO2) to GND with a wire for 30 s, then remove. | Output OFF, code 7. Clears when the wire is removed. Status: **Verified on hardware (2026-10-23), to logger resolution (±5 s).** Release build, MANUAL ON, cooler connected. Last good reading at CLK 12:47:01 (12.70 V, `COOL=ON`, `ALARMS=none`). First fault line at 12:47:06 (12V shown as `--`, `COOL=OFF`, `ALARMS=VOLTAGE`). The wire was held about 60 s, not the 30 s in the plan: the fault ran from 12:47:06 to the last fault line at 12:48:06. The output stayed OFF for the whole hold. Clear: first line at 12:48:11 (12.71 V, `COOL=ON`, `ALARMS=none`). Output resumed in MANUAL(ON) on the same line. The longer hold does not weaken the result. |
| B1-12 | Clock fault | Disconnect the DS3231 SDA wire for 30 s, then reconnect. | Code 6 within 2 s. Clears after reconnect. No watchdog reset. Status: **Verified on hardware (2026-10-23), to logger resolution (±5 s).** The 4-pin plug was replaced with four individual jumpers so SDA could be removed alone. The board booted with the DS3231 found, then the SDA jumper was removed for about 20 s (stopwatch, not 30 s as planned) and reinserted, with no reset. Last valid clock at CLK 18:05:29 (`ALARMS=none`). First `ALARMS=CLOCK`, `CLK=INVALID` at 18:05:34 (the 115 s line). Still in alarm at 130 s. Clear: first valid clock at 18:05:54 (135 s line, `ALARMS=none`). The 2 s criterion cannot be checked with 5 s status lines. The output stayed ON through the fault, and no watchdog reset. The current reading showed `I=--` on every line because the ACS712 cable was unplugged for the rewire, and it was loose when reconnected. After it was fixed, `I` read 0.05–0.06 A with `COOL=ON` (CLK 18:13:39–18:13:54), so the current sensor is working. |
| B1-13 | Settings persist | Set min, max, LVC cut and restore, mode MANUAL, manual ON, time zone and offset by serial. Save. Remove 12 V and 5 V. Restore power. Read values with `get`. Repeat 5 times. | Every value identical after every cycle. Mode and manual state resume (A2). Status: **Verified on hardware (2026-10-23).** manualOn persistence re-checked 2026-10-24: saved OFF, RAM set ON, power cycle returned OFF; saved ON, RAM set OFF, power cycle returned ON. Settings set and saved: minSet 3.5, maxSet 4.5, lvcCut 11.2, lvcRestore 12.4, mode MANUAL, manualOn ON, tzIndex 2, tempOffset 0.3. Five 12 V power cycles, each with `Reset reason: power-on`. After every cycle `get` matched all ten values, and the cooler resumed ON in MANUAL(ON) with `ALARMS=none`. Not tested: USB 5 V removal (USB was already cut; the data lines stayed connected). |
| B1-14 | Factory reset | Serial `factory-reset`. Test three inputs: `no`, Enter, then `RESET`. | `no` and Enter cancel with no change. `RESET` restores defaults (A17), keeps calibration and clock time, and reboots. Status: **Verified on hardware (2026-10-23).** `no` and an empty line each printed "factory reset cancelled" with no change (`get` confirmed all ten values). One earlier attempt was cancelled by a line the user did not intend to send; the retry with `RESET` succeeded. After the reboot, `Reset reason: software reset`, `get` matched all defaults, `cal show` matched the baseline (volt 1.016760 / −0.073938, amp 1.022436 / −0.152679), and CLK kept counting. |
| B1-15 | Calibration | Serial `cal`. 12 V points: 11.0 V (variable 1 A PSU, no load), 12.8 V and 13.8 V (fixed supplies), each checked on the DCV meter. Current points: 0 A (lamp disconnected), then a 12 V lamp (1–2 A) on the 12.8 V 3 A supply, through the MOSFET path, read on the 20 A meter in series. | 12 V corrected reading within ±0.05 V of the meter at all three points. Current within ±0.1 A of the meter at 0 A and at the lamp. The lamp point is a linearity check (risk 9). **Result (2026-10-24): voltage part verified on hardware.** DMM vs board at 11.01 V (board 11.00 V), 12.81 V (board 12.81 V), 13.80 V (board 13.80 V); all within ±0.05 V. Deviation: the 12.8 V and 13.8 V points were taken from the 1 A variable PSU with no load, not the fixed supplies. Current, 0 A point: **verified on hardware** (2026-10-24). Ammeter in series with the 12.8 V 3 A supply reads 0.0393 A, board `I=0.03A` (display resolution 0.01 A), MOSFET off. Stored fit from earlier session (gain 1.022436, offset −0.152679). Lamp point (27 W, 12 V, MOSFET on): **verified on hardware** (2026-10-24). Ammeter 2.164 A, board `I=2.22A`, difference 0.056 A. Load-test note: supply 12.59 V, lamp 12.39 V, board 12.42 V at 2.2 A. The 0.16 V drop is a poor contact at the test ammeter's shorting jumper; accepted as a test-setup artifact, not a board fault. |

Status (2026-10-22): **Verified on hardware for current, with a method change at zero.** The zero point could not be taken with the board off, so the 0 A reference is the board's own draw, read on the DMM (39.2 mA, lamp off). The lamp-high point was 2.163 A on the DMM. Fit: current gain 1.022436, offset −0.152679 (saved with `cal save`). Lamp-off status readings averaged about 33 mA over 8 samples (per-sample spread about ±15 mA), so the current is accepted at this accuracy below 0.2 A. The lamp-low linearity check was not run. The 12 V calibration was confirmed by `cal show` (gain 1.016760, offset −0.073938) and matches the DMM to within 0.02 V.
| B1-16 | Temperature offset | Set offset +1.0 °C by serial, compare with the reference thermometer, then reset to 0.0. | Displayed temperature changes by 1.0 °C ±0.1 °C. Status: **Verified on hardware (2026-10-23).** Reference: MEATER Pro/2 held tight against the DS18B20. At offset 0.0 the board read 26.12 °C (MEATER 26.8 °C at the first reading). At offset 1.0 it read 27.06 °C, then 27.12 °C (MEATER 26.7 °C). Settled change 1.00 °C. Offset returned to 0.0 (`get tempOffset` confirmed). Note: at offset 0.0 the board read 0.58–0.68 °C below the MEATER across readings. This is outside the B1-03 limit of 0.5 °C, to be resolved there. |
| B1-17 | Watchdog reset | TEST build, `wdt-hang` (TEST-build-only serial command, D-49). | Reset within 10 s. Reset reason printed at boot. Gate reads low during and after the reset. | Reset within 10 s. Reset reason printed at boot. Cooler output off during and after the reset (blue LED across the MOSFET drain and 12 V+ stays dark; gate probe not required). Cooler resumes only per precedence. Status: **Partly verified on hardware (2026-10-24), superseded.** The output-off check runs on the D-75 build as part of B1-21. Run: TEST build, MANUAL OFF (stored, NVS). `wdt-hang` sent at PC time 0.3 s. Last status line before the reset showed 65 s uptime. Port dropped at 10.1 s, and boot came back at 10.9 s. Reset within 10 s (about 10 s, so at the edge). Boot printed `Reset reason: task watchdog`. Not measured: output-off during and after the reset (no LED check at the time). Not tested: cooler resume with COOL ON (run was MANUAL OFF). Logged with a Python script on COM7 (the logger was not running). Run 2026-11-17 (MANUAL ON, `manualOn=ON`, TEST build `0.4.1-TEST`, serial log): `wdt-hang` sent after the 200 s status line (15:20:16 EST). Status lines at 15:20:21 and 15:20:26 showed WDT-HANG, then the port dropped. First boot status (5 s uptime) at 15:20:36, so boot began about 15:20:31. Reset within about 10 s of the command. Boot printed `Reset reason: task watchdog`. Latch SET (NVS written) with COOL=OFF and ALARMS=WDT-LATCH. COOL=OFF on every status line until the latch cleared at 60 s uptime (15:21:26). COOL=ON again at 15:21:31. Blue LED: lit before the command, dark after `wdt-hang`, dark through the reset and during the latch, lit again at the latch clear (60 s uptime). Verified on hardware (blue LED observed by the user). Cooler resume after the latch: COOL=ON per MANUAL ON. |
| B1-18 | Supply dip (brownout characterisation) | Brownout on the 5 V rail, using the adjustable buck. Supply: fixed 12.8 V, 3 A. MANUAL ON with the lamp load. Lower the buck output in 0.1 V steps from 5.0 V, holding 30 s at each step, and watch the serial status for a reset. 12 V dips are not reproduced (fixed supplies cannot dip, and the 1 A PSU has too little current for the cooler). | No boot loop at any level. At the reset level: output OFF and reset reason printed. **Result (2026-10-24): partly verified on hardware.** Brownout at 5 V bus 2.411 V and 3.3 V bus 2.369 V. Board booted again at 5 V 2.505 V and 3.3 V 2.445 V. Reset reason printed `brownout`. After the reset COOL=OFF, MODE=MANUAL(OFF): the RAM-only ON was dropped and the stored OFF loaded. ACS712 `I=--` during the sag is expected, since its output is ratiometric to its 5 V supply. `I=` was valid again after restore (0.11 A). Rails restored to 5.022 V and 3.293 V. 30 s holds kept at each step (confirmed by user). Lowest 5 V with no reset: 2.494 V (3.3 V bus 2.435 V). Status: **verified on hardware (2026-10-24).** |
| B1-19 | Power loss while ON | Supply: fixed 13.8 V, 10 A, cooler connected. Cooler ON. Switch the supply off for 10 s, then on. | Output OFF while unpowered. After restore, output follows precedence (AUTO starts OFF unless ≥ max). Status: **Behaviour verified on hardware (2026-10-24), with setup and timing deviations.** Setup: 1 A bench PSU at about 12.65 V, with the blue LED on the MOSFET output as the load (I ≈ 0.07 A), not the 13.8 V 10 A supply with the cooler. Cut 1: last line COOL=ON at CLK 10:27:04 (MANUAL ON in RAM, NVS OFF). Restart banner, then first line at CLK 10:27:12, so boot was about 10:27:07 and the outage was about 3 s by the board clock. Output OFF after restore (MANUAL OFF from NVS). Cut 2: last line COOL=OFF at CLK 10:29:07, restart at about 10:29:13, outage up to 6 s. Output ON after restore (NVS ON). The result is accepted by the user (2026-10-24) with these deviations. Neither outage reached the 10 s in the plan. The result shows the restore follows NVS, but it does not test a cooler load or a 10 s outage. |
| B1-20 | Soak, watchdog stability | Release build, fixed 13.8 V, 10 A, cooler connected, AUTO with sensors connected, 1 h. Pass criteria: no unexpected reset; worst gap between `feedWatchdog()` calls is well under 10 s (the margin, RAM only, reported over serial). Slow-path stimuli during the soak: DS18B20 read, DS3231 read, NVS save, serial command flood. Status: **Not run (1 h soak deferred to Phase 4, B4-01).** The worst gap is the `GAP=` field on the status line (RAM, since boot; the first feed has no gap). Partial release check (2026-10-29, `eab4eed`, MANUAL OFF, cooler not connected, 15 min, 256 status lines): no reset, COOL=OFF, ALARMS=none throughout. GAP=27 ms at idle; a burst of about 80 serial commands raised it to 737 ms; final value 737 ms. The burst is the measured serial-flood effect, well under 10 s. Not a stall measurement: a real stall is not recorded, since the value is RAM only and lost on reset. |
| B1-21 | Watchdog latch (D-75) | Stall: TEST build only. (a) MANUAL ON, cooler ON, `wdt-hang`. Expect one reset, the latch set, COOL=OFF, alarm code 8 shown first in the LED cycle, and after 1 min uptime `Watchdog latch cleared` with the cooler back ON. (b) Same with MANUAL OFF: the cooler stays OFF through reset and clear. (c) Boot loop: hold the AP button through reset (TEST build), release after 3 resets. Count NVS set lines (must be one) and no clear line; gate probe not required at each reset (blue LED across the MOSFET drain and 12 V+ stays dark). Record the repeat period (expected 11–13 s). | Pass: each step as listed. No boot loop after the first reset when the button is released. Status: **Verified on hardware (2026-10-29) for (a), (b), and (c) with `manualOn` OFF and ON.** Repeat runs on the log-fix build (`eab4eed`). Compiled (`5e70953`), native tests pass (65, `73fce55`). (a) MANUAL ON, one reset: `task watchdog` at 23:42, latch set, COOL=OFF with ALARMS=WDT-LATCH, `Watchdog latch cleared after 1 min uptime` at 24:41, cooler not ON during the latch. (b) MANUAL OFF, one reset: latch set at 25:11, cleared at 26:10, COOL=OFF throughout. (c) Boot loop, MANUAL OFF: RESET pressed with AP held at 38:35 (first boot after RESET was `power-on`), AP released at 39:20 by the user's clock. The firmware still saw AP held at 39:23.9, and the first boot without it was at 39:34.5. Task-watchdog resets at 38:51, 39:02, 39:13, 39:23, 39:34 (about 10.7 s apart). `AP button held at boot` on each boot up to 39:23. COOL=OFF on every status line. Latch cleared at 40:33, 60 s after the last boot. The `Watchdog latch set` line printed on every latched boot, not only on the NVS write, so it does not count writes. One write is inferred from the code (set only when the stored flag is clear) and is not measured. The user saw one code-8 flash on the red LED. Gate probe not measured. Repeat runs on `eab4eed` (`b1_21d_serial.log`, `b1_21e_serial.log`). The SET line now prints only on the NVS write. (c) repeated, MANUAL OFF: RESET with AP held at 48:35 (power-on boot 48:41), eight task-watchdog resets from 48:51 to 50:06, about 10.7 s apart. One `Watchdog latch SET (NVS written)` line, then `latch active (no NVS write)` on later boots. COOL=OFF on every status line. Last boot at 50:06 had no AP held and feeding resumed (GAP=27 ms). Latch cleared at 51:05. (c) repeated, MANUAL ON: `manualOn` ON saved, TEC disconnected (blue LED monitors the MOSFET). The power-on boot with AP held set COOL=ON, which stayed ON until the first task-watchdog reset at 56:51 (about 8 s, because the output keeps its state during a stall). Latch SET (NVS written) once at 56:51. Later boots at 57:02, 57:13 and 57:23: latch active, COOL=OFF, no ON cycling. Latch cleared at 58:22.8. COOL showed ON again at the 58:27.8 status line. Cause of the ~5 s gap is not confirmed (control runs every 1 s; likely the 5 s status print). `manualOn` restored to OFF and saved afterwards. |
| B1-22 | Post-latch smoke test (release build) | Release build, after the D-75 changes. (1) Power cycle. (2) Disconnect DS18B20. (3) Reconnect DS18B20. (4) Set `manualOn` ON, then OFF. Pass: normal boot with no latch; SENSOR fault shows as one red-LED flash (code 1) and clears on reconnect; cooler follows `manualOn` (blue LED on/off). | Status: **Passed by user observation (2026-10-29, about 16:57 to 17:00). No log file was written, so this is not a logged result.** Steps 2 to 4 as observed: one red flash for SENSOR, fault and flash cleared on reconnect at about 16:59:35, `manualOn` ON turned cooling ON (blue LED on), OFF turned it OFF (blue LED off). Step 1 (power-on at about 16:56, pasted from the serial console): `Reset reason: power-on`, `Boot checks complete; control active`, COOL=OFF, MODE=MANUAL(OFF), ALARMS=none, GAP=27 ms. No latch. |

### 1.4 Phase 1 limits to report

- PSRAM is not enabled, so PSRAM is not tested.
- The brownout threshold value is not checked from the TRM. B1-18 measures the behaviour only.
- Invalid stored settings on boot (N1-21) are unit tested only. Not tested on hardware.
- Failure to cool (B1-10) is unit tested only until a method is agreed.
- B1-07 uses a lead-acid battery (65 Ah), so the inrush dip depth varies with state of charge and internal resistance. The result is qualitative (Q-T5, Q-T7).
- Low-voltage lockout under the cooler load is not tested on the board. B1-05 and B1-06 run with no MOSFET load, and there is no high-power variable PSU to hold a voltage under load (Q-T6).
- 12 V brownout is not tested on the board. B1-18 uses the 5 V rail instead.

---

## 2. Phase 2: access point, captive portal, main page

### 2.1 Native unit tests

| ID | Test | Pass criterion |
|---|---|---|
| N2-01 | PIN check (correct, wrong, empty) | only the correct PIN gives a session. |
| N2-02 | Status JSON (fixed buffer) | fields as design 11.3. Alarm list in LED priority order. Empty list gives the single line "No Alarm". Output fits the buffer. |
| N2-03 | Settings POST | same rules as N1-21. A rejected save changes nothing. |
| N2-04 | AP timing | 3 min with no client closes the AP. 60 min of inactivity (default `apTimeoutMin`, set on the System page) closes it after a client connects. |

### 2.2 Bench tests

| ID | Test | Method | Pass criterion |
|---|---|---|---|
| B2-01 | AP opens | Press the AP button. | Yellow LED on. AP visible on the phone. Status: **PASS 2026-11-02** (user; run several times today and on earlier days). |
| B2-02 | AP wait-for-client timeout | Press the button, connect nothing. | AP closes at 3 min ±2 s. Yellow LED off. Status: **PASS 2026-11-08** at 3 min (user, stopwatch). Earlier PASS 2026-11-02 at the old 30 s value (29.45 s). |
| B2-03 | Login | Connect, get the captive redirect, enter a wrong PIN, then the correct one. | Wrong PIN refused. Correct PIN opens the main page. Status: **PASS 2026-11-02** for the wrong PIN (user: "Invalid Pin" shown). The correct-PIN step is not separately recorded; the user logs in again for each run. |
| B2-04 | Inactivity and session | Leave the page idle for the configured timeout (60 min by default; set a short value such as 1 min on the System page first, then restore 60). Polls running. | AP closes after the timeout counted from the last user request. Status: **PASS 2026-11-02 at the old 5 min default.** Test conditions: set the iPhone Auto-Lock to Never before each run (screen timeout closes the AP early). The 60 min default is for testing only, so the AP does not close during test setup. Production will use about 10 min of inactivity (set on the System page). Re-run at 60 min (and the 1 min setting) after the timeout change is flashed; apTimeoutMin confirmed 60 on the flashed image. |
| B2-05 | Live values | Watch the main page for 1 min. | Values update every 2 s and match the serial status. Status: **PASS 2026-11-02** (user: updates every 2 s, matches the CLI serial output). |
| B2-06 | Alarm list | Main page with no alarm, then unplug the DS18B20. | "No Alarm" when clear. Lists "1 · Temperature sensor fault" within 2 s, and the red LED shows code 1. Clears when reconnected. Status: **PASS 2026-11-02** (user: "No Alarm" and "sensor fault" appear and clear as expected). |
| B2-07 | Settings persist | Change min and max on the temperature page. Power cycle. | New values after reboot. Status: **PASS 2026-11-02** (user: settings kept after power cycle, after Save & Exit). |
| B2-08 | Clock page | Set time zone, date and time. Power cycle. Compare with the DS3231. | Time matches the DS3231 after reboot. Visual check against the matrix clock page (user). Status: **PASS 2026-11-02** (user confirmed the revised Clock page works as agreed). The visual comparison with the matrix clock page is not separately recorded. |
| B2-09 | Factory reset page | Trigger reset, then cancel, then accept. | Cancel changes nothing. Accept restores defaults (A17). Status: **PASS 2026-11-02** (user device test at 15:33: Cancel changed nothing; Accept restored defaults). Result as reported by the user; the serial log was not recorded for this run. |
| B2-10 | Exit and reboot | Trigger exit and reboot, then cancel, then accept. | Cancel changes nothing. Accept reboots. Status: **PASS 2026-11-05** (device). Exit path: set minSet 3.00 → 3.45, Apply (not saved), Exit, Back. Page returned to Main, AP stayed open, no `Web AP closed`, `minSet` still 3.45 (applied, not saved). Reboot path: Reboot, Back. Back to System, no reset, `minSet` 3.45. Reboot accepted: log `Reset reason: software reset`, `minSet` 3.00 after restart (unsaved change lost). |
| B2-11 | Heap | 1. Boot, wait 1 min with the AP closed, and read the free heap (baseline). 2. Open the AP, log in from the iPhone, and load the main page 100 times (for example an iOS Shortcut that repeats a GET of the main page 100 times with the session cookie, or a manual refresh loop; finish within the 5 min inactivity limit). 3. Read the free heap at the end of the loop. 4. Close the AP (Save &amp; Exit or the 30 s timeout), wait 30 s, and read the free heap again. Reading source: the firmware has no heap command or status field yet (see note below). | Criterion changed (D-89, user-accepted 2026-11-05): free heap does not keep falling across AP sessions. Measured on device (`heap` command): first AP open after boot costs about 20.8 KB one time (158928 → 138108 free, largest block 131060 → 86004), with and without page loads. Repeat sessions add little (idle cycle −148 and +8 bytes; 10 loads recovered between readings). Status: PASS (adjusted criterion). Five-cycle idle test closed (user, 2026-11-05): not run, covered by the measurements above (post-close readings flat across sessions). Limitation: the Wi-Fi/AP start cost is not recovered. |
| B2-12 | Page transitions | Main to Menu, Menu to Main, Menu to System, System to Menu, Cancel on the Exit and Reboot confirm pages. Time each on the PC clock. | Each transition near instant in both directions. Earlier link-based navigation took about 6 s. Result 2026-10-29: pass (user phone test, D-78). |
| B2-13 | Exit and reboot pages | Exit confirm and Reboot confirm: Cancel, then trigger again and accept. | Cancel returns with no delay. Accept shows the result page and the action runs. Result 2026-10-29: pass (user phone test). Save / Exit scheme not in Stage 1 (D-78). |
| B2-14 | Save and cancel exit (D-79) | On Main and on Menu: Save &amp; Exit and Cancel &amp; Exit each open the confirm page with the matching title, button and text ("Save 0 changes..." / "Discard 0 unsaved changes..."). Back on the confirm page returns to the page of origin (Main or Menu) with no delay. Save or Cancel &amp; Exit closes the AP. Plain Exit from Main and System shows "Close the web access point now?". Menu has no plain Exit. Login Cancel still closes. | Device test 2026-10-30: pass for Save &amp; Exit and Cancel &amp; Exit from both pages, and for the Back label and Menu Exit removal (user). |
| B2-15 | Settings range checks (Stage 2, risk 17) | Native test, each boundary of 8.1: `minSet`/`maxSet` bands, `lowHard`, `highHard`, `lvcCut`, `lvcRestore` (≤ 14.5 V, ≥ `lvcCut` + 0.5 V), `tempOffset` (±3.0 accepted, ±3.5 rejected; 0.15 accepted; 0.456 stored as 0.46; see D-86). Setpoints round to 0.01 °C and LVC to 0.1 V (D-86a, D-87). Also non-numeric, empty and out-of-order input. | Rejected values name the field and nothing changes. Valid boundary values accepted. **Native: PASS** (`test_settings`, 25/25; band edges for lowHard, highHard, minSet, maxSet, lvcCut, lvcRestore; empty input rejected with `kParse`). |
| B2-16 | Offset and low limit (risk 18) | Native test: corrected below and raw above `lowHard` forces OFF; corrected above and raw below forces OFF; both above does not. | Forced OFF whenever either reading is below `lowHard`. | **Native: PASS** (`test_control`, B2-16). **Device: PASS (partial)**: `lowHard`=1.00, `tempOffset`=0, MODE=MANUAL(ON), probe in ice water. COOL ON at 1.06 °C, OFF at 0.62 °C with `ALARMS=TEMP-LOW`. Split-reading cases (corrected vs raw differ) are native-only; not checked on hardware. Accepted as native-only (user, 2026-11-05). |
| B2-17 | Snapshot swap (risk 20) | Native test: a settings set rejected by validation leaves the active set unchanged; a valid set takes effect on the next pass. | No half-applied set. Status: **native PASS** (`test_b2_17_rejected_set_is_not_staged`, `test_b2_17_valid_set_takes_effect_at_next_pass_only`; settings 23/23). The web and control code share one loop, so no locking is needed (main.cpp `loop()`). Not a device test. |
| B2-18 | Login on POST routes (risk 21) | Device: without login, POST Apply, Clock set, and Factory reset each refused. | PASS 2026-11-02. Run from an iPhone on the AP with a Shortcut (no login). `/temp/apply`, `/system/apply`, `/factory/reset` and `/clock/apply` each return "Session ended". Test 3 first used the wrong URL (`/clock`), which returned the login page; it was re-run with `/clock/apply` and passed. Afterwards on home Wi-Fi: `tzIndex=1` and `minSet=3.00`, same as before the test. |
| B2-19 | Clock set (risk 22) | Device: set a valid date and time; set a year before 2024 (rejected). Check the log note and the DS3231 time after a reboot. | PASS 2026-11-05 (device). Set 2026-11-05 11:20:00 from the Clock page: log showed `clock set from web: 2026-11-05 11:20:00`. `clock` read 11:20:37 about 37 s later, so the time ran on from the set value. After a power-on reset (`Reset reason: power-on`, `DS3231: found`), `clock` read 11:21:11 with the logger at 11:21:01 at 5 s, so the time was kept. Earlier, 2026-11-02: Set clock now and Apply TZ behaved as expected; year 2023 rejected with "year 2024 to 2099"; time kept after RESET. Separate item, resolved (see D-90): `GAP` rises to about 1.4 s when the AP opens, all in `Portal::start()`; idle passes stay at 27–58 ms. |

| B2-20 | Factory reset (risk 23) | Device: Factory reset, Back, then typed RESET confirm. Check every 8.1 value returns to default. Power cut during the write is not tested; the code path is reviewed. | PASS 2026-10-31. Defaults restored after reboot (logs `serial_20261031_111934.log` lines 283–323 and `serial_20261031_115119.log` lines 30–57). Log continues across the reboot. Typed RESET required (refusal confirmed by user, not in log). `minSet` 3.00, `tempOffset` 0.00, `maxSet` 5.00, `lowHard` 1.00, `highHard` 6.00, `lvcCut` 11.50, `lvcRestore` 12.50 match config.h. `tzIndex` 4 before reset, 1 after. Energy totals are not checked here: Phase 3 is not built, so there is no command or reading yet (see section 3). |
| B2-21 | Idle timeout discards pending (D-84) | Device: change Temperature offset, click Apply, do not touch the page or Save/Cancel. Wait for the AP timeout (60 min by default, or the value set on the System page) with the page open (polls running). Then `get tempOffset` on the serial logger. Log shows "Web AP closed". Compiled 2026-10-30 (zero project warnings). Device test 2026-10-30 at 5 min: pass (user). Offset 0.5 applied, no input for 5 min with the page open: the phone closed the page, and `get tempOffset` returned 0.0 (the saved value). Re-run at the 60 min default after the timeout change is flashed: not yet run. | Log shows "Web AP closed" after the timeout since the last action. `tempOffset` returns to the saved value. |
| B2-22 | Setpoint and offset commit rounding (D-86, D-86a) | Native: `test_b2_15_offset_rounds_to_hundredths`, `test_b2_15_setpoints_round_to_hundredths` (settings 21/21). Device: PASS 2026-10-31 (log `serial_20261031_111934.log`). Commit step: the box rounds to 2 decimals on leaving the field, and RAM does not change until Apply (lines 11–33). Apply, then Save & Exit (line 157 "settings saved"), then `get minSet=3.25` (line 168) and `get tempOffset=0.66` (line 172). Values persisted. | Native: rounded values as in the test. Device: the box shows 2 decimals after commit, and the saved value is the rounded value. |
| B2-23 | LVC on the System page (D-87) | Native: `test_b2_15_lvc_rounds_to_tenths` (settings 21/21; full native 104/104). Device: on the System page, type 11.46 into lvcCut and commit (Done). Box must show 11.5. Apply (no warning, 11.5 is in 11.0–12.0 V). Save & Exit, then `get lvcCut`. Temperature page must not show lvcCut or lvcRestore. | Native: 0.1 V rounding, out-of-range rejected. Device: PASS 2026-10-31 (log `serial_20261031_111934.log`, lines 94–103). Box rounds to one decimal on commit. `get lvcCut` reflects the edit after Apply (11.60), and remains 11.60 after Save & Exit (line 98 "settings saved", line 103). The log does not record the typed input; the expected 11.5 example was not the value used. |


**Layout gate:** the main page layout (design 11.2) was approved by the user on 2026-11-02, so B2-05 and B2-06 may now be run.

---

## 3. Phase 3: energy

### 3.1 Native unit tests

| ID | Test | Pass criterion |
|---|---|---|
| N3-01 | Integration: 12 V × 4 A for 3600 one-second steps | 48 Wh ±0.001 Wh. |
| N3-02 | Day boundary at local midnight, from the UTC clock converted with the zone rule (10.1) | totals move to "yesterday" at 00:00:00 local, for a UTC-5 and a UTC-7 zone. |
| N3-03 | Local day of 23 h (spring forward) and 25 h (fall back) | Both are one local day. Totals are not cleared at the change. Totals before and after are kept. |
| N3-04 | Reset today, reset yesterday, reset continuous | each clears its actual and theoretical totals only. |
| N3-05 | Theoretical energy (A19): cooler ON 25% of the time at 48 W | theoretical = mean ON power × elapsed time, from the same samples. |
| N3-06 | Flush every 10 min | an NVS write per 10 min, never on the 1 s path. |
| N3-07 | Power cut between flushes | totals restored to the last flush value. Loss ≤ 10 min of energy. |
| N3-08 | Theoretical energy before the first ON sample (A30) | Uses the nominal 45.6 W constant until the first measured ON sample, then switches to the measured mean. Never 0 Wh while the cooler is off. |
| N3-09 | Reset written at once (risk 26, proposed) | A reset writes to NVS immediately, not on the 10 min flush. A simulated restart after the reset keeps it cleared. |
| N3-10 | Clock invalid (A29) | Integration pauses while the clock is invalid and resumes when it is valid. No time is added during the pause. |
| N3-11 | Time base: fixed zone, winter and summer (`CST6`, `MDT7`) | The same UTC epoch gives UTC-6 (CST6) and UTC-7 (MDT7) in both January and July. No DST shift. |
| N3-12 | UTC0 zone (index 0) | Local time equals UTC. |
| N3-13 | Eastern, UTC to local, both sides of spring forward (2026-03-08 02:00 local) | Before the change UTC-5, after UTC-4. Local times 01:59 and 03:00 are correct. |
| N3-14 | Eastern, UTC to local, both sides of fall back (2026-11-01 02:00 EDT → 01:00 EST) | Before UTC-4, after UTC-5. The repeated local hour 01:00 to 01:59 maps to two different UTC times, and both are shown correctly. |
| N3-15 | Local to UTC, spring-forward gap (2026-03-08 02:30 local) | Rejected with the gap error. The UTC value is not written and the DS3231 is not changed. |
| N3-16 | Local to UTC, fall-back repeat (2026-11-01 01:30 local) | First occurrence used (EDT, UTC-4), giving 05:30 UTC. The repeat flag is set for the page message. |
| N3-17 | Energy day index at a 23 h day (spring forward) | The day index changes at the local midnight UTC epoch. The day is 23 h long. |
| N3-18 | Energy day index at a 25 h day (fall back) | The day index changes at the local midnight UTC epoch. The day is 25 h long and the energy totals are kept. |
| N3-19 | Rule parser: malformed or unsupported strings (`EST`, `EST5EDT,J60,J300`, empty, offset over 24 h) | Each is rejected. The zone falls back to UTC with a warning flag. No crash. |
| N3-20 | Newfoundland half-hour (`NST3:30NDT2:30,M3.2.0,M11.1.0`) | Winter UTC-3:30, summer UTC-2:30. Round-trip local to UTC to local is exact. |
| N3-21 | Round trip for all zones, 2026 to 2028, hourly | local → UTC → local returns the same fields, except for the gap times (rejected) and the repeat hour (first occurrence). |
| N3-22 | Table structure: index bounds and count | `kZones` count matches the highest valid index plus one. An index out of range is rejected. The table is compiled with the zone count visible to the select. |

Each zone added or corrected under 10.1.5 adds its own test in the N3-11 style. The test name carries the zone label.

Status (2026-11-05): N3-11..N3-22 are unit tested (`test/test_timezone`, 13 tests, native 141/141 passed). Firmware compiled with zero project warnings. B3-05..B3-09 are not yet run on hardware. Zone rules are not yet checked against an authoritative source.

### 3.2 Bench tests

| ID | Test | Method | Pass criterion |
|---|---|---|---|
| B3-01 | Energy against the meter | Fixed 12 V bulb load, 2 h. Compare the firmware continuous total against V × I from the meter readings over the same 2 h. | Within ±3% of the meter. |
| B3-02 | Energy reset | Reset each total with confirmation. | Each clears only its own totals. Each reset row shows "since" with the reset time; Today/Yesterday show the rollover time after midnight. Status: PASS 2026-11-08 (user). Reset and midnight rollover correct; Yesterday takes Today's values at midnight; the live page and the CLI `E=` field match Today Actual; the 2 s poll does not hold the AP open (2 min idle timeout tested). Live refresh and one-decimal Wh confirmed. kWh still needs a longer run. |
| B3-03 | Power cut | Power cut 30 min into a run, then restore. | Totals restored to at least the last flush. Loss ≤ 10 min. |
| B3-05 | One-time RTC re-set after flashing | After flashing, sync once (B3-04 retired; B3-07 and B3-06 cover the UTC path). Check the DS3231 reads UTC, not local. | The UTC value matches the phone UTC. The local display shows the selected zone's offset. |
| B3-10 | Main page live clock and zone | Open the main page. Compare the Clock row with the phone and with CLI `clock`. Check the zone name is appended (EST or EDT for Eastern) and changes with DST. Reboot and check again. | Clock row ticks each poll, matches local time, and ends with the zone name in effect (no separate tz row). Status: PASS 2026-11-17 (user). Main page showed 13:26:20 EST, matching the phone. After a reboot it showed 13:27:06 EST. With the clock set to 2027-07-01, the CLI and main page both showed EDT (CLI and main page readings 2027-07-01 12:00 to 12:01 EDT). Clock restore to EST after this test: pending. |
| B3-11 | Set Clock gating (D-96) | Open the Clock page. Check Set Clock is disabled (grey). Edit the date/time box: enabled (blue). Change the zone: still enabled, and the box still shows the typed digits. Set Clock: writes those digits in the selected zone, then disabled again after the page reloads. | Gating as stated. Status: PASS 2026-11-17 (user). Set Clock disabled on open; enabled on date/time edit; still enabled after zone change with typed digits kept; Set Clock wrote 13:58:00 zone 3 (serial: "clock set from web"); disabled again after reload. |
| B3-14 | CLI clock and help | `clock` shows local time with the zone name (EST/EDT). `status` shows the same clock. `help` lists every command and settings key with its range, and the tzIndex labels. | Output as stated. Status: PASS 2026-11-17 (user). `clock` and the status CLK field match the iPhone (Clock page showed both at 13:18). `help` lists every command and settings key with its range and the tzIndex labels 0 to 7. |
| B3-12 | Zone saved with clock (D-96) | Case 1: change zone, Sync from this device. Case 2: change zone, edit date/time, Set Clock. Case 3: Sync alone. Case 4: edit date/time, Set Clock. Case 5: change zone, Set Clock (typed time read in the new zone). After each, reboot and check `get tzIndex` and the clock. Also check that a zone change alone (no Sync or Set Clock) is not saved. | In each case the zone and clock persist across reboot. A zone change alone is not saved. Status: PARTIAL 2026-11-17 (user). Case 1 PASS: Sync from this device, reboot, `get tzIndex` = 3 and clock 14:01:11 EST. Case 2 PASS: zone 4 and Set Clock 14:04:00 (CDT), reboot, `get tzIndex` = 4 and clock 14:06:25 CDT. Case 3 PASS: Sync from this device (zone 4), reboot, `get tzIndex` = 4 and clock 14:08:25 CDT. Case 4 PASS: Set Clock 14:13:00 zone 4, reboot, `get tzIndex` = 4 and clock 14:13:53 CDT. Case 5 PASS: zone 3, Set Clock 14:12:00 local, reboot, `get tzIndex` = 3 and clock 14:12:33 EST. Zone-only check PASS: zone changed to Central with no Sync or Set Clock, reboot, `get tzIndex` = 3 and clock 14:14:41 EST (zone change not saved). Status: PASS 2026-11-17 (user). |
| B3-13 | AP timeout setting (D-96) | System page: set AP timeout to 1 min, Apply, Save & Exit. Reboot. Confirm the value with `get apTimeoutMin`. Open the AP, leave it idle, and check the AP closes about 1 min after the last touch. Restore 60. | Value persists across reboot. AP closes from last touch, not from login. Status: partly verified on hardware (2 min run): after Save & Exit and reopening the AP, it closed 2 min after the last touch and the CLI reported the close. Not yet checked: a 60 min run with no early close. Reboot persistence confirmed on hardware: apTimeoutMin set to 60, Save & Exit, reboot, CLI `get apTimeoutMin` = 60. A change applies at the next AP opening (D-96). Client-leave check (D-98), verified on hardware 2026-11-06: connected the phone, locked it. The AP and yellow LED went off and the serial log showed "Web AP closed". After the AP button, reconnecting showed the login screen and login worked. Not yet checked: a 60 min run with no early close. Done 2026-11-06 with the phone auto-lock off: the AP stayed open for the full 60 min (opened 14:04, closed 15:04 by timeout, LED off, "Web AP closed" logged). B3-13 complete. |
| B3-06 | Local entry conversion | Set zone Eastern. Enter local 12:00 on 2026-11-05 on the clock page and set. Read the DS3231 UTC. | 17:00 UTC (EST, UTC-5). |
| B3-07 | Zone change does not move the clock | Change the zone on the clock page, apply and save. Read the DS3231 UTC before and after. | DS3231 UTC unchanged. Only the displayed local time changes by the offset difference. |
| B3-08 | Gap rejection on the page | Enter local 2026-03-08 02:30 with zone Eastern and set. | Page shows the gap error. DS3231 unchanged. |
| B3-09 | Energy day across a DST change (bench, optional) | Keep the cooler running across the next DST change (next fall back in the Eastern zone). | Today and yesterday totals are not cleared at the change. Page shows the right local date. |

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
| N4-13 | Summary Today and Yesterday | records either side of local midnight fall in the correct day. The DST day (23 h or 25 h) is one local day. Zoom and pan do not change the result. |
| N4-14 | Trend autoscale | each series axis min and max equal the visible data min and max, with the margin. |
| N4-15 | CSV local timestamp | local `YYYY-MM-DD HH:MM` from the UTC epoch matches the running zone rules (D-106). |
| N4-16 | Read during append (risk 35) | Read the log file while a batch is being appended. | Reader returns only complete batches with valid CRC. No torn batch. |

### 4.2 Bench tests

| ID | Test | Method | Pass criterion |
|---|---|---|---|
| B4-01 | 24 h soak (requirements section 15, Phase 4) | Run 24 h with a 12 V lamp (about 27 W) switched by the MOSFET. Cycling of the load is not required, since this test is for logging. Started 2026-11-13 14:51:30, AUTO, serial logged to `logs\serial_20261113_145130.log` (`tools/serial_log.py`). | 1440 minute records. Every batch CRC valid on download. No reset. Flags column shows any output change. A failure-to-cool alarm during the run is expected with no real heat load and is not a fail. |
| B4-02 | Power cut mid-batch | Cut power at three random times during a batch. | Earlier batches present. The cut batch dropped. Loss ≤ 10 min. Status: **Cut 1 passed (2026-11-13).** Power off 13:03:00, off about 2 min, restored about 13:05. Last saved row before the cut 12:53; rows 12:54 to 13:02 lost (9 min); earlier rows present. Within the 10-min window (D-38). Cut 2 passed (2026-11-13): download 13:52:10 (flush), power off 14:02:00, restored 14:04:00. Last row before the gap 14:01, all rows 13:52 to 14:01 present, so loss 0 min. The batch filled at the 14:01 close, just before the cut. The 14:02 and 14:03 gap is the outage, not loss. Cut 3 passed (2026-11-13): download T 14:29:00, Menu 14:29:11, power off 14:38:50 (project clock about 14:38:47, reference clock was 3 s fast), restored 14:40:50. Last complete row 14:37; only the 14:38 minute lost (about 1 min). **Accepted as passed by the user (2026-11-13) with these notes.** Notes: (a) the 10-minute worst case was not reproduced. Cut 3 kept 14:30 to 14:37, which the batch model (flush at T, batch fills at 10 records) predicted would be lost. The source of that flush is not identified. Possibly a request from the browser during the quiet window; the Menu page only polls `/status`. Open item if the worst case must be proven. (b) Loss in the three cuts was 9, 0 and about 1 minute. The 10-minute limit (D-38) is the design bound, and it is not shown to be the observed worst case. |
| B4-03 | Graph against CSV | Spot-check 10 points on the graph against the CSV. | Each point matches its 5-minute average. **Passed (2026-11-13).** 12 points, 11:35 to 12:30 local, all match the mean of the CSV minute rows after rounding to the nearest unit. Bucket rule: the point labelled HH:MM covers the minute records from HH:MM up to the next label. The 12:30 point was read at 12:34:34 and covers only 12:30 to 12:33 (4 records), so it is a partial bucket. |
| B4-04 | Retention over 48 h | Run 50 h (in addition to B4-01 if time allows). | File window is between 24 and 48 h. |
| B4-05 | Flash wear (risk 13) | Desk check of write count (144 per day) against the flash endurance figure. | **Desk check done (2026-11-13), not measured on the board.** 144 appends a day, 120 bytes each, about 17 KB a day. Worst case with no wear levelling: about 5 block erases a day in one block (design 15.1, risk 32). Datasheet endurance: 100,000 P/E cycles (ESP32-S2 datasheet 5.7, p.52). 100,000 / 5 = 20,000 days, about 55 years. Even at 10 erases a day to one block (a generous margin for LittleFS metadata commits, not measured), it is about 27 years. Endurance is not a concern for this design. |
| B4-06 | CSV download on the iPhone | Tap Download CSV on the trend page, then return with Menu. | File saves (or previews) as expected. Menu button works after the download. Status: **Passed on the iPhone (2026-11-13).** Safari app (not captive portal): the Trend page stays open after Download, and Trend and Menu both work. Captive-portal sheet: Download shows the data table; the OS back button returns to Trend, then Menu works. The file has no `.csv` extension on iOS (accepted, D-124, FUTURE-2 help note). |
**Trend page gate:** the Phase 4 trend page design (design 11.7, D-103) must be approved before B4-03.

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
| B5-05 | Sensor unplugged after a good update (new image running normally) | Existing sensor alarm shows. Device stays on new image (no automatic rollback). Manual rollback is the recovery (D-135). |
| B5-06 | Image that fails before the mark-valid call in `setup()` (test build that aborts setup) | rolls back on reset (design 16.8, D-135). |
| B5-07 | Cooler state before, during and after an update, bench load | cooler state correct at each stage; OFF on reboot, then normal control (design 16.3 step 4, 16.8). |
| B5-08 | 12 V below 12.5 V (mean of 5 s), then reload Maintenance | file picker and Update disabled; message shows the reading and the 12.5 V minimum. Serial shows nothing written. |
| B5-09 | Good update (serial open) | serial shows "upload start", then "installed ... rebooting in 13000 ms", then after reboot "boot after firmware update". Maintenance page shows the build table (running and other slot: version, git hash, build time, slot) and Installed OTA on the other row (see B5-12). Success page is styled and counts down from 10 seconds. The phone's countdown reaches 0 before the reboot (device waits 10 s + 3 s margin, D-138, D-141). Stall measured 2026-11-16 with `cfg::kDiagTiming` on (cooler OFF, 928976 bytes): `Update.begin` 0 ms, `Update.end` 180 ms, upload total 10481 ms, of which `Update.write` 7049 ms (about 130 KB/s), no single write over 500 ms. The rest is network transfer. The control loop is paused for the whole upload request, so the status line gap is about 10.5 s. The watchdog is fed per chunk and does not fire. (D-139) |
| B5-10 | Wrong image, or truncated image, with serial open | serial shows "upload failed" with the cause and bytes received. Maintenance page after the next boot says "not after an update". |
| B5-12 | Build identity (D-140), two steps: USB flash, then OTA | After the USB flash: running row shows version, git hash with `-dirty` when uncommitted, build time and slot; other row "image without build info" (older image has no marker); Installed USB on the running row after the USB flash. After the OTA: running row shows the new version; other row shows the USB build's version, hash, build time and slot; Installed OTA on the running row. Hardware 2026-11-16: USB 0.4.11, then OTA 0.4.12, both as expected. |
| B5-11 | Idle Maintenance page longer than the AP timeout (set short, for example 1 min), then pick file and Update | file-picker click keeps the session alive; upload completes. Reload after timeout shows login. Repeat without the picker click to confirm the timeout still applies. |
| B5-13 | Install records per slot: USB flash of this build, then OTA of 0.4.14 | Verified 2026-11-16 (user). Running row Installed USB after the USB flash; after the OTA the running row shows OTA and the other row shows USB with the USB build's version, hash and time. The legacy `ota_build` migration did not run: the last OTA slot (app1) was not the running slot at this boot, so the migration condition was false. It cannot trigger again once both slot keys exist. |
| B5-14 | Roll back to a USB-flashed Standby (0.4.13 from app0 while running 0.4.14 in app1) | Verified 2026-11-16 (user): running shows USB 0.4.13 and Standby shows OTA 0.4.14. Installed values correct. Cooler state after reboot not recorded: check next time. |
| B5-14a | Rollback while cooler ON (MANUAL ON) | Verified 2026-11-16 (user, two runs at 18:36 and 18:55). COOL=ON until the Rollback press, then COOL=OFF at that moment and through the countdown and reboot. After boot the cooler came back ON at about 7 s because MANUAL(ON) is read from NVS. Energy carried over (see decision on restart flush). |
| B5-15 | Second rollback | Verified 2026-11-16 (user): running shows OTA 0.4.14 and Standby shows USB 0.4.13. Rows swapped as expected. |

| B5-16 | Confirm page with 12 V below 12.5 V, and with no valid Standby image | Verified 2026-11-16 (user, 12 V 12.46 V): file picker and Update disabled with the reason. Closed with a known limitation: the page reads 12 V only when it loads, so a later drop is not shown until reload. The server still refuses an upload start and a rollback below 12.5 V (`ota_portal.cpp`). |
| B5-18 | Energy and minute batch across planned restarts: OTA (fixed image) and Rollback | Verified 2026-11-16 (user). Rollback (18:55 run): E 23.9 Wh before and after. OTA 0.4.15 to 0.4.16 (19:14 run): E 29.0 Wh before and after. A first OTA from a pre-fix image lost 1.3 Wh (27.3 to 26.0), as expected for the old image. Known gap, accepted: the minute in progress at reboot is not written (rollback 18:55 row covers post-boot seconds; OTA 19:07 row missing). See D-143. Follow-up 2026-11-17 (user), small energy: Rollback 0.2 Wh before (13:41:54) and 0.2 Wh after (13:42:01). Reboot from System page on 0.4.16: 0.3 Wh before and after (13:43 run). Resolution 0.1 Wh. A reboot on 0.4.14 (before rollback) lost 17.8 Wh, confirming the old image was running. |

---

## 6. Requirement acceptance tests (requirements-input section 15)

| ID | Requirement | Method | Pass criterion |
|---|---|---|---|
| A-1 | Holds 4.0 °C ± 1.0 °C for 24 h at 25 °C ambient with 10 door openings | Cooler in its enclosure, 24 h, 10 door openings. Reference thermometer logged alongside the DS18B20. Run after Phase 2. | Readings stay between 3.0 and 5.0 °C, except door-opening excursions that return to 3.0–5.0 °C within 30 min (D-48). |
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

## 8. Decisions (resolved 2026-10-21)

| Q | Topic | Decision | Log |
|---|---|---|---|
| Q-T1 | Current out-of-range limit | −5.0 to 5.0 A is valid. Outside is logged invalid. Design 5 corrected. | D-47 |
| Q-T2 | 24 h acceptance (A-1) | Excursions for door openings are allowed if they return within 30 min. Other readings stay 3.0–5.0 °C. | D-48 |
| Q-T3 | Watchdog test command | `wdt-hang` added, TEST build only. Design 8.6 updated. | D-49 |
| Q-T4 | Sensor fault timing | 10 consecutive bad reads (about 20 s at a 2 s period). No-response reads count as bad. Design 4.2 and 5 aligned. | D-50 |

## 9. Open questions from the 2026-10-22 review

| Q | Topic | Question | Default if unanswered |
|---|---|---|---|
| Q-T5 | Battery inrush dip (B1-07) | **Revised 2026-10-22 (see Q-T7):** the user's battery is 65 Ah, not 24 Ah. **Proposed:** B1-07 uses the battery (see B1-07), with a fuse in each lead. Its dip depth depends on charge, so the result is qualitative. | Approved 2026-10-22 (D-51). Battery size superseded by D-63. **Deferred 2026-11-17 (user): any use of a lead-acid battery waits until the production install is complete.** |
| Q-T6 | High-power variable PSU | **Answered 2026-10-22:** the user has no high-power variable PSU. Only the 1 A variable 0–25 V bench supply is available. **Proposed:** variable-voltage tests under the cooler load are dropped. LVC under load is covered by unit tests and the no-load bench tests (B1-05, B1-06). It is listed as not tested on hardware. | Approved 2026-10-22 (D-52). |
| Q-T7 | Battery size for B1-07 | **Answered 2026-10-22:** the user's battery is 12 V conventional deep-cycle, 65 Ah at 20 h, 120 min reserve, 675 CCA at 0 °C. A larger battery dips less than the 24 Ah one, so the dip may be too small to test LVC debounce. **Proposed:** run B1-07 as written and record the real dip. If it is too small, the user decides whether to add a series resistance in the battery lead. The result stays qualitative. | Superseded by D-72 (B1-07 dropped 2026-10-26). |
| Q-T8 | Reference thermometer | **Answered 2026-10-22:** the user's reference is the MEATER Pro/2, stated as certified to ±0.1 °C. The rated range was not verified online. **Proposed:** an ice-point check before any temperature test (both read 0.0 °C within ±0.1 °C). If the check fails, stop. The user should confirm the probe's rated range for 0–5 °C against its documentation. | Proposed, ice check required (D-64). |
