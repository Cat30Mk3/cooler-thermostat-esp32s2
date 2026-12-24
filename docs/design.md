# Cooler Thermostat Design

Status: **approved by the user (2026-10-21).** Firmware may start after the risk review (section 15) and test plan are done, following the CLAUDE.md phase order. Open gates: the Phase 4 trend page (11.7, proposed 2026-11-12, D-103 to D-106). The main page layout was approved by the user on 2026-11-02. Items still marked **(proposed)** are not yet confirmed, but are not blocking.
Inputs: [requirements.md](./requirements.md), [decisions.md](./decisions.md), [requirements-input.md](./requirements-input.md).

Items marked **(proposed)** are Claude's recommendations. Questions Q1–Q8 (section 12) are answered and recorded in requirements.md and decisions.md (D-33, D-34 and the D-24 to D-32 updates).

---

## 1. Hardware facts used in this design

| Item | Value | Source |
|---|---|---|
| MCU board | Wemos / Lolin ESP32-S2 mini | user |
| Flash | 4 MB | PlatformIO board definition `lolin_s2_mini.json` (`flash_size: 4MB`) |
| RAM | 320 KB SRAM (`maximum_ram_size` 327680) | same file |
| PSRAM | Board flag `BOARD_HAS_PSRAM` is set. Not relied on. | same file. Unverified on the physical board. |
| Framework | Arduino on `espressif32@6.3.2` (Arduino-ESP32 2.0.x) | platformio.ini, D-01 |
| Pins | See section 2 | bring-up tests |

Pins used:

| Function | GPIO | Notes |
|---|---|---|
| AP trigger button | 37 | INPUT_PULLUP, active LOW, FALLING interrupt |
| Built-in LED | 15 | heartbeat, 1 Hz, TEST build only (D-74) |
| Red alarm LED | 21 | coded flashes (section 7). At boot, alternates with yellow for 5 s (startup indicator, D-153) |
| Yellow AP LED | 17 | on while the AP is open |
| MOSFET gate | 36 | 150 Ω series, 10 kΩ gate-to-source pull-down. IRLZ44N low-side. |
| Blue cooling LED | none | in the MOSFET drain circuit, lit whenever the MOSFET conducts (D-08) |
| DS18B20 data | 6 | 4.7 kΩ pull-up to 3.3 V (D-05) |
| ACS712 OUT | 1 (ADC1_0) | 10k/20k divider, ratio 1.5. Sensor in the 12 V input feed, so it reads total project current (D-66). |
| 12 V sense | 2 (ADC1_1) | 100k/10k divider, ratio 11 |
| I2C SDA / SCL | 33 / 35 | DS3231 at 0x68. Module EEPROM at 0x57 is not used. |

**Default-off at reset.** At reset the MOSFET gate pin is an input. GPIO36 has no internal pull-up or pull-down on the ESP32-S2 (datasheet Table 2-1), so the external 10 kΩ pull-down is the only thing that holds the gate low. GPIO36 is not a strapping pin, so the boot process does not drive it high. This is a hardware fail-safe and does not depend on firmware. The gate's high level depends on the VDD_SPI rail (risk 5 in section 15).

---

## 2. Architecture

### 2.1 Layers and dependency rule

```
main.cpp (wiring only)
   │
   ├── Scheduler ─────────────── calls each task at its rate
   ├── Web / AP (Phase 2, 4) ─── reads state, sends settings changes
   │
   ├── Control (PURE)  ───────── decides cooler ON/OFF, alarms, energy math
   │      ▲ inputs as plain structs; no Arduino, no ESP calls
   │
   ├── Hardware adapters ─────── implement ISensor, IActuator, IClock
   │      Sensors (DS18B20, ACS712, 12 V, DS3231), Actuators (MOSFET, LEDs)
   │
   ├── Services ──────────────── Settings (NVS), Log (LittleFS), Alarms LED pattern
   │
   └── Globals (config.h) ────── pins, limits, defaults, rates, macros
```

Rules:
- Control code never includes Arduino or ESP headers. It is tested with PlatformIO `native` and Unity (CLAUDE rule 5, D-07).
- Adapters implement the interfaces. Control code only sees the interfaces and plain input structs.
- Only `main.cpp` wires adapters to control.

### 2.2 Interfaces (proposed)

| Interface | Methods | Implemented by |
|---|---|---|
| `IClock` | `nowMs()` (millis), `epochSeconds()`, `localTimeValid()` | `millis()`, DS3231 adapter (native: fake) |
| `ISensor` (temperature) | `readCelsius(out)`, `status()` (OK / BAD / STALE) | DS18B20 adapter |
| `ISensor` (volts, amps) | `readVolts(out)`, `readAmps(out)` | ADC adapters (native: fake) |
| `IActuator` | `setCoolerOn(bool)`, `isCoolerOn()` | MOSFET adapter (drives GPIO36, blue LED follows automatically) |

### 2.3 Module list (one library per functional group, per the requirements)

| Library | Contents | Pure? | Phase |
|---|---|---|---|
| `Globals` (exists) | pins, limits, defaults, rates, macros, one config header | yes | 1 |
| `Control` | hysteresis, precedence, state machine, LVC debounce, failure-to-cool, high-temp timer | **yes** | 1 |
| `Faults` | sensor fault counter, voltage validity, clock fault, alarm set | **yes** | 1 |
| `AlarmLed` | flash-code pattern generator for the red LED | **yes** | 1 |
| `Sensors` | DS18B20 (wraps OneWire + DallasTemperature, non-blocking), ACS712 and 12 V ADC readers, DS3231 time. Conversion functions pure. | partly | 1 |
| `Actuators` | MOSFET output, LED outputs | no | 1 |
| `Settings` | NVS (`Preferences`) load/save, defaults, range and consistency checks | validation pure | 1 |
| `Energy` | power × time accumulators, day boundaries, no-control model | **yes** | 3 |
| `LogStore` | minute accumulator, record encode/decode with CRC, two-file rotation, decimation for graphs | encode/decode pure | 4 |
| `Web` | AP lifecycle, PIN, pages, JSON/CSV endpoints. Engine copied from matrix clock `AP_Config_Portal` (its contract forbids project globals, so it ports cleanly). | no | 2 |
| `Scheduler` | cooperative task table on `millis()` | pure | 1 |

Reuse from the matrix clock project:
- `AP_Config_Portal`: engine, PIN gate, session timeout, DNS captive redirect, staged status.
- `MatrixClock_Config`: the Preferences pattern and the "clock settings" page (TZ, date, time).
- `DS18B20_Manager`: the OneWire and DallasTemperature setup. Its blocking `requestTemperatures()` is **not** reused. Conversion is started with `setWaitForConversion(false)` and read 750 ms later.
- `secrets.h` scheme: `include/secrets.h` is git-ignored. `include/secrets_template.h` is committed with dummy values.

### 2.4 Terms

- **PURE**: code with no Arduino or ESP headers, no hardware calls, no clock reads and no globals. Inputs are plain values or structs, and outputs are return values. The same inputs always give the same outputs. This lets the control, fault, alarm and energy logic be unit tested on a PC (`native`) without the board. The hardware adapters are the part that needs bench testing.
- **native:fake**: the PlatformIO `native` environment compiles the project for the PC, not the ESP32. A "fake" is a test double (a stand-in that returns scripted values for ISensor, IActuator or IClock). Native tests therefore exercise the pure logic with fake inputs. They do not touch real hardware.

---

## 3. Scheduler and task rates

Cooperative loop. No FreeRTOS tasks (CLAUDE rule 7, D-09). Each task records `lastRunMs` and runs when its period has elapsed. Every task must return quickly. The longest expected blocking call is an NVS or LittleFS write, a few ms.

| Task | Period | Work | Notes |
|---|---|---|---|
| Watchdog feed | every pass | feed task WDT | section 6.3 |
| AP button | 20 ms poll | debounce the flag set by the ISR | ISR only sets a flag |
| Sensor request | 2 s | start DS18B20 conversion | non-blocking |
| Sensor read | 800 ms after request | read scratchpad, CRC check, validate | DS18B20 12-bit conversion ≈ 750 ms |
| ADC sample | 250 ms | 16-sample averages of ACS712 and 12 V | `analogReadMilliVolts`, `ADC_6db` (12 V), `ADC_11db` (ACS712) |
| Clock read | 1 s | DS3231 time, validity | |
| Control + safety | 1 s | evaluate precedence, drive MOSFET | the only task that changes the cooler |
| Alarms | 1 s evaluate, 20 ms LED pattern | alarm set, red LED | |
| Energy integration | 1 s | P × dt | Phase 3 |
| Minute accumulate | 1 s sample, 60 s close | minute average record | Phase 4 |
| Log batch flush | 10 min | append 10 records to LittleFS | Phase 4 |
| Settings save | on change, and with energy totals every 10 min | NVS write | never on the 1 s path |
| Heartbeat LED | 500 ms toggle | GPIO15, TEST build only (D-74) | |
| AP service | every pass | web server, DNS | Phase 2 |
| Serial status | 5 s | one line of state | Phase 1 monitoring |

---

## 4. Control logic

### 4.1 Inputs and outputs (pure)

Inputs each second:
- `tempC` (corrected, see 8.1) and `tempValid`
- `volts` and `voltsValid`
- `clockValid`
- `now` (seconds)
- settings snapshot: setpoints, hard limits, LVC, mode, manual state

Output: `coolerOn` (bool), plus the alarm set (section 6, 7).

Current (`amps`, corrected per 8.5) is not a control input. Control does not depend on current, so an invalid current reading cannot stop or start the cooler. Current is used by the energy code (section 10) and the log (section 9), and the ACS712 is the only current input.

### 4.2 Precedence (first match wins)

| # | Condition | Cooler | Alarm |
|---|---|---|---|
| 1 | Boot not finished (settings and sensors not yet read) | OFF | none |
| 2 | Temperature sensor fault (10 consecutive bad reads) | OFF | Sensor fault |
| 3 | 12 V reading invalid (outside 6–16 V) | OFF | Voltage sensor fault |
| 4 | Low-voltage lockout (see 4.3) | OFF | Low voltage |
| 5 | Temperature below low hard limit (default 1.0 °C) | OFF | Low temperature |
| 6 | Mode MANUAL | manual state (ON or OFF) | none |
| 7 | Mode AUTO, hysteresis (4.4) | per hysteresis | none |

Overlays that do not change the cooler:
- High temperature (above high hard limit for 30 min): alarm only.
- Failure to cool (ON for 60 min without a 0.5 °C fall): alarm only **(proposed, pending Q7)**.
- Clock fault: alarm only, because time affects logging and not control.

Manual mode does not override rows 1–5. A manual ON request cannot run the cooler below the low hard limit or during low voltage.

### 4.3 Low-voltage lockout with debounce

- Trip: 12 V below the cut-off (default 11.5 V) for **10 s continuously**. Restore: 12 V at or above the restore value (default 12.5 V) for 10 s.
- Reason for the debounce: the measured inrush dip reached 11.25–11.37 V at the moment the TEC switched on (bring-up data). Without debounce, every start would trip the lockout.
- Under load the battery read about 12.0–12.2 V while the cooler ran. The 11.5 V cut-off is therefore 0.5 V below normal running voltage. The 12.5 V restore is reached only with the cooler off and the battery charged.

### 4.4 Hysteresis (auto)

- Cooler turns ON when `tempC >= maxSetpoint` (default 5.0 °C).
- Cooler turns OFF when `tempC <= minSetpoint` (default 3.0 °C).
- Between the two, the previous state is held.
- On boot, the state starts OFF. It turns ON only when `tempC >= maxSetpoint`.
- No minimum off-time is needed (no compressor). TEC cycling rate is limited by the 2 °C band.

### 4.5 Failure-to-cool and high temperature timers (pure)

- Failure to cool: when the cooler turns ON, record the reference temperature. If `tempC <= reference − 0.5` within 60 min, restart the reference and timer. If 60 min pass without that fall, raise the alarm. The alarm clears when a 0.5 °C fall occurs or the cooler turns OFF.
- High temperature: timer starts when `tempC > highHardLimit`. It runs continuously while above the limit. Alarm at 30 min. Clears when the temperature drops to or below the limit.

---

## 5. Sensor validity and fault detection

| Sensor | Invalid when | Action |
|---|---|---|
| DS18B20 | CRC error, disconnected (−127), power-on value (85), out of range (< −55 or > 125 °C), or no response | Count consecutive bad reads (one read every 2 s). At 10 (about 20 s): sensor fault. Any valid read clears the count and the fault. (Decision Q-T4.) |
| 12 V divider | Outside 6–16 V | Voltage sensor fault. Cooler OFF (row 3). |
| ACS712 | Not used for control. Current outside −5.0 to 5.0 A is logged as invalid (D-45, decision Q-T1). | Logged only. No alarm. |
| DS3231 | I2C NACK or time before 2024-01-01 | Clock fault alarm. Logging writes records flagged "clock invalid". |

**Stuck sensor (deliberate omission).** No separate stuck-value detector. A stuck reading would show as failure to cool or as a temperature that never moves. The cooler cycles inside a 2 °C band, so a stuck-value rule has a high false-alarm risk. Failure to cool covers the realistic case. To review in the risk review.

---

## 6. Safety

### 6.1 Fail-safe state

Any sensor fault, low-voltage lockout, or low hard limit forces OFF and raises an alarm (A7, section 12). The cooler stays OFF until the condition clears, after which normal precedence applies.

### 6.2 Boot and power-loss behaviour

Boot order:
1. MOSFET pin driven LOW as the first action in `setup()`. The pull-down already holds it OFF (section 1).
2. Hardware watchdog started (6.3).
3. Settings loaded from NVS. Defaults applied on first boot, and any invalid stored value is replaced by its default. Each replacement sets a boot warning shown in the Alarms set.
4. Time read from DS3231.
5. Log file tail checked (CRC) and the last complete batch found.
6. Energy totals loaded (Phase 3).
7. Mode and manual state resumed (A2, D-19). The cooler still follows precedence, so AUTO starts OFF and MANUAL ON does not run through a low-voltage lockout.

Power loss: the cooler is OFF while unpowered. Up to 10 minutes of unflushed minute records are lost (see 9.4). Settings, mode, manual state and time zone are already in NVS.

### 6.3 Watchdog

- Task watchdog timer, 10 s timeout, fed every scheduler pass. Typical pass is well under 50 ms.
- Expiry resets the MCU. Default-off hardware (section 1) keeps the cooler OFF during the reset.
- The reset reason is printed on serial at boot and written to the log as an event. A single reset is **not** an alarm, because it clears on its own.
- **Watchdog latch (D-75, implemented 2026-10-29, verified on hardware in B1-21 for both `manualOn` states).** At boot, before any I2C or sensor code, the reset reason and an NVS flag are read. A task-watchdog reset with the flag clear sets it (one NVS write). While set, the cooler is forced OFF whatever `manualOn` or AUTO says, and alarm code 8 shows on the red LED. The flag clears after 1 min of continuous uptime (one NVS write). A boot loop resets every 10 to 13 s, so it never clears. Writes are bounded: two per isolated event, one for a boot loop's first reset, none for repeated boots. The latch is not RTC-based, because RTC memory is lost on power-on and brownout and is unverified across watchdog resets. Without the latch, a permanent stall with `manualOn` ON cycles the cooler. Known limit: a stall while the cooler is ON keeps the output ON until the watchdog reset (about 8 to 10 s); the latch only holds it OFF from that reset on (measured in B1-21, about 8 s on the first event).
- API names differ between Arduino-ESP32 2.x and 3.x. To be checked at build.

### 6.4 Brownout

The ESP32-S2 brownout detector is on by default and watches the 3.3 V rail that powers the MCU, not the 5 V input. The 5 V to 3.3 V regulator sits between the two, so a short sag on 5 V reaches the MCU only if it is deep or long enough to pull the 3.3 V rail below the detector threshold. A brownout reset is handled as in 6.3: default-off hardware keeps the cooler OFF, and the reset is recorded in the log flags (bit 2, section 9.1). The detector threshold is to be checked in the build. The bench supply-dip test is in the test plan.

### 6.5 Current limit

The fuse is 5 A, upstream of the buck converter. The measured TEC peak was 4.15 A (replacement sensor, bring-up data). That is 83% of the fuse rating before tolerance and inrush. To be reviewed in the risk review.

---

## 7. Alarm flash table (red LED, GPIO21)

Each alarm has a code: a count of short blinks, then a pause. Pattern: blink 250 ms on / 250 ms off, count blinks, then a 2 s pause. Multiple active alarms are shown in priority order, one code after another, in one repeating cycle. No alarms: LED off.

| Priority | Blinks | Alarm | Clears when | Cooler |
|---|---|---|---|---|
| 1 | 8 | Watchdog latch (D-75) | 1 min continuous uptime | OFF |
| 2 | 1 | Temperature sensor fault | a valid read | OFF |
| 3 | 2 | Low voltage (lockout) | 12 V ≥ restore value for 10 s | OFF |
| 4 | 3 | Low temperature (below low hard limit) | temperature above low hard limit | OFF |
| 5 | 4 | High temperature (above high hard limit for 30 min) | temperature at or below high hard limit | ON per control |
| 6 | 5 | Failure to cool (60 min ON, no 0.5 °C fall) | 0.5 °C fall or cooler OFF | ON per control |
| 7 | 6 | Clock fault | valid DS3231 time | per control |
| 8 | 7 | Voltage sensor fault (12 V invalid) | valid 12 V reading | OFF |
| — | — | Boot warning (defaults applied, NVS error) | on next valid settings save | per control |

Code 8 is first because the latch is the only alarm that means the firmware stopped. It starts every cycle, so it is seen in the short window after each reboot in a boot loop. Priority is the order in the cycle, not the blink count.

Alarms clear automatically (section 8 requirement). The LED is driven by the pure pattern generator, so the code table can be unit tested.

---

## 8. Settings

### 8.1 Persisted settings (NVS via `Preferences`)

Ten items. All are stored in NVS from Phase 1 (review point 6). Settings must survive a power cycle from the first firmware (CLAUDE rule 13), so the serial interface in 8.4 is part of Phase 1. The temperature offset is new (see 8.2).

| Key | Default | Range / rule | Phase |
|---|---|---|---|
| `minSet` | 3.0 °C | ≥ low hard + 1.0; ≤ maxSet − 1.0 (minimum band 1.0 °C, A21). Stored to 0.01 °C (D-86) | 1 (serial), 2 (page) |
| `maxSet` | 5.0 °C | ≤ high hard − 1.0; ≥ minSet + 1.0. Stored to 0.01 °C (D-86) | 1 (serial), 2 (page) |
| `lowHard` | 1.0 °C | fixed range 0–5 °C (test build, 8.6, widens it); must be < minSet. Stored to 0.01 °C (D-86) | 1 (serial), 2 (page) |
| `highHard` | 6.0 °C | fixed range 3–10 °C (test build, 8.6, widens it); must be > maxSet. Stored to 0.01 °C (D-86) | 1 (serial), 2 (page) |
| `lvcCut` | 11.5 V | 10.0–13.0 V. Stored to 0.1 V (D-87). Edited on the System page | 1 (serial), 2 (page, System) |
| `lvcRestore` | 12.5 V | ≥ lvcCut + 0.5 V; ≤ 14.5 V (risk 19, approved 2026-10-30). Stored to 0.1 V (D-87). Edited on the System page | 1 (serial), 2 (page, System) |
| `mode` | AUTO | AUTO or MANUAL | 1 (serial), 2 (page) |
| `manualOn` | OFF | ON or OFF | 1 (serial), 2 (page) |
| `tzIndex` | Eastern (index 3) | Index into the 10.1.1 zone table, 0–7 (`kTzIndexMax`). Index meanings changed at D-94, so reselect after flashing | 1 (serial), 2 (page) |
| `tempOffset` | 0.0 °C | −3.0 to +3.0 °C, stored to 0.01 °C (rounded on Apply, D-86). Page: typed box. Serial: same rounding | 1 (serial), 2 (page) |

Validation runs on load and on every save. Any violation is rejected on save, and on load the item falls back to its default with a boot warning.

Energy totals are stored separately in NVS with the 10-minute flush (Phase 3, decided Q5), under key `energy` as one text record. A reset is saved at once. Up to 10 minutes of energy can be lost on power loss.

### 8.2 Temperature offset (new, from requirements section 11)

Section 11 asks for a calibration offset. Decided (Q3): the offset is applied once to the raw reading. Only the corrected value is used for control, display, alarms and the log. Raw values are not stored or logged. This is a calibration, and the same rule applies to the 12 V and current calibrations (8.5).

### 8.3 Factory reset

Requirement: reset to AUTO with default max and min, via the captive portal, with confirmation.

Triggers (decided, review point 8: web and serial, each with confirmation):
- Web: a "Factory reset" button on the Factory reset page (Phase 2). A confirmation dialog must be accepted before the reset runs.
- Serial: `factory-reset` (Phase 1). The command prints the list of what will change and asks for `RESET` to be typed to confirm. Any other input cancels.

Decided (Q4): all settings in 8.1 return to firmware defaults. This includes hard limits (1 °C and 6 °C), LVC cut-off and restore (11.5 V and 12.5 V), temperature offset (0.0 °C) and time zone. The confirmation step must state this. The reset does not clear the energy totals or the 48 h log, and does not change the DS3231 clock time. The calibration constants in 8.5 are kept (decided): they describe this board's hardware and are not preferences. The reset restores defaults in one NVS write, and reboots.

### 8.4 Phase 1 interface for settings

Phase 1 has no web UI, but the requirement is "adjustable settings persist after power down." Proposed: a serial command line (`get`, `set <key> <value>`, `save`, `defaults`) in Phase 1. Phase 2 replaces it with the web pages. This is what lets Phase 1 prove persistence on the bench.

### 8.5 Calibration (new, requirements review point 13)

The nominal divider ratios in section 1 are nominal resistor values. The actual ratios differ slightly, and the ACS712 is a clone with an offset of about 2525 mV, not 2500 mV. Each measured channel therefore gets a linear correction:

`corrected = gain × nominal + offset`

| Channel | Nominal | Calibrated by |
|---|---|---|
| 12 V | divider ratio 11 applied to the ADC voltage | two multimeter readings at different voltages |
| Current | (mV − 2500) / 185 mV/A, with the ACS712 nominal values. Measures total project current (D-66). | two points: 0 A (load OFF) and a known load (12 V bulb), with the DMM in series in the same feed |
| Temperature | DS18B20 reading | the single offset in 8.1 (`tempOffset`) |

- Defaults: gain 1.0, offset 0.
- Procedure: a serial command takes the multimeter reading at each point. The firmware computes gain and offset from the two points, shows the result, and saves it to NVS only on confirmation.
- A serial `cal` command shows the stored constants and the raw readings.
- The corrected value is the only value used and logged (8.2).
- Calibration is Phase 1 (serial), because the bench tests need it first.

### 8.6 Test build (bench only, requirements review point 12)

A compile-time `TEST_BUILD` flag in Globals (decided):
- Widened ranges for the setpoints and hard limits (numbers in Globals), so the cooler can be tested with the DS18B20 near ambient. For example, a low hard limit down to −10 °C and a high hard limit up to 40 °C.
- Serial `wdt-hang`: stops feeding the hardware watchdog so the reset path can be tested (Q-T3). Test build only.
- Serial `lvc-sim <volts>`: replaces the 12 V value used only for the low-voltage lockout comparison. The serial status shows `SIM`, and the log flag in bit 12 (section 9.1) is set during the simulation.
- The LVC simulation and widened ranges are excluded from release builds by the preprocessor. A test build must not be used as a field image. Its version string contains `TEST`, and the OTA check in section 16 must refuse such images (proposed).
- Release limits in section 8.1 apply unchanged to the release build.

---

---

## 9. Data logging (Phase 4)

### 9.1 What is logged

Minute averages, one record per minute, five channels (requirement section 14):
- temperature (corrected)
- 12 V voltage (corrected)
- load current (corrected)
- power (V × I)
- cooling output: seconds ON within the minute (0–60, one byte). Bit 0 of the flags records the output state at the minute close. Cycle counts (section 9.5) use this bit.

The two fields are independent. On-seconds counts all ON time in the minute, whatever the state at the close, and bit 0 records only the state at the close (the minute's end). Examples for records labelled by their start time: ON 00:00:10 to 00:00:50 gives on-seconds = 40 and bit 0 = 0 in the 00:00 record. ON 00:00:10 to 00:01:50 gives on-seconds = 50 and bit 0 = 1 in the 00:00 record (ON at its close, 00:01:00), and on-seconds = 50 and bit 0 = 0 in the 00:01 record (OFF at its close, 00:02:00). Resolution is 1 s, limited by the 1 s control task. Sub-second timing is not captured. Averages are rounded to the nearest unit, with halves rounded away from zero (D-110).
Each record stores a 2-byte flags field. A flag is set if its condition was true at any second in the minute:

| Bit | Flag |
|---|---|
| 0 | output ON at minute close |
| 1 | record incomplete: fewer than 60 s accumulated (power applied mid-minute, or a short minute is flushed early). Any short minute sets it (D-110). |
| 2 | device reset during the minute (watchdog or brownout) |
| 3 | clock invalid |
| 4 | temperature sensor fault |
| 5 | 12 V sensor fault |
| 6 | low-voltage lockout active |
| 7 | low temperature alarm |
| 8 | high temperature alarm |
| 9 | failure to cool alarm |
| 10 | current out of range |
| 11 | boot warning |
| 12 | test build (SIM) active (section 8.6) |
| 13–15 | reserved |

The alarm bits 7 to 11 are the alarm conditions in section 7. Together they give the complete list. The flags fit in 12 of the 16 bits, so one 2-byte field is enough. This list is a proposal pending approval.

### 9.2 Storage: flash, not RAM (corrects A9)

The earlier estimate kept 48 h in RAM (about 29 KB). This design stores the log in flash instead. RAM holds only the current minute and one 10-minute batch, under 1 KB. Reason: the board has 320 KB RAM, but flash survives a reset and the RAM figure leaves no margin for the web server.

Batch length (10 minutes, decided, D-38 and review point 10). The loss window is the batch length whether the batch is kept in RAM or flash, so the choice is about write count and the cost of RAM:

| Option | Writes per day | Most lost on power cut | Notes |
|---|---|---|---|
| Keep in RAM only | 0 | the whole day's data since the last save | lost on any reset, not only power loss |
| Append every minute | 1440 | 1 minute | highest flash wear |
| 15-minute batches | 96 | 15 minutes | fewest writes |
| 10-minute batches (chosen) | 144 | 10 minutes | a compromise. A RAM batch of 10 records is about 110 bytes, so RAM cost is negligible |

Storage: LittleFS partition, two files used alternately, each covering 24 hours:
- File A and file B. Writes go to the current file. When the current file reaches 24 h (1440 minutes), the other file is erased and becomes the new current file.
- The retained window is therefore between 24 h and 48 h.
- The two files together use about 35 KB at most. The partition is sized in the build step (about 256 KB).

### 9.3 Record format (version 1)

Batch (appended every 10 minutes; batch length decided, review point 10):

| Field | Bytes | Notes |
|---|---|---|
| magic `'C','L'` | 2 | |
| version | 1 | 1. Version 1 has five channels. A sixth channel (ambient sensor, D-20) needs version 2, which also sets the new sample layout (D-108). |
| first minute epoch (UTC, uint32) | 4 | |
| sample count | 1 | 1–10 |
| samples × N | 11 each | flags (2, bit list in 9.1, bit 0 = output ON at minute close), temp int16 0.01 °C (2), volts uint16 mV (2), current int16 mA (2), power uint16 0.1 W (2), cooling on-seconds uint8 0–60 (1) |
| CRC16 | 2 | CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over all bytes of the batch before the CRC (D-109) |

Batch size is 8 + 10 × 11 + 2 = 120 bytes (header 8 bytes: magic, version, epoch, sample count). A day is 144 batches, about 17.3 KB.
The five channels of version 1 match the five quantities in 9.1 (temperature, 12 V, current, power, cooling).

### 9.4 Power loss

- Each batch is a single append with its own CRC. On boot, the last batch with a bad CRC is ignored, and the file is cut back to the last good batch.
- At most one unflushed batch is lost on total power loss, so up to 10 minutes of records. Per-minute writes would lose at most 1 minute, at 10 times the write rate (1440 against 144 a day), the trade-off in 9.2.
- LittleFS handles wear leveling. At 144 appends per day this is far below flash endurance (not verified here, to check in the risk review).

### 9.5 Graph and CSV (Phase 4)

- Trend page: see 11.7 (proposed 2026-11-12, D-103). Up to two series, each on its own autoscaled axis. Horizontal axis is time. Display points are 5-minute averages (D-104), decimated from the minute records.
- Plotting: hand-written canvas, drawn in the browser from a JSON array of points. No CDN (no internet on the captive portal).
- Summary (D-105): for Today and Yesterday (local calendar days, as in section 10). Each shows on-time percentage (sum of on-seconds ÷ (minutes × 60)), cycles per day (minute closes where the output goes OFF to ON; an ON period that starts and ends inside one clock minute is not counted, although its seconds appear in on-seconds; cycles spanning a minute close are counted, and the summary can report zero for a day of very short cycles), and min and max temperature. Today is partial until midnight and is labelled as such.
- Summary source (D-125): the Today and Yesterday values are kept as running accumulators in RAM (on-seconds, minutes, cycles, min and max temperature, plus the last minute's output state for cycle detection across minute and midnight boundaries). They are updated as each minute closes. At boot, one flash scan rebuilds them, and so does a change of time zone. They are not computed from flash on request. The accumulators must give the same result as the flash-based `summarize` for the same minutes (checked by native tests).
- Trend source (D-125): the trend is drawn from a RAM ring of 5-minute display points covering the retained 48 h (about 576 points, D-104). It is filled at boot from the same flash scan and extended as each 5-minute bucket closes. Trend and summary requests read only RAM and do not flush or scan flash.
- CSV (D-106): header row, then one row per minute record. Timestamp column is local time in ISO 8601 (`YYYY-MM-DD HH:MM`, running zone, per section 10.1). The other columns are the flash record fields in engineering units (flags, temperature, volts, current, power, on-seconds). Each CSV row is a unique minute record and is not batched. The CSV is read from the LittleFS files in chunks, and the whole file is never loaded into RAM. The response is sent in one pass with no byte count first (D-125). The watchdog is fed between chunks. The server is busy for the whole download (D-125), so the control tick and minute logging do not run until it ends. Downloads are not expected to be frequent.
- Before a CSV request is served, the pending partial batch is written to flash (D-38). Only a sudden power cut can then lose data. Trend and summary requests do not flush (D-125).

---

## 10. Energy (Phase 3)

- Measured source: the total 12 V project feed (ACS712), including fan and electronics (A28).
- Actual energy: accumulate `P × dt` once per second, using the latest 250 ms averaged ADC readings, in Wh, in pure `Energy` code (A32).
- Days: today and yesterday are local calendar days. The local date comes from the UTC clock converted with the time zone rules in 10.1 (proposed, supersedes the DS3231-local-date rule in D-92). While the clock, the 12 V reading or the current reading is not valid, totals pause and the UI shows a warning (A29, D-92). A 23 h or 25 h local day (DST change) is still one local day and nothing is cleared.
- Theoretical no-control energy: the mean measured ON power × elapsed time, meaning the cooler running continuously at its average ON power (A19, Q6). Each period (today, yesterday, continuous) uses the mean of its own ON samples, so a period's No control is never held up by earlier periods (D-151). Until a period has a measured ON sample, the lifetime mean is used, and until the first ON sample ever, a nominal 55 W (config constant, D-152). The original 45.6 W (3.8 A × 12 V, A30) was a pre-build estimate; the measured ON power in situ is about 55 W (4.5 A × 12.3 V). The Energy page shows No control as max(No control, Actual), a comparison floor (D-151); the stored total is not floored.
- Display: tabular, with Wh below 1 kWh and kWh at 1 kWh and above (A31), one decimal place in both units. Numeric columns align on the decimal point (whole part right-aligned, fraction and unit in their own cell). See 11.6.
- Concept origin: the Today / Yesterday / Continuous meters follow the Tasmota energy meters. The theoretical no-control energy is the user's own concept, with no external reference.
- Resets: today, yesterday, continuous. Each with confirmation. A reset clears both the actual and the theoretical totals for that period (requirements section 14).
- Persistence: with the 10-minute flush (decided, Q5, A18). A power cut loses at most 10 minutes (N3-07).

### 10.1 Time base and time zones (approved 2026-11-05, D-93)

Why: the DS3231 holds local wall-clock time, so a DST change repeats or skips an hour. Logs, energy days and the sync button all need one unambiguous time.

- **Storage:** the DS3231 holds UTC. All logged times and energy timestamps are UTC.
- **Display and day boundaries:** local time = UTC + the zone's offset for that instant. Local midnight is used for energy days.
- **Entry:** the user types local time. The firmware converts it to UTC using the selected zone and writes the DS3231. The DS3231 is set to UTC once, after the flash, by the sync button (10.1.4).
- **Ambiguous and missing local times:** on the fall-back repeat, the first occurrence is used. A time in the spring-forward gap is rejected with a message, so the user re-enters it.
- **Zone naming (user decision):** the name encodes the abbreviation and the offset from UTC in hours. `MST7MDT` is a pair of names with a standard offset of 7 h and a DST rule. `CST6` is Central standard time, a fixed offset of 6 h, no DST. `CDT5` is Central daylight time all year, a fixed UTC-5 offset, so the name carries the offset and no seasonal change.
- **Rules are data:** each zone is one row in a table: label, POSIX TZ string (for example `EST5EDT,M3.2.0,M11.1.0`, or `CST6` for fixed). Adding or changing a zone is a table edit with no logic change. The table lives in a pure `lib/TimeZone` module with native tests.

#### 10.1.1 Zone table (user's list; rules may need correction, the structure does not)

| Index | Label | POSIX string | Type |
|---|---|---|---|
| 0 | UTC | `UTC0` | fixed |
| 1 | Newfoundland | `NST3:30NDT2:30,M3.2.0,M11.1.0` | DST |
| 2 | Atlantic | `AST4ADT,M3.2.0,M11.1.0` | DST |
| 3 | Eastern | `EST5EDT,M3.2.0,M11.1.0` | DST |
| 4 | Central, Manitoba and NW Ontario (year-round CDT, UTC-5) | `CDT5` | fixed |
| 5 | Central, Saskatchewan (CST, UTC-6) | `CST6` | fixed |
| 6 | Mountain, Alberta and NWT (year-round MDT, UTC-6) | `MDT6` | fixed |
| 7 | Pacific, BC and Yukon (year-round MDT, UTC-7) | `MDT7` | fixed |

Notes:
- The index order changes the default index (`kTzIndexDefault`), so keep it stable once in NVS. New zones are appended.
- Fixed zones have no DST. The POSIX form is required to give the offset.
- Seasonal Mountain and Pacific (`MST7MDT`, `PST8PDT`) are not in the list. Adding them is a table edit.

#### 10.1.2 Conversion (pure, native-tested)

- `localToUtc(localFields, zone, utc)`: returns kGap for the spring-forward gap, and takes the first occurrence (kRepeated) on fall-back.
- `utcToLocal(epoch, zone)`: returns local fields and the DST flag.
- `localDayIndex(utc, zone)`: local calendar day for a UTC instant, used for energy days. A 23 h or 25 h day is still one day.
- `load(index)` / `parse(posix)`: the table row as a parsed rule. A rule that does not parse gives UTC with `valid = false`.
- Rules are checked with the native tests (N3-11 onward) for both transitions in a DST zone, a fixed zone, and the Newfoundland half-hour.

#### 10.1.3 Entry points that change

- Clock page (`/clock`), `/clock/set`, and the serial clock set: the user types local time in the saved zone, the firmware converts to UTC on write. A gap time is rejected.
- Clock page, `/status` and the serial `clock` and status line: show local time, converted from the UTC DS3231 value.
- Energy day index: the local day from the UTC epoch through `localDayIndex`.
- Log records (phase 4): store UTC epoch seconds.

#### 10.1.4 iPhone sync button (approved)

- The clock page gets **Sync from this device**. The browser sends its current time as a UTC epoch (JavaScript `Date.now()/1000`) to `POST /clock/sync`, and the firmware sets the DS3231 to it. No conversion is needed, since the device clock is already UTC.
- It writes the DS3231 and saves the selected time zone (D-96, section 11.5). The zone is saved only after the clock write, and only if every field is valid.
- Reject a value before 2024-01-01 UTC or at or after 2100-01-01 UTC (`cfg::kClockSyncMinUnix` and `cfg::kClockSyncMaxUnix`).
- Used once after flashing to set the UTC clock, and after any power or RTC fault.

#### 10.1.5 Adding or correcting a zone (maintenance procedure)

Where: the table is one array in `lib/TimeZone` (the `kZones` list). The number of zones is taken from the array size, so no other constant needs changing. The portal select and the serial list read the same array.

Rule syntax (POSIX TZ, as used by the matrix clock and newlib `setenv("TZ")`):
- The offset is the time to add to local time to get UTC, so the sign is inverted. `EST5` means UTC-5. `NST3:30` means UTC-3:30.
- Names are 3 or more letters. The abbreviation is shown on the clock page. It has no effect on the offset.
- A fixed zone has no DST part: `CST6`, `MDT7`. Do not add a DST name to a fixed zone.
- A DST zone is `STDoffsetDST[offset],start,end`. Start and end use `Mm.w.d`: month, week (1 to 5, 5 is the last), weekday (0 is Sunday). Example: `M3.2.0` is the second Sunday of March, `M11.1.0` is the first Sunday of November.
- The change time is 02:00 local by default. Other times are written with `/hh[:mm]` after the rule. Use this only when a zone's notice gives a different time.
- Julian-day forms (`Jn`, `n`) are not accepted. The parser rejects them.

Adding a zone:
1. Verify the rule against an authoritative source (government notice, or IANA tzdata). Record the source in the decision log.
2. Append the new row to the end of `kZones`. Never insert or reorder, because `tzIndex` is stored in NVS by position.
3. Add native tests (section 3.1 N3-11 to N3-22 style): a winter date, a summer date and, for a DST zone, one date either side of each change.
4. Update the table in 10.1.1 and add a decision log entry.
5. Build `lolin_esp32s2_mini` and run the native suite with zero project warnings.
6. Bench: select the zone on the clock page, confirm the displayed local time offset, and confirm the DS3231 (UTC) is unchanged.

Correcting a zone:
1. Change only the rule string in that row. The index does not change, so saved settings keep pointing at the same place.
2. Add or update the native test expectations for that zone.
3. Log the old rule, the new rule, the source, and the effect (for example, "from the next change date").
4. A correction does not change stored times. Logged UTC times are unchanged. Only displayed local time changes.

Retiring a zone: do not delete the row. Keep it and mark its label as "(retired)". Retired rows stay in the table so stored indexes still resolve. Hide retired rows from the select only if the user asks.

Reporting a change in the law: a DST change does not need a firmware change if the rule string already covers it. Otherwise follow the correcting steps. The user supplies the source and date; the firmware does not fetch rules.

#### 10.1.6 Risks (new)

| # | Risk | Mitigation |
|---|---|---|
| T1 | Wrong zone rules or a new Canadian change | Rules are data, one row each. Verify against the current source before each release. Zone index is stable once in NVS. |
| T2 | Local entry in the gap or on the repeat hour | Gap rejected with a message. Repeat uses the first occurrence and is stated on the page. |
| T3 | Old local-time DS3231 value kept after the change | One-time re-set via **Sync from this device** after flashing (10.1.4). The Clock page and serial show local time, so a wrong value is visible at once. |
| T4 | Energy day on a 23 h or 25 h day | Day index from the converted local date. Totals are not cleared at the change. Tested natively (N3-03, N3-17, N3-18). |
| T5 | Wrong rule added or a rule typo | Native tests per zone (step 3 of 10.1.5) and a bench check of the displayed offset. A bad rule string is rejected by the parser (N3-19), and the firmware keeps UTC and shows a warning. |

---

## 11. Web and captive portal (Phase 2)

### 11.1 Access point

- Starts when the AP button is pressed (interrupt sets a flag, debounced in the loop). Yellow LED on while open.
- Stays open for 3 min (`kApWaitClientMs`) waiting for the first client (raised from 30 s so the PIN can be entered on a slow connect). If no client connects, the AP closes and the LED goes off.
- Once a client connects, the AP stays open while in use. It closes after the inactivity timeout with no user action (section 11.4), as in the matrix clock's `AP_Config_Portal` (`kInactivityMs`). Background status polls do not count as activity, so an idle open page still times out. Decided (Q1, revised 2026-10-30 after device test).
- When the last connected client leaves (for example, the phone locks or switches to home Wi-Fi), the AP closes and the LED goes off. Login is cleared (D-98). A client that joins again must press the AP button, then log in.
- Login: the matrix clock shows a random 4-digit PIN on its LED display. This device has no display, so a random PIN could not be shown. **(pending Q2)** Proposed: a fixed PIN and a WPA2 AP passphrase, both stored in the git-ignored `secrets.h`. The committed `secrets_template.h` has dummy values. Decided (Q2): WPA2 plus fixed PIN.
- Session expiry closes the AP, as in the reference project.
- Known limitation (D-128): Windows 11 with a wired connection that has internet opens its own msn.com page instead of the portal. Unplug Ethernet, or open `http://192.168.4.1`. Phones are unaffected.

### 11.2 Pages

| Page | Phase | Content |
|---|---|---|
| Login | 2 | PIN entry |
| Main | 2 | 270 degree gauge (enhancement 002, D-154, revised D-155): black pointer for the live temperature (one decimal in the centre, "Cooler Temperature" title above), coloured pointers for minSet, maxSet, lowHard and highHard, each with a boxed one-decimal label beside it (no limit table); 12 V, current, power, cooling state, mode and manualOn, clock, **expandable alarm list** (11.3); Menu button only. Polls `/status` every 2 s |
| Menu | 2 | links to the settings pages, Energy, Trend, System and Maintenance; Save & Exit and Cancel & Exit are disabled unless there are pending changes, otherwise plain Exit is enabled (11.4). Built so new entries can be added later |
| System | 2 | health line (`GAP=`, RAM since boot); lvcCut, lvcRestore and AP timeout (minutes, default 60); Apply, Reboot (with confirmation), Factory Reset and Menu buttons |
| Temperature settings | 2 | min and max setpoints, mode, manual ON/OFF, temperature offset, hard limits, LVC cut-off and restore; Apply and Menu buttons (11.4, 11.5) |
| Clock settings | 2 | time zone, date and time; Sync from this device, Set Clock and Menu buttons (11.5) |
| Energy | 3 | today, yesterday, continuous: actual vs no-control, difference, resets with confirmation |
| Graph | 4 | section 9.5 |
| Log download | 4 | CSV |
| Maintenance | 5 | version, active slot and last update result (verified or rolled back); file picker, size and target slot, 12 V pre-check; Choose file, Update with confirmation, progress and result; Menu only, no plain Exit (16.10, D-129, D-130). Linked from Menu |
| Factory reset | 2 | reached from the System page; a warning page, then a second cautionary confirm, then reset, all settings (8.3, 11.5) |

Pages are generated from fixed buffers. The portal does not build large Strings.

Layout decided (2026-10-29) and approved by the user for the main page (2026-11-02). The user prefers the simple matrix clock style. Main page: the data above, an expandable alarm list, and a Menu button only (corrected 2026-11-15). Menu page: links to the settings pages and System, extensible for future pages. System page: health line (`GAP=`), LVC cut-off and restore (0.1 V, Apply, D-87), Reboot (with confirmation), Factory Reset and Menu buttons (corrected 2026-11-15). Settings pages: an Apply button and a Menu button on each page, validated, applied to the running controller only (11.4, 11.5). PIN asked once per AP session. Temperature offset on the Temperature page (Q3). Delivery in two stages: Stage 1 is AP, login, Menu, Main and System. Stage 2 is Temperature, Clock and Factory reset. The Phase 4 trend page is specified in 11.7 (proposed 2026-11-12, pending approval). The JSON status endpoint (11.3) fields are fixed by this layout.

### 11.3 Alarm list on the main page (proposed, pending approval)

- The list shows every active alarm, one line each, in the same priority order as the red LED code cycle (section 7). It includes the boot warnings from section 4.
- Each line shows the alarm name and its blink code, for example "1 · Temperature sensor fault".
- With no active alarms, the list shows the single line **"No Alarm"**.
- The list is built from the same alarm set that drives the LED, so the page and the LED cannot disagree.
- Refresh: the main page polls a small JSON status endpoint every 2 s while open. Live values and the alarm list both come from that endpoint. The endpoint is rebuilt from fixed buffers, like the pages.
- The alarm list is read-only. Clearing happens by the alarm conditions clearing (section 7), not from the page.

### 11.4 Save and exit scheme (decided 2026-10-30, follows the matrix clock)

- Settings pages (Temperature, System) have an **Apply** button and a **Menu** button. Apply validates the values and changes the running controller only. Nothing is written to NVS. Menu returns to the Menu page and neither applies nor discards. The page says "applied, use Save & Exit to keep them". The Clock page has no Apply; its Sync and Set Clock buttons write the DS3231 and save the zone at once (11.5, D-96).
- The running settings are compared with the NVS copy. A counter of changed settings drives the "unsaved changes" message. Stage 1 has no settings, so the count is 0.
- **Save & Exit** and **Cancel & Exit** appear on Menu. They are disabled unless there are pending changes; otherwise plain **Exit** is enabled on Menu (user, 2026-11-15, D-131). Plain **Exit** is not used on Main or System (corrected 2026-11-15; D-77 originally placed it there). Confirm pages have a **Back** button (not Cancel) that returns to the page of origin. Login Cancel stays a plain close with no save.
- Save & Exit and Cancel & Exit both open the shared confirm page (the D-77 confirm page, styled as in D-78). The reason is passed to it as a query parameter, `reason=save` or `reason=cancel`.
  - Save & Exit confirm: "Save N changes and exit?" with the count N, then Confirm and Cancel.
  - Cancel & Exit confirm: "Discard N unsaved changes and exit?" with the count N, then Confirm and Cancel.
- Confirm (POST `/exit` with the same reason) runs the action and closes the AP:
  - save: write NVS, then close.
  - cancel: reload settings from NVS, then close.
- Cancel on the confirm page returns to the page the user came from (Main or Menu). Changes stay pending.
- Inactivity timeout closes the AP with pending changes **discarded** (reload from NVS). It does not save. The timeout is 60 minutes by default (`cfg::kApTimeoutDefaultMin`), set on the System page in minutes (1 to 240, `cfg::kApTimeoutMinMin` to `cfg::kApTimeoutMaxMin`), saved in NVS as `apTimeoutMin`, and counted from the last user request with polls excluded. A change applies from the next AP opening (D-96).
- Losing the last client closes the AP the same way, with pending changes discarded (D-98).
- The NVS write happens only on a confirmed Save & Exit.

---

### 11.5 Stage 2 pages (approved 2026-10-30)

**Temperature settings.** Fields: `minSet`, `maxSet`, `lowHard`, `highHard`, `mode`, `manualOn`, `tempOffset` (8.1). Apply checks every rule in 8.1. If any rule fails, the whole Apply is rejected, the message names the field, and nothing changes. The page shows the live raw and corrected temperature above the offset field (8.2). Temperature boxes are typed, not steppers (D-85, D-86). A box rounds to 0.01 °C when the field is committed (iOS Done or check mark) and again on Apply.
- Hard limits are editable on the web (user, 2026-10-30), inside the fixed release ranges in 8.1. Loosening a hard limit is a safety risk, so it goes to the risk review (section 15) before the build.
- `lvcCut` and `lvcRestore` are battery voltages, not temperatures. They are on the **System** page, with one decimal (0.1 V, D-87), and use the same Apply and Save & Exit flow.
- Apply takes effect on the next control cycle. A changed hard limit or LVC on a running cooler is applied at once.

**Clock settings.** Layout as the matrix clock's "Date & Time" page (`MatrixClock_Config.cpp`, page id `datetime`; user: same design, return to Menu). The page has:
- **Time Zone** select, set to the current `tzIndex` (`kTimezoneTable`, Canadian zones).
- **Date / Time (local)** datetime-local box, pre-filled with the current local time (YYYY-MM-DDTHH:MM). Pressing it opens the phone's date and time picker.
- **Reset to controller time** (reloads the page from the controller's current time zone and time; discards unapplied edits), **Sync from this device**, **Set Clock** and **Menu** buttons. The user asked for Apply and Menu in place of the matrix clock's Check button, and Apply has since been removed (D-96). The iOS checkmark on the date picker only confirms the picker; it is not a page button.
- **Set Clock** is disabled until the date/time box is edited. Once enabled it stays enabled if the time zone is changed afterwards; the typed digits are then written in the zone selected at the time of the press. Changing the time zone alone does nothing.
- The main page clock row shows the local time followed by the zone name in effect (EST or EDT for Eastern, from the POSIX rule). A separate zone row is not shown.
- A one-line note: "Times are local, in the selected time zone. The DS3231 keeps UTC. Sync from this device sets the clock and saves the time zone. Set Clock is enabled once you edit the date/time, and it sets the clock and saves the time zone. Changing the zone alone saves nothing."

**Clock save model (D-96, approved by the user in the Phase 3 bench session).** There is one save path for the clock and the zone, and it does not use Apply or Save & Exit. Sync and Set Clock both write the DS3231 and save the selected zone to NVS at once.
- **Sync from this device** (`/clock/sync`): sets the DS3231 to the browser's UTC time and saves the selected zone.
- **Set Clock** (`/clock/set`): sets the DS3231 to the typed local time, read in the selected zone, and saves the selected zone. The box must have been edited first.
- Both handlers validate every field first (time zone, date/time, device time, gap times, DS3231 present). If any check fails, neither the clock nor the zone is written. The zone is saved only after the DS3231 write.
- The zone is saved from the saved settings, so unsaved edits on other pages are not written and Cancel still discards them. The live copies then follow the saved zone, and any waiting staged candidate takes the new zone.
- The five cases: zone then Sync saves both; zone then clock edit then Set Clock saves both (the typed time is read in the new zone); Sync alone saves both; clock edit then Set Clock saves both; zone then Set Clock saves the zone and writes the typed time in the new zone.
- `/clock/apply` is removed. The time zone no longer goes through Apply or Save & Exit.

The matrix clock stages the date/time when the field is posted and sets the DS3231 (and the system time) in the same submit. Here the DS3231 is set only by **Sync from this device** or **Set Clock**, and both also save the zone (D-96). The clock is a hardware action, so it is not staged.

Note: the iOS date picker's own Reset returns the field to the value it had when the picker opened, not to the current time. It is not the page's Reset button.

Future enhancement (not scheduled, user request 2026-11-02): add a button to the Clock page that sets the DS3231 to the current device (phone) time, without typing a value.

**Factory reset.** Reached from the System page (11.2).
1. The Factory reset page lists each setting in 8.3 as **current → default** (for example `Max setpoint 6.0 °C → 5.0 °C`; unchanged items are marked "unchanged"). The defaults come from the same constants the reset uses, so the list cannot drift. It also lists what is kept (energy totals, the log, the DS3231 time and the calibration constants). It has one button, **Factory reset**, and a Back button to System.
2. The button opens a cautionary confirm page (user request). The page is red, says the reset cannot be undone, and repeats the same current → default list, so the user sees the exact changes before confirming. It has **Reset to defaults** (POST) and **Back**. Back returns to System and runs nothing.
3. Reset to defaults runs the reset in one NVS write (8.3), then reboots and shows a result page, as for Reboot.
- The confirm page also requires the word `RESET` to be typed (Q9, approved 2026-10-30, as the serial command does).

---

### 11.6 Energy page (Phase 3, approved by user)

Tabular, like the other pages. Rows are the three totals, the columns are actual, no-control and the difference. Units follow A31 (Wh below 1 kWh, kWh at 1 kWh and above). Each row has its own reset button, which opens a confirm page (the same pattern as factory reset, 11.2). Menu and Exit buttons as on the other pages.

```
Energy                                              [Menu]   [Exit]

 Clock warning: "Clock not set. Totals paused."   (only when invalid)

 Period       Actual     No control    Saved    Reset
 ----------   --------   ----------    -----    -----------
 Today        1.23 kWh   2.10 kWh      0.87 kWh [Reset today]
 Yesterday    0.95 kWh   1.80 kWh      0.85 kWh [Reset yesterday]
 Continuous   18.4 kWh   31.2 kWh      12.8 kWh [Reset continuous]
```

- Actual: the measured total from the 12 V feed (A28).
- No control: the theoretical total (A19, A30).
- Saved: no control minus actual. The label is a proposal; the user may prefer "Difference".
- Reset confirm page: names the period, states that the actual and no-control totals for that period are cleared and cannot be undone, then Yes and No.
- Live refresh: the page body polls `/energy/rows` every 2 s and replaces only the table fragment. The poll requires login but does not count as AP activity, so the 10 min idle timer still runs.
- Reset stamps: each period row shows "since YYYY-MM-DD HH:MM ZONE" (or "not set") under its name, in the running time zone. Today and Yesterday take the automatic midnight rollover time (Yesterday = the rollover, Today = the rollover). A manual reset stamps only its own period. Continuous shows its reset time.
- Unit and decimal: one decimal place. Wh below 999.95, kWh from there.

### 11.7 Phase 4 trend page (approved by user 2026-11-12, D-103 to D-107)

Modelled on the Victron BMV-712 Trends screen (`docs/Victron - Trend Display.jpg`). Matched in the portal: blue and orange series colours, bordered selectors, edge-coloured axis labels, light grid on a white plot area, magnifier zoom icons (inline SVG) with a span label, and a Latest control in place of play and pause. The portal is a plain web page, so pixel-level matching is not promised.

- Header: the same card and title bar as the Energy page (design 11.6). Blue title bar (`#1fa3ec`) reading "Cooler Trend".
- Two selectors at the top, left (blue) and right (orange). Each lists None, Temperature (°C), 12 V (V), Current (A) and Power (W). Default: left Temperature, right None.
- Each active series has its own vertical axis, labelled at the edge in its colour. Each axis autoscales to the min and max of the visible data, with a 5% margin, and is recalculated for every view (zoom, span or slider change). No fixed ranges. Each channel has a minimum span (temperature 0.5 °C, volts 0.2 V, current 0.1 A, power 1 W), so a flat trace is not stretched to noise. Label decimals follow the span: two when under 1 unit, one when under 10, otherwise none.
- Horizontal axis is time, with a tick every zoom step and the time label at the edge.
- Zoom presets: 1 h, 3 h, 6 h, 12 h, 24 h, 48 h. Zoom in and zoom out buttons step through them. The button label shows the current span.
- Pan: a scroll handle below the chart and drag or swipe on the chart. Panning is limited to the retained window (24–48 h).
- Latest button: jumps to the newest data and follows it as new points arrive (D-104 follow). Panning away stops the follow. Latest turns it back on.
- Display points: 5-minute averages (D-104), decimated from minute records. At 1 h zoom there are 12 points per series.
- Data source: the page requests `/trend/data?ch1=&ch2=&span=&to=` as JSON (D-116, D-118). `span` is the window in seconds (one of the zoom presets). `to` is the window end in whole Unix seconds (the page rounds it, since the server accepts digits only), where 0 or a future time means now. The response is `{"now","o","s1","s2","p":[[t,v1,v2],...]}`, where `o` is the local UTC offset in seconds and `p` has null for an unset channel. Points come from the RAM trend ring (9.5, D-125). The request does not flush the log or scan flash, so it stays fast. Requests use login. A user pan, zoom, span, channel or Latest request sends `u=1` and counts as AP activity (D-122). The 30 s auto-refresh does not, so an idle page still times out (11.4). The response is chunked. A clock that is not valid returns 503 (D-118).
- Default span on page open: 6 h (D-119).
- Summary block below the chart: Today and Yesterday (D-105, design 9.5). The chart's zoom and pan do not change it. Values come from the RAM accumulators (D-125). It is on the trend page, not a separate screen.
- Access: the Menu page gets a **Trend** button (blue, like its Energy button). The trend page is at `/trend`.
- Bottom row: **Download CSV** and **Menu** buttons. Menu is grey, as on the Energy page, and returns to `/menu`.
- Download CSV: the browser requests `/log.csv`, sent as `text/csv` with `Content-Disposition: attachment; filename="cooler-log.csv"`. It is sent chunked, with no up-front byte count (D-125). The server flushes the partial batch first (D-38), then reads the flash files in chunks, feeding the watchdog between chunks. The download holds the web server until it finishes, so the control loop and minute logging pause for its duration (not yet accepted by user, D-125). On iOS the saved file has no `.csv` extension and the captive-portal sheet cannot download (D-124). The trend page stays open. The phone saves the file. Return with Menu or the browser back button. Whether iOS saves or previews the file is to be checked on the iPhone (B4-06).
- Phase 4 is coded only after the risk review and test plan are updated and this design is approved (CLAUDE rule 1).




Batch of 8 (CLAUDE rule 2). Proposed default is in brackets.

| Q | Topic | Question |
|---|---|---|
| Q1 | AP timeout | After the first client connects, close the AP after 5 min of inactivity (as the matrix clock does), or keep it open until the user exits? [5 min inactivity] |
| Q2 | AP login | No display for a PIN. Use a fixed 4-digit PIN plus a WPA2 passphrase, both in `secrets.h`? Or open AP with the fixed PIN only? [WPA2 + fixed PIN] |
| Q3 | Temperature offset | Add a temperature offset setting (±3.0 °C) applied to the raw reading, stored in NVS, with only the corrected value used and logged? [yes, corrected value only] |
| Q4 | Factory reset scope | Which settings reset? [answered: all settings, see 8.3] |
| Q5 | Energy totals | Should today, yesterday and continuous totals survive power loss? [answered: yes, saved every 10 min, up to 10 min lost] |
| Q6 | No-control energy | Define "theoretical energy if there was no temperature control" as mean ON power × elapsed time? [yes] |
| Q7 | Failure to cool | On a failure-to-cool alarm, force the cooler OFF, or only alarm and keep controlling? [alarm only] |
| Q8 | Alarm codes | Accept the flash table in section 7, including code 7 for an invalid 12 V reading? Code 8 (watchdog latch) priority: first in the cycle. [accept; decided 2026-10-29: code 8 first] |
| Q9 | Factory reset confirm | After the cautionary page, also require typing `RESET` (as the serial command does)? [yes, typed RESET] **Approved: yes (2026-10-30).** |

Decisions already taken and not asked again: hysteresis band and defaults (D-03, D-13), hard limit defaults and adjustability (D-12), LVC 11.5/12.5 (D-14), log in flash with batch writes (D-15), 10 sensor failures (D-16), 60 min failure to cool (D-17), heartbeat LED (D-18), Phase 4 scope (D-20).

---

## 13. Phase plan with acceptance

| Phase | Delivers | Acceptance (summary; full tests in the test plan) |
|---|---|---|
| 1 | Control, precedence, LVC with debounce, hard limits, sensor fault, alarm LED, settings in NVS with serial access, watchdog, heartbeat, serial status | Native tests pass. Bench: hysteresis cycle, forced OFF on each fault, settings survive power cut. Watchdog reset: cooler OFF in both `manualOn` states via the D-75 latch (B1-21) |
| 2 | AP, PIN, main, temperature, clock and factory-reset pages, exit and reboot | Phone reaches the portal. Settings change and persist. AP timeout behaviour matches 11.1. Main page shows "No Alarm" when clear, and lists each active alarm in LED priority order (11.3). Forcing an alarm (for example, unplugging the sensor) shows it on the page within 2 s and on the LED |
| 3 | Energy and energy page, resets | Native tests on integration and day boundaries. Bench: totals against meter |
| 4 | Minute log, graphs, summary, CSV | 24 h soak. Record count and CRCs correct. Power cut mid-batch keeps earlier batches |
| 5 | OTA firmware update over the AP, with rollback (section 16) | Good image updates and keeps settings, energy and log. Wrong or truncated image rejected. Power cut during upload boots the old firmware. Image is marked valid at the end of `setup()`; a reset before that rolls back. Sensor faults are left to alarms and manual rollback (D-135) |

Acceptance criterion from requirements section 15 (hold 4.0 ± 1.0 °C for 24 h at 25 °C ambient with 10 door openings) is run after Phase 2, when the cooler is in its enclosure.

---

## 14. Memory and flash budget

- Flash: 4 MB. Phase 1–4 needs one app slot, NVS (about 20 KB), and a LittleFS log partition (about 256 KB). Much of the remaining space is unused.
- OTA (Phase 5, required, section 16): feasible on 4 MB. Two app slots of about 1.69 MB each, plus OTA data (8 KB), NVS (20 KB), a 256 KB log partition and the boot area, come to about 3.7 MB. The log needs no RAM.
- RAM: the log needs under 1 KB at any time for buffers. Phase 4 adds a RAM trend ring of about 576 five-minute points (48 h, D-125), the running Today and Yesterday accumulators, and a trend page buffer of about 8 KB (`g_trendHtml`). Internal DRAM is the binding limit on the ESP32-S2 (about 30 KB free with the current firmware). A 3000-record minute ring was rejected at link time (`.dram0.bss` overflow by 17,392 bytes, D-125). The exact figure is taken from the build report after the change, not estimated here. Trend JSON and CSV are sent through a 1 KB buffer (`cfg::kHttpChunkBytes`, D-126), so the buffer adds 1 KB of stack per request and no heap. Build report after the change: RAM 28.9% (94,556 of 327,680 bytes).

---

## 15. Risk review (Phase 3)

Sources: ESP32-S2 Series Datasheet v1.9 (Espressif) and IRLZ44N HEXFET datasheet (Infineon). Status key: **Verified** = checked in a datasheet. **Measured** = from bench readings. **Open** = needs a measurement or a build step. Nothing here has been run on the board yet.

| # | Risk | Status | Finding | Action (owner) |
|---|---|---|---|---|
| 1 | LVC inrush dip | Measured | Dip to 11.25–11.37 V at switch-on, below the 11.5 V cut-off. The 10 s debounce (4.3) ignores it only if the voltage recovers within 10 s. | Log a start and record the dip duration (user, build). |
| 2 | Fuse margin | Fuse confirmed, accepted (D-46) | 5 A fuse, 4.15 A TEC peak: 0.85 A margin. Fuse is an integral slow-blow T5A 32 V, marked on the part and confirmed by the user. It has run in continuous-on service for years without failing. Inrush not measured: the only meter is a 20 A DMM, which can't capture a spike. | None. |
| 3 | IRLZ44N dissipation at 3.3 V gate | Measured (one unit), heatsink decision open | Measured with GPIO36 high: gate-to-source 3.228 V (3.3 V bus 3.295 V), drain-to-source 0.115 V at 3.85 A. Probes were on the nearest solder contacts, about 1 cm from the drain and source leads, DCV auto-range, 0.001 V resolution. The lead drop over 1 cm is only a few mV, so 0.115 V is an upper bound for the device. Rds(on) about 0.030 Ω, dissipation about 0.44 W. At the 4.15 A TEC peak, about 0.52 W. The datasheet max Rds(on) is 0.035 Ω at VGS 4 V, so this is within that figure. RθJC is 1.4 °C/W. The datasheet's RθJA is not listed here, so the free-air case-to-ambient path is not verified. An assumed 100 °C/W, with 40 °C ambient, gives a junction near 84 °C. The datasheet's maximum junction temperature is 175 °C (page 3). RθJC is 1.4 °C/W (page 5). The datasheet gives no junction-to-ambient value, so the heatsink decision depends on a measured temperature. For scale only, a general TO-220 free-air figure of 62 °C/W would give a rise of about 27 °C at 0.44 W. That figure is not from this datasheet. | Log the MOSFET tab temperature after a long run (user). Any hardware change needs your approval. |
| 4 | Gate default-off | Verified | GPIO36 has no internal pull-up or pull-down at reset or after reset (Table 2-1, "IE" only). The 10 kΩ pull-down is the only pull. The earlier 0.6 V estimate assumed an internal pull-up and is withdrawn. | Measure gate-to-source at power-up with no firmware driving GPIO36 (user). |
| 5 | Gate drive rail (VDD_SPI) | Verified (eFuse readout), Closed | GPIO36 is powered from VDD_SPI / VDD3P3_CPU (Table 2-1). `espefuse summary` on the board (COM6) shows VDD_SPI_FORCE = False, so the rail is set by GPIO45 at reset: low or unconnected gives 3.3 V via Rspi, high gives 1.8 V. The Lolin S2 mini schematic (v1.0.0) shows GPIO45 not connected and not brought out, and the datasheet gives it a weak pull-down. The rail is therefore 3.3 V. The gate high level is about 3.3 V, so risk 3 applies. | None for the rail. Risk 3 still needs the Vds measurement. |
| 6 | Strapping pins | Verified | Strapping pins are GPIO0, GPIO45 and GPIO46. The design uses none of them. | None. Keep GPIO0 unused. |
| 7 | GPIO33–37 and in-package flash/PSRAM | Closed (user) | Module is ESP32-S2FN4R2. esptool (COM7) reports ESP32-S2FNR2, 4 MB embedded flash, 2 MB embedded PSRAM. Table 2-14 lists GPIO33–37 only in the octal SPI columns. Flash runs on quad pins: bring-up used 33, 35 and 37 without fault. PSRAM is not enabled in `platformio.ini`, so its octal interface does not use GPIO33–37. Rule for Phase 1: keep PSRAM disabled. | None. |
| 8 | ADC accuracy and attenuation | Verified (spec), Approved (user) | Table 5-6 total error after calibration: ±13 mV at ATTEN2 (0–1200 mV), ±17 mV at ATTEN3 (0–2300 mV). Accuracy is worse above 2450 mV. 12 V sense: 12 V ÷ 11 = 1.09 V at the pin. ATTEN2 gives ±0.14 V at the battery. ATTEN3 gives ±0.19 V. Current: about 1.68 V at 0 A, 2.17 V at 4 A, 2.30 V at 5 A (the ATTEN3 edge). Approved: ATTEN2 for the 12 V channel, and a current out-of-range limit of 5.0 A (D-45). | Confirm the calibrated read API in the Phase 1 build. |
| 9 | ACS712 zero and gain | Accepted (user) | Zero about 2.525 V at 0 A. About 3.22–3.25 V at about 3.85 A (meter, 20 A range). That gives a gain of about 0.18–0.19 V/A, against the 185 mV/A nominal. Linearity is not checked, because the two points are 0 A and about 3.85 A only. The marking suggests a clone. | Two-point calibration in the firmware (D-42). A third point at about 1.75 A (12 V bulb) is optional, for calibration only (test B1-15 in [test-plan.md](./test-plan.md)). The user does not see a major risk here. |
| 10 | 12 V battery margin | Assumed (A27), confirm on boat | LVC cut-off 11.5 V. About 12.0 V with the cooler at about 4 A, with unknown state of charge. Assumed reference 12.6 V at 100% state of charge (A27). The production battery is a 240 Ah lead-acid in a boat, so bench testing cannot reproduce its internal resistance. | Confirm the margin with the first logged cycle on the boat (Phase 4). |
| 11 | Brownout threshold | Closed (margin measured) | The 5 V rail stays steady during TEC switching (user). The 5 V rail reads 5.008 V with the cooler on. The 3.3 V rail reads 3.295 V with the gate driven. The 3.3 V operating minimum is 2.7 V (datasheet). The brownout threshold value is not in the datasheet text extracted and the TRM value is not checked. The measured margin makes the exact value non-critical. | Keep the device-reset flag (bit 2) so any reset is logged. Check the TRM value only if a reset is seen (user, build). |
| 12 | LM2596 load | Measured | 5 V rail reads 5.008 V with the cooler running (user). The 3 A buck feeds the ESP32, sensors and LEDs, not the TEC. | None. |
| 13 | Flash wear and power loss (9.4) | Estimate | Batches are 120 bytes every 10 min, about 17 KB/day. Under 35 KB/day with overhead (earlier estimate). Flash endurance not checked against the flash datasheet. | Check endurance of the in-package flash (Phase 4). |
| 14 | Watchdog API | Open | Watchdog calls differ across Arduino-ESP32 versions. Pinned version is 2.0.x (D-01). | Confirm in Phase 1. |
| 15 | OTA rollback and partitions (16) | Closed | Rollback enabled in the Arduino-ESP32 2.0.x SDK config (`CONFIG_APP_ROLLBACK_ENABLE`, `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`). `partitions.csv` already matches 16.2. | Resolved in Phase 5 planning (D-129). |
| 16 | Failure to cool (Q7), no stuck-sensor detector (5) | Accepted | Design choices: alarm only, no stuck-sensor detector. | None. |
| 17 | Web-editable hard limits (Stage 2) | Open (design) | Loosening `lowHard` removes the freeze protection, and tightening it can stop the cooler from running. The web can set any value in the fixed range (lowHard 0–5 °C, highHard 3–10 °C). Validation (8.1) keeps `minSet ≥ lowHard + 1` and `maxSet ≤ highHard − 1`. | Apply rejects any out-of-range or rule-breaking value, and changes nothing. Reject non-numeric input (NaN, empty, extra text). Test each boundary in native tests (test-plan B3). |
| 18 | Temperature offset masks the low hard limit | Decided (user, 2026-10-30): option (b) | With `tempOffset = +3.0 °C`, the corrected reading is 3 °C above the real temperature. The low hard limit (`lowHard`) then trips about 3 °C later than the real temperature would require. A cooler set near 0 °C can drop to freezing before the alarm and forced OFF. A negative offset errs on the safe side. | Keep ±3.0 °C. The low hard limit check also uses the raw reading, so the cooler is forced OFF when either reading is below `lowHard`. The raw value is used only for this check and is not stored or logged (8.2). Native test: each case of corrected/raw below/above `lowHard`. |
| 19 | LVC range and setting it too low or high (Stage 2) | Decided (user, 2026-10-30) | `lvcCut` 10.0–13.0 V. A cut-off of 10.0 V lets a lead-acid battery discharge deeply before the cooler stops (battery damage, not a fire risk). A cut-off of 13.0 V stops the cooler under normal load (about 12.0–12.2 V), so it never runs. Both are user errors that fail safe (cooler OFF, or battery kept higher). | `lvcRestore` upper bound 14.5 V added to 8.1 (approved). The page shows a warning if `lvcCut` is outside 11.0–12.0 V. Apply stays allowed. |
| 20 | Settings snapshot consistency (Stage 2) | Open (design) | The web task and the control task share the settings. A half-applied set (for example `minSet` changed, `maxSet` not yet) could give a wrong band for one cycle. | Build the new set in a copy, validate it, then swap it in one step at the start of a scheduler pass. The control task reads only the active copy. No heap use in the control loop (CLAUDE rule 7). |
| 21 | Settings writes without login (Stage 2) | Open (design) | Apply, Factory reset and Clock set are POST routes. A route without the login check could change settings from outside the PIN login. | Every new route calls `requireLogin()` first, as the existing routes do. Native and device check: a POST without login is refused (test-plan B3). |
| 22 | Clock set from the web (Stage 2) | Open (design) | A bad date (before 2024, or unparsed) makes the DS3231 time invalid (5, clock fault alarm). Setting the clock backwards can give repeated timestamps in the log. | Reject years before 2024 and after 2099, and any unparsed string, as Apply rejects bad settings. Log a clock-set event with the old and new time. Accept a backwards change only with the log note. |
| 23 | Factory reset from the web (Stage 2) | Open (design) | The reset clears the hard limits, the LVC values, the offset and the time zone. A reset while the cooler runs leaves the cooler under the default limits (1 °C and 6 °C). Accidental reset. Partial NVS write on power loss. | Two-page confirm plus typed `RESET` (Q9, approved). The reset is one NVS write (8.3). Values are validated on load, and a bad value falls back to its default with a boot warning (6.2). Power loss during the write leaves the old or the new values, never a mix of invalid ones. |
| 24 | Unapplied edits lost on power cycle (Stage 2) | Accepted (design) | Apply changes only the running controller (11.4). A power cut before Save & Exit loses the edits, and the stored values come back. | None. This is intended: the user sees "applied, use Save & Exit to keep them". |
| 25 | Clock invalid during energy integration (Phase 3) | Decided (A29) | With no valid clock there is no local day, so totals cannot be assigned to today or yesterday. | Totals pause while the clock is invalid, and the Energy page shows a warning. Native test N3-02 covers the pause. |
| 26 | Energy lost between flushes (Phase 3) | Accepted (Q5, A18) | RAM totals are lost on power cut, up to 10 min of energy. A reset that is not written at once could come back after a power cut. | Flush every 10 min, never on the 1 s path (N3-06). Proposed: write a reset to NVS at once, so it cannot be undone by a power cut. Native test N3-07. |
| 27 | Theoretical energy before the first ON sample (Phase 3) | Approved (A30) | With no measured ON power yet, the no-control value would be 0 Wh. | Nominal 55 W config constant (measured in situ, D-152) until the first measured ON sample (N3-08). |
| 28 | PIN brute force (Known limitation, v0.2.0) | Accepted (user, 2026-11-08) | The PIN is 4 digits and has no lockout or delay, so an attacker on the AP can try all 10,000 values quickly. | Not fixed. Future: lock out after N failures, with a delay. Protection relies on the WPA2 passphrase and the AP being open only for a few minutes. |
| 29 | No CSRF token on POST routes (Known limitation, v0.2.0) | Accepted (user, 2026-11-08) | A page on another site could submit a form to the device while a logged-in browser is connected to the AP. | Not fixed. Mitigated by the short AP window and the requirement to be on the device's WPA2 network. Future: per-session token on every POST. |
| 30 | Placeholder secrets not rejected at build (Known limitation, v0.2.0) | Accepted (user, 2026-11-08) | If `secrets.h` is missing or left as the template values, the build succeeds with a known PIN and passphrase. | Not fixed. Future: a build-time check that fails on placeholder values. |
| 31 | Unauthenticated `/exit/login-cancel` (Known limitation, v0.2.0) | Accepted (user, 2026-11-08) | Any client on the AP can close the AP. This affects availability only. | Not fixed. Accepted. |
**Open for you:** item 9 (third ACS712 point, 1–2 A 12 V bulb, you are sourcing it). Item 7 needs the boot-log check (PSRAM mode). Battery margin (item 10) uses the assumption 12.6 V at 100% state of charge (A27); confirm with the first on-boat log. Stage 2 risks 17–24 (section 15) are tested in B2-15 to B2-20 of the test plan.

---

### 15.1 Phase 4 risk review (2026-11-12)

Scope: logging, trend page, summary and CSV (section 9, 11.7). Status key as above. Nothing here has been run on the board.

| # | Risk | Status | Finding | Action (owner) |
|---|---|---|---|---|
| 32 | Flash endurance (carries 13) | Verified (datasheet), Closed | ESP32-S2 datasheet (`docs\datasheets\esp32-s2_datasheet_en.pdf`), section 5.7 Memory Specifications, p.52: program/erase cycles = 100,000. Worst case with no wear levelling at all: about 5 block erases a day in one block gives about 1,800 a year, so about 55 years to reach 100,000. Wear levelling spreads the load further. | None. Test B4-05 keeps the desk check and records the erase count from the device log. |
| 33 | Partial-batch flush on each trend or CSV request (D-38) | Closed (design) | If the trend page polls and each poll flushes, the write rate rises without limit. | Flush only when the partial batch has new records, and at most once per 60 s (config constant). |
| 34 | Trend JSON size | Open (design) | 48 h at 5-minute points is 576 points per series, two series at most. Building the whole array in RAM is a heap risk. | Stream the JSON in chunks from the LittleFS file. Measure the heap during a 48 h request (B4-04). |
| 35 | Shared LittleFS access (logger and web task) | Closed (design) | The logger appends while the web task reads or streams CSV. Concurrent access can return a torn batch or a bad file size. | One owner for LittleFS, or a lock taken by the logger and the web reads. The reader stops at the last good batch CRC. Test N4-16 (read during append). |
| 36 | File rotation between the two log files | Closed (design) | A power cut during the switch to the other file could leave two partial files. | On boot, pick the file with the newest good batch, and cut back any bad tail (9.4). Test B4-02 covers a cut during rotation. |
| 37 | Clock change (DST, set backwards) | Accepted (22, N4-13) | Repeated or out-of-order timestamps in the CSV. | Log a clock-set event (22). The CSV keeps the UTC epoch column order as the reference. |
| 38 | Summary cycles undercount sub-minute cycles | Accepted (9.5) | Cycles shorter than one minute inside a clock minute are not counted, and a day of very short cycles can show zero. | None. Stated in 9.5 and in the summary label. |
| 39 | Download and trend endpoints need login | Closed (design) | A download gives the whole history to anyone with the PIN. | Every new route calls `requireLogin()` first (21, B3). Known limits 28 to 31 still apply. |
| 40 | Browser save on iPhone or iPad (11.7) | Open | The browser decides where the CSV goes (usually Files > Downloads). Not tested. | Test B4-06 on the phone. |
| 41 | Watchdog during long streams | Closed (design) | A slow CSV stream on a weak Wi-Fi link could starve the feed if it runs in the control path. | The stream runs in the web task only, with a feed call between chunks. The control task never waits on it. Check GAP= during a 48 h CSV download. |

**Phase 4 gate:** items 32, 33, 35, 36, 39 and 41 must be closed in the design or by test before the firmware is coded. Items 34 and 40 are checked in the build and on the phone.

---

## 16. OTA firmware update (Phase 5, required)

Decided: OTA is required, not optional (D-36). After installation the enclosure is closed and the cooler is in the boat house, so physical access to reprogram the device will be difficult.

### 16.1 Scope

- Update the application firmware over the device's own AP, from a browser on a phone or PC. The user needs only the `.bin` file produced by the build.
- An update does not change NVS settings, energy totals or the minute log (LittleFS partition).
- Out of scope: internet download, scheduled or automatic checks. The device has no internet access (A3).

### 16.2 Partition layout (fixed in Phase 1)

The OTA layout is adopted at the first flash, so no later update needs an erase. A layout change after installation would need a USB reflash with erase, which wipes NVS settings and the log.

| Partition | Type | Size |
|---|---|---|
| boot (bootloader, partition table) | | about 36 KB |
| nvs | data, nvs | 20 KB |
| otadata | data, ota | 8 KB |
| app0 (ota_0) | app, ota_0 | 1.69 MB |
| app1 (ota_1) | app, ota_1 | 1.69 MB |
| log | data, LittleFS | 256 KB |

Each firmware image must fit in 1.69 MB. The Phase 1 build reports the size against this slot.

### 16.3 Update flow

1. The user presses the AP button, logs in with the PIN, and opens the Maintenance page. OTA upload is only accepted while the AP is open and logged in (A20). There is no unauthenticated update endpoint.
2. The user chooses the `.bin` file. The page shows the current version, the file size and the target slot, and asks for confirmation.
3. Pre-checks, before any write (decided, D-129):
   - 12 V reading valid and at or above the LVC restore value (12.5 V), so the update does not run on a weak supply.
   - File size fits the slot.
   - The image header is for ESP32-S2 with a valid magic byte. The `Update` library checks this and the image checksum.
4. The image is written to the inactive slot. The cooler is held OFF during the write (decided, D-132, which replaces the keep-controlling choice in D-129). The OFF state is the safe default, and the write takes under a minute against the enclosure's thermal time constant. The upload callback feeds the watchdog on every chunk.
5. The image is verified and the boot selector is switched to the new slot. The device reboots. On reboot the cooler starts OFF (section 1) and then follows the normal startup.
6. The new firmware starts in the "pending verify" state. `setup()` marks the image valid once it completes (D-135). There is no sensor or control health gate and no timed rollback (D-134 is superseded). Automatic rollback therefore covers only a build that cannot finish `setup()`: a crash, a boot loop, or a watchdog reset during boot. Rollback needs the bootloader rollback option, which is enabled in the build (section 15, item 10).
7. The Maintenance page shows a table with the running and other slot (version, git short hash, build time, slot) and an Installed column per row, OTA or USB (D-140, D-141). A "pending verification" or "verified" line is not implemented yet and is an open question. Because the image is marked valid at the end of `setup()`, a pending state is not visible in normal use.

### 16.4 Failure cases

| Event | Result |
|---|---|
| Upload interrupted, or power lost during upload | Inactive slot is incomplete. Active firmware unchanged. Retry. |
| Wrong-chip, truncated or corrupt image | Rejected at verify. Active firmware unchanged. |
| New firmware runs but a DS18B20 read fails later | Existing sensor alarm reports it. The device stays on the new image. The user decides; a sensor fault can come from wiring, not firmware. Manual rollback (second part of this phase) is the recovery. |
| New firmware cannot finish `setup()` (crash, boot loop, watchdog during boot) | Not marked valid, so the bootloader rolls back to the previous slot on the next reset. |
| Power lost after reboot, before `setup()` completes | Rolls back on the next reset. |
| Brownout during reboot | Cooler is OFF on reset (section 1). Normal startup follows. |

### 16.5 Security

- Access is protected by the WPA2 passphrase and the PIN (A20), the same as the AP. This guards against casual tampering only.
- Images are not signed. Secure boot and flash encryption are not enabled, because on the ESP32-S2 they burn eFuses irreversibly and would fix the device to one signing key (D-37). Revisit only if the device is exposed.

### 16.6 Recovery

- The board's USB port with PlatformIO upload is the last-resort path if an update fails and both slots are unusable. The enclosure keeps the USB connector reachable (D-38).

### 16.7 Version

- `kFwVersion` in the Globals header (`cfg::kFwVersion`), format major.minor.patch. It is shown on the status page, in the serial `status` output, and in the boot log. The Maintenance page shows it in the build table with the git short hash (`-dirty` when the tree has uncommitted changes) and the build time (D-140). The About page is unchanged for now.

### 16.8 Phase 5 acceptance

- A good image updates the device. The version changes. Settings, energy totals and the minute log are intact.
- A wrong-chip or truncated image is rejected. The old firmware still runs.
- Power is removed during upload. The old firmware boots.
- A test image that does not reach the mark-valid call in `setup()` rolls back on reset.
- Cooler state is correct before, during and after an update, with a load on the bench.
- The update takes under 2 minutes on the bench (measured).

### 16.9 Hooks in Phases 1–4

- Partition table (16.2) and the log partition position fixed in Phase 1.
- `FW_VERSION` in Phase 1.
- The Maintenance page and upload route are reserved in the Phase 2 web structure. The upload handler is added in Phase 5.

### 16.10 User workflow (decided 2026-11-15, D-130)

Entry: Menu > Maintenance (AP open and logged in). The page shows the firmware version, running slot, last update result and live battery voltage. Buttons: **Choose file** and **Menu** (header). Menu returns to the Menu page.

1. **Choose file.** The browser file picker opens (`.bin` only). **Cancel** in the picker returns to Maintenance with no change.
2. **Browser check, before any transfer.** The page checks the chosen file:
   - size fits the inactive slot;
   - first bytes are the ESP image magic and the header chip ID is ESP32-S2.
   
   A failure returns to Maintenance with a red message, for example "Not an ESP32-S2 firmware file. Nothing was sent." The file is not sent.
3. **File chosen.** The page shows the file name, size and target slot ("will install to app1") and the 12 V reading. Buttons: **Update** and **Cancel**. Cancel clears the file and returns to Maintenance. Update is disabled while 12 V is below the update minimum (12.5 V, `kOtaMinBatteryV`, D-137).
4. **Confirm.** Update opens the confirm page: "Install version X to appN? The cooler is switched off during the install. The device reboots when it is done." Buttons: **Install** and **Back**. Back returns to Maintenance with the file still chosen.
5. **Install, device checks.** The device repeats the 12 V check and the header and size checks at upload start, before any flash write. A failure returns to Maintenance with the reason, for example "Battery 12.1 V. Updates need 12.5 V or more. Nothing was changed." No progress is shown.
6. **Upload.** Progress shows percentage and bytes sent. Cancel is not offered during the upload. Closing the browser or losing the AP connection aborts the write. The partial image is discarded, the running firmware is unchanged, and the cooler is switched back on under normal control.
7. **Success.** "Update installed" page, styled like the other screens, with a countdown: "The cooler reboots into the new firmware in N seconds. After the reboot, wait about 30 seconds, then press the AP button and log in again." The device reboots 3 s after the 10 s countdown ends (`kOtaRebootDelayMs` + `kOtaRebootMarginMs`, D-138, D-141), so the phone's page reaches 0 before the cooler restarts. The cooler starts OFF and follows normal startup (16.3 step 5).
8. **After reboot.** Maintenance shows "Installed, verifying", then "Verified" or "Pending verification" (16.3 steps 6 and 7).
9. **Upload failure** (device rejects, or the transfer breaks). "Upload failed: [reason]. Nothing was changed." Maintenance is shown again.

Open for implementation: step 2 needs a small script on the Maintenance page to read the first bytes of the chosen file in the browser. The device check in step 5 remains as the backstop.

Manual rollback to the previous slot is the second part of this phase, after Update is verified on hardware (D-130). Its design is in 16.11.

### 16.11 Rollback and install record (approved; step 2 built, not yet verified on hardware)

**Install record.** The single `ota_build` NVS key becomes one key per slot: `ota_app0` and `ota_app1`. Each holds the build ID (`hash|stamp`) of the image last installed by OTA into that slot. The record is written at the first boot after an OTA install (the existing point in `setup()`), keyed by the running partition label.

**Install method.** A slot's method is OTA when its record equals the build ID of the image in that slot, otherwise USB. The label describes how the image now on the device was installed, not the last action. A rollback therefore does not add a third method, and rolling back to an OTA-installed image still reads OTA.

**Migration.** The legacy `ota_build` key is read once at boot. If it matches the running build, it is copied to the running slot's key. Without this, the first boot after the change would show USB for an OTA-installed image.

**Rollback target.** The Standby slot.
- Available when the Standby slot holds a valid image (a marker, or an image without build info). Disabled with "No rollback target" when the slot holds no valid image.
- The target row shows version, git short hash, build time, slot and install method, the same fields as the running row.

**Rollback flow.**
1. Maintenance shows a **Roll back to Standby** button. It is enabled when a target exists and 12 V is at or above `kOtaMinBatteryV` (12.5 V, D-137).
2. Confirm page: "Roll back to version X (hash, built time, slot)? The cooler switches off, the device reboots into it, and settings, energy totals and the log are kept." Buttons: **Roll back** and **Back**.
3. Device checks before any change: 12 V gate, Standby holds a valid image, `esp_ota_set_boot_partition` returns ESP_OK. Any failure leaves the running firmware unchanged and shows the reason.
4. The cooler is forced OFF (D-132). The success page uses the same countdown as Update (`kOtaRebootDelayMs`, now 10 s) and the same scheduled reboot.
5. After reboot the target runs and follows normal startup (16.3 step 5). The previous image is now Standby, so a second rollback returns to the version just left.

Rollback changes only the boot selector (`otadata`). No image is copied or rewritten. If the rolled-back image cannot finish `setup()`, the bootloader rolls back again (16.4).

**About page (same step).** Remove the "Last build" line and keep the version line, as requested. Done only after Maintenance is verified on hardware.

**Open points to verify on hardware.** `esp_ota_set_boot_partition` may refuse a target whose state is invalid or aborted. A slot written by USB has no state record, so the rollback check must be tested with a USB-flashed Standby image.

---

## 17. Next steps

1. Q1–Q8 answered (section 12). Answers recorded in [requirements.md](./requirements.md) and [decisions.md](./decisions.md).
2. Approve this design, including Phase 5 (section 16). Then write the risk review and test plan.
3. Start Phase 1 firmware only after both are approved.
