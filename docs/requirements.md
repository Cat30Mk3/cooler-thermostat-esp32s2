# Cooler Thermostat Requirements (working)

Source: `requirements-input.md` (the user's original input). This file records interview answers, conflicts resolved, and assumptions. Each assumption has a one-line rationale.

Status: interview batch 1 answered and recorded. Batch 2 is pending. No design approved yet.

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
| A1 | Settings persist in flash: min/max setpoints, safety limits, low-voltage cut-off, auto/manual mode, manual on/off state, time zone. | CLAUDE.md rule 13 and section 14 Phase 1 require persistence. Section 11 list is blank. Confirm in batch 2. |
| A2 | After power is restored, resume the last mode and manual state. | Section 6 and section 10 require resume after power loss. |
| A3 | Captive-portal AP is the only network. Password from the Secrets.h scheme. No NTP, MQTT or internet. | Sections 1, 9 and 14 (out of scope). |
| A4 | DS3231 is the time source. Time is set through the AP. | Section 8 and section 9. |
| A5 | ACS712 is the 5 A variant (185 mV/A), zero 2500 mV by default. Current = (sensor mV − zero) / 185. | Replacement sensor reads about 2525 mV at zero and fits 185 mV/A. Zero is to be calibrated with a second load point. |
| A6 | 12 V divider ratio 11:1 (100k/10k). The reading is about 1.5% low against the meter. | Measured in bring-up. Calibrate later with the ADC. |
| A7 | Any sensor fault, low-voltage trip, or hard-limit trip forces cooler OFF and raises an alarm. | Section 12 fail-safe state: "control OFF, ALARM". |
| A8 | Control is on/off hysteresis only. No PWM, no auto-tuning, no schedules, no compressor minimum off-time. | Sections 5 and 10. No compressor. |
| A9 | Logging uses one-minute averages: 2,880 samples per channel for 48 h, 5 channels. At 2 bytes each that is about 29 KB, which fits in RAM. | Arithmetic from section 9. Storage method is decided in batch 2. |
| A10 | Hardware watchdog enabled. The MOSFET pin is driven LOW first in setup, before anything else. | CLAUDE.md rule 6. Section 12 asks Claude to recommend. |
| A11 | Non-blocking cooperative scheduler using `millis()`. No FreeRTOS tasks. | CLAUDE.md rules 7 and 8. |
| A12 | LM2596 buck (12 V to 5 V) powers the ESP32-S2 mini and sensors. TEC and fan run directly from 12 V through the MOSFET. 5 A fuse upstream of the buck. | Section 6 and section 12. Peak TEC current about 4 A needs checking against the fuse rating in the risk review. |
| A13 | Setpoint limits are not yet defined. Defaults 3.0 and 5.0 °C apply. | Section 3 leaves the range blank. Open in batch 2. |
| A14 | Heating is not controlled. The slide switch stays in COOL. | Section 2. |

## 4. Open items (batch 2 and later)

- Adjustable setpoint range (min and max limits for the settings).
- Low-voltage restore threshold (to avoid cycling near the cut-off).
- Exact list of settings that persist (confirm A1).
- Sensor-fault rule: how many consecutive failed DS18B20 reads count as a fault.
- Failure-to-cool rule: how long the cooler may run without the temperature falling before a "failure to maintain" alarm.
- 48 h log on power loss: reset, or keep in flash.
- Role of the built-in LED (GPIO 15).
- Alarm flash table for the single red LED (Claude proposes in design).
- Watchdog approach (Claude proposes in design).
- OTA: nice to have. Depends on flash size of the S2 mini and log storage. To be checked.
- Phase 4 graphs: scope to be set in design (only the minimum useful views).
