# Cooler Thermostat Requirements (working)

Source: `requirements-input.md` (the user's original input). This file records interview answers, conflicts resolved, and assumptions. Each assumption has a one-line rationale.

Status: interview batches 1 and 2 answered. Phase 4 scope decided and revised 2026-11-12 (section 5, D-103 to D-106). Design batch 3 (Q1–Q8) answered. OTA added as required Phase 5 (A26). Design in `docs/design.md`. Phases 1–4 firmware is committed (v0.4.0, tagged; v0.3.0 was skipped to align versions with phases). Phase 4 bench tests are partly done; remaining tests are listed in `docs/test-plan.md`. OTA (Phase 5) is next.

## 1. Interview answers (batch 1)

| Topic | Decision |
|---|---|
| Git | Local repo in project root (`git init`). GitHub repo later. |
| Control band | Cooler ON at max setpoint (default 5.0 °C), OFF at min setpoint (default 3.0 °C). Band 2.0 °C. Accuracy depends on the min/max spread. |
| Low hard limit 1.0 °C | Force cooler OFF and raise alarm. |
| High hard limit 6.0 °C | Starts the 30-minute high-temperature alarm timer. Alarm if still above 6.0 °C after 30 minutes. |
| Low-voltage cut-off | Phase 1 (not Phase 2 as section 6 says). Default 11.5 V. Below threshold: cooler OFF and alarm. |
| Blue cooling LED | Hardware indicator on the MOSFET drain side. Lit whenever the MOSFET conducts. No GPIO. |
| Built-in LED (GPIO 15) | Repurpose. Role not yet chosen (open). |
| 48 h data logging | Feasibility to be checked in risk review. Power-loss behaviour is open (see section 4). |

## 1b. Interview answers (batch 2)

| Topic | Decision |
|---|---|
| Hard limits 1.0 °C and 6.0 °C | Adjustable, not hard-coded. Stored in flash. Defaults applied on first startup. |
| Lowest min setpoint | 1.0 °C above the low hard limit (default 2.0 °C). |
| Highest max setpoint | 1.0 °C below the high hard limit (default 5.0 °C). |
| Low-voltage restore threshold | 12.5 V. Cut-off stays at 11.5 V. |
| Settings that survive power loss | Min and max setpoints, safety limits, low-voltage cut-off, auto/manual mode, manual ON/OFF state, time zone. |
| 48 h log on total power loss | Keep. Stored in flash and written in batches to limit wear. |
| DS18B20 sensor fault | 10 consecutive failed or invalid reads. Then alarm and cooler forced OFF. |
| Failure-to-cool alarm | 60 minutes of cooler ON without a 0.5 °C fall in temperature. |
| Built-in LED (GPIO 15) | Heartbeat: blinks while the firmware runs. |

## 2. Conflicts resolved

| Conflict | Resolution |
|---|---|
| Accuracy "about 2 °C" (section 1) vs "±1 °C" (section 3) | Target 4.0 °C ±1.0 °C (section 15). Achieved by the 3.0–5.0 °C band. |
| Low-voltage cut-off "Phase 2" (section 6) vs Phase 1 (section 14) | User chose Phase 1. |
| "Fan off when cooling off" (section 10) | Met automatically. The MOSFET switches the whole cooler supply (TEC and fan together). |
| "WiFi access points not available" (section 1) | Means no external network. The captive-portal AP is still used. |
| Heat/cool slide switch on the TEC (section 2) | Must stay in COOL. Heating is never used. Operating requirement. |

## 3. Assumptions (pending user confirmation where marked)

| # | Assumption | Rationale |
|---|---|---|
| A1 | Settings persist in flash: min/max setpoints, safety limits, low-voltage cut-off and restore, auto/manual mode, manual on/off state, time zone. | CLAUDE.md rule 13 and section 14 Phase 1 require persistence. Confirmed in batch 2. |
| A2 | After power is restored, resume the last mode and manual state. | Section 6 and section 10 require resume after power loss. |
| A3 | Captive-portal AP is the only network. Password from the Secrets.h scheme. No NTP, MQTT or internet. | Sections 1, 9 and 14 (out of scope). |
| A4 | DS3231 is the time source. Time is set through the AP. | Section 8 and section 9. |
| A5 | ACS712 is the 5 A variant (185 mV/A), zero 2500 mV by default. Current = (sensor mV − zero) / 185. | Replacement sensor reads about 2525 mV at zero and fits 185 mV/A. Zero is to be calibrated with a second load point. |
| A6 | 12 V divider ratio 11:1 (100k/10k). The reading is about 1.5% low against the meter. | Measured in bring-up. Calibrate later with the ADC. |
| A7 | Any sensor fault, low-voltage trip, or hard-limit trip forces cooler OFF and raises an alarm. | Section 12 fail-safe state: "control OFF, ALARM". |
| A8 | Control is on/off hysteresis only. No PWM, no auto-tuning, no schedules, no compressor minimum off-time. | Sections 5 and 10. No compressor. |
| A9 | Logging uses one-minute averages, 5 channels, 48 h. **Superseded by D-21:** the log is stored in flash (two alternating 24 h LittleFS files, about 35 KB). RAM holds only the current minute and one 10-minute batch. | The original RAM estimate left no margin for the web server. Design section 9. |
| A10 | Hardware watchdog enabled. The MOSFET pin is driven LOW first in setup, before anything else. | CLAUDE.md rule 6. Section 12 asks Claude to recommend. |
| A11 | Non-blocking cooperative scheduler using `millis()`. No FreeRTOS tasks. | CLAUDE.md rules 7 and 8. |
| A12 | LM2596 buck (12 V to 5 V) powers the ESP32-S2 mini and sensors. TEC and fan run directly from 12 V through the MOSFET. 5 A fuse upstream of the buck. | Section 6 and section 12. Peak TEC current about 4 A needs checking against the fuse rating in the risk review. |
| A13 | Setpoint bounds: min setpoint ≥ low hard limit + 1.0 °C; max setpoint ≤ high hard limit − 1.0 °C. Hard limits validated so low < min < max < high. | User answer, batch 2. Keeps the control band inside the hard limits. |
| A14 | Heating is not controlled. The slide switch stays in COOL. | Section 2. |
| A15 | Built-in LED shows a heartbeat while the firmware runs. | Batch 2 answer. Gives a visible sign of a live loop. |
| A16 | Temperature offset setting (±3.0 °C, default 0.0) applied once to the raw reading. Only the corrected value is used for control, display, alarms and the log. Raw values are not stored. Confirmed Q3. | Requirement section 11 asks for "temperature offset setting: yes". Not in batches 1 or 2. Corrected-only rule from review point 7 (calibration, not a second value). |
| A17 | Factory reset restores all settings to firmware defaults: min and max setpoints 3.0 and 5.0 °C, mode AUTO, manual OFF, hard limits 1 and 6 °C, LVC 11.5 and 12.5 V, offset 0.0 °C, time zone default. Energy totals, the log and the DS3231 time are not reset. Requires confirmation. Confirmed Q4. | Section 11 says "reset to Auto mode, default max/min", with confirmation. The user chose all settings. |
| A18 | Energy totals (Phase 3) survive power loss, saved every 10 min, so up to 10 min can be lost. Decided Q5 (user answer: 10 minutes). | Phase 3 needs the totals to persist. |
| A19 | "Theoretical energy with no control" = mean measured ON power × elapsed time. Confirmed Q6. | Section 14 Phase 3 asks for it without a definition. |
| A20 | AP: open 30 s waiting for the first client, then closed. Once a client connects, closes after 5 min inactivity (matrix clock value). Login uses a fixed PIN and a WPA2 passphrase in the git-ignored `secrets.h`. Confirmed Q1 and Q2. | Section 14 Phase 2 gives the 30 s timeout. The matrix clock PIN is random and displayed on its LED, which this device does not have. |
| A21 | Minimum band between min and max setpoints is 1.0 °C. | Not stated. Prevents rapid cycling if the two setpoints are equal. |
| A22 | Low-voltage trip and restore need 10 s of continuous condition (debounce). | Bring-up logged 11.25–11.37 V at switch-on. Without debounce every start would trip the lockout. |
| A23 | Alarm LED: flash table in design section 7 (code = count of blinks, priority order, cycled). Confirmed Q8. | Section 8 asks Claude to establish the table. |
| A24 | Failure to cool raises an alarm only. The cooler keeps running under normal control. Confirmed Q7. | Section 12 fail-safe is for faults. A failure to cool is not a sensor or voltage fault. |
| A25 | Web main page shows the active alarm list in LED priority order, or "No Alarm" when clear. The page refreshes every 2 s by polling. (Proposed, pending approval.) | User requirement: the web display must show the alarm list. Design section 11.3. |
| A26 | OTA firmware update is required (Phase 5). Upload over the AP, only while the AP is open and logged in. Two app slots with rollback. Settings, energy and log are kept. Confirmed by user (final review). | User: physical access to reprogram will be difficult after installation. Requirement section 9 said "nice to have"; overridden. Design section 16. |
| A27 | Battery reference for LVC margin: 12.6 V at 100% state of charge (lead-acid, 240 Ah, boat). Assumed; the production battery is not accessible for measurement. | User assumption. The LVC margin (11.5 V cut-off) is confirmed by the first logged cycle on the boat. Design section 15, risk 10. |
| A28 | Energy measures the total 12 V project feed (ACS712), including fan and electronics. | User answer (Phase 3 interview). The ACS712 is in the feed and cannot isolate the cooler (D-66). |
| A29 | When the clock is not valid, energy totals pause and the UI shows a warning. Counting resumes when the clock is valid. | User answer (Phase 3 interview). Today and yesterday need a valid local date. |
| A30 | Theoretical no-control energy uses the mean measured ON power. Until the first measured ON sample, a nominal 45.6 W (3.8 A × 12 V, config constant) is used, so the value is never 0 Wh and no "no data" state is needed. (Approved by user.) | User: the cooler runs at about 3.8 A, 12 V when on. A 0 Wh value would say that running continuously costs nothing, which is false. "No data" would hide the comparison until the first ON event. |
| A31 | Energy display: Wh below 1 kWh, kWh at 1 kWh and above. | User answer (Phase 3 interview). |
| A32 | Other Phase 3 defaults: integrate once per second using the latest 250 ms averaged ADC readings; a power cut loses at most 10 min (N3-07); a reset clears the actual and theoretical totals for its period only. | User accepted defaults (Phase 3 interview). |

## 4. Open items (for design)

- Design approval (design.md section 16). Q1–Q8 answered; see A16–A26. A25 and A26 await approval.
- Flash log batch length: 10 minutes (user decision, review point 10). Closed.

- Watchdog: task watchdog, 10 s, fed every pass (design section 6.3). Approved with the design.
- OTA: required, Phase 5 (A26, design section 16). Partition layout fixed in Phase 1.
- Calibration: ACS712 zero and gain (second load point), and the 12 V divider reading (1.5% low). Done after hardware is in the enclosure.
- Risk review items (design section 15): LVC inrush, fuse margin, IRLZ44N at 3.3 V, gate network, LM2596 under load, flash wear, watchdog API.

## 5. Phase 4 scope (decided)

Option B: narrowed graphs, summary and CSV.
- Logged: minute averages of temperature, 12 V, current, power and cooling state, for 48 h, in flash, batch-written every 10 minutes (design 9.3).
- Trend page (revised 2026-11-12, D-103, modelled on the Victron BMV-712 Trends screen, `docs/Victron - Trend Display.jpg`): one chart with up to two series, each chosen from temperature, 12 V voltage, current and power (or none). Each series has its own autoscaled axis (left and right), fitted to the visible data. Zoom presets 1 h, 3 h, 6 h, 12 h, 24 h and 48 h, plus pan. A Latest button jumps to the newest data and follows it. 5-minute display points (D-104). Plotted with a small hand-written canvas plot, since the captive portal has no internet for a chart library. Replaces the fixed axes and one-quantity rule above.
- Summary (D-105): for Today and Yesterday, using local calendar days from local midnight (same as Energy, design 10). Duty cycle (on-time %), cycles per day, and min and max temperature. Cooling state is used here, not graphed.
- CSV download of the minute log.
- Deferred: second DS18B20 for ambient temperature (hardware change). The log record format should leave room for a sixth channel.
- Not in scope: overlay of voltage on temperature.
- Requirement conflict resolved: Phase 4 is marked nice-to-have (section 14), but section 15 lists "monitor state of datalogging with graphics" as an acceptance criterion. Resolved by keeping a graph page in the narrowed scope. The graph page was later revised to the Victron-style trend page (D-103). Note this changes the original input (`requirements-input.md` line 74: "vertical axis fixed for each quantity - one quantity at a time").

