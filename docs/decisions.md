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
