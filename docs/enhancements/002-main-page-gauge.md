# Enhancement 002: Main page graphical temperature gauge

- **Issue:** [#2 Improve Main Page - adding graphical temperature gauge](https://github.com/Cat30Mk3/cooler-thermostat-esp32s2/issues/2)
- **Status:** revision 1 implemented (limit labels replace the limit table); awaiting device check of the removed table
- **Version:** 0.7.1 (revision 1 shipped as 0.7.1; 0.7.0 was the first gauge build)
- **Branch:** feature/002-main-page-gauge (revision 1 on feature/002-gauge-labels)

## Problem

The main page is functional but does not show the cooling status at a glance. It also omits the limit values on the gauge, and the page is not eye catching for reviewers.

## Proposed solution

Replace the main page with a 270 degree analog gauge plus the existing tabular values. Inspired by the Victron Connect BMV-712 and Meater apps.

- Actual temperature: a black triangular pointer inside the arc, updated every 2 s (the existing poll rate). Centre text shows the value to one decimal place, large, with the unit "°C" below it.
- Limits: coloured triangular pointers outside the arc. minSet green, maxSet orange, lowHard blue, highHard red. (Revision 1: boxed value labels beside each pointer replace the limit table. See below.)
- Limit table below the gauge, each row with a background in the matching colour. (Removed in revision 1.)
- Remaining values kept: 12 V, current, power, cooling, mode, clock, alarm list, and the Menu button. The "Temperature" row moves to the gauge centre.
- Mockup: `images/Cooler-Main-redesign.png`. Inspiration: `docs/ScreenShots/Screenshot 2026-12-20 175553-Victron gauge.png` and `docs/ScreenShots/Screenshot 2026-12-20 175804-meater .png`.
- The current page is kept as a disconnected backup until the new page is accepted.

## Scope

- In scope: new main page (HTML, CSS, SVG or canvas drawn in the page script), limit values in `/status`, backup of the old page, design doc update.
- Out of scope: changes to control logic, settings pages, the trend page, and the energy page.

## Design notes

- The page is a string constant in `src/hw/web_portal.cpp` (`kMainPage`). It polls `/status` every 2 s.
- `/status` (`buildStatusJson`, `src/hw/web_portal.cpp` ~line 372) does not include `minSet`, `maxSet`, `lowHard` or `highHard` today. These must be added. Check `g_statusJson` capacity after the change.
- The gauge scale appears to be linear from lowHard (1 °C) to highHard (30 °C) across the 270° arc. The mockup pointer for 5.9 °C sits at about 9 o'clock, which matches this scale. To be confirmed.
- All drawing happens in the browser, so no extra flash or RAM is used on the ESP32 beyond the page string.

## Design decisions (answers received 2026-12-21)

1. Scale: linear from lowHard (1 °C) to highHard (30 °C) across the 270° arc.
2. Beyond the arc: pointer clamps to the end of the arc; the centre still shows the true value.
3. Font: Arial bold, stack `Arial, Helvetica, sans-serif` (no flash used). Available on Windows 11 and iPad. Renders differ slightly from the Victron look. An embedded font is deferred until the user has seen the result.
4. Old page: kept as an unused source constant (`kMainPage` renamed to a backup constant, not routed). Switching back is a small code change.
5. Limits: added to `/status` from `live_.settings`. This covers the Temperature page (staged, then applied by the control loop in `src/main.cpp`), the serial `set` command, and `defaults`. The page shows the values the controller uses, including unsaved changes, so the gauge follows every change path.
6. Decimals: centre one decimal, limit table two decimals.
7. Arc colour: plain grey.

The design is proposed and awaits your approval before firmware is written (project rule: design approved first).

## Revision 1 (2026-12-24)

Requested by the user after the 0.7.0 device check. The colour-coded limit table did not read intuitively.

- Limit table removed. Each limit pointer has a boxed label beside it: word then value on the left of the arc, value then word on the right. Values show one decimal.
- Labels stack vertically when they would overlap, and stay inside the viewBox.
- Labels use the settings names `minSet`, `maxSet`, `lowHard` and `highHard`. The `Hard` suffix marks the cut-off, so the names say what each limit does.
- Label words are 16 and values 20 (SVG units), so the text is smaller than the numbers and both scale with the gauge. The viewBox was widened to `-120 0 540 270` so the labels are not clipped.
- "Cooler / Temperature" title added above the centre value.
- Removed: the table, its CSS and JS, and `kMainPageLegacy`. Revert is in git history.
- Commits on `feature/002-gauge-labels`: label feature `4c597c0`, fonts, title and names `fffe788`, then the table and legacy removal.

The design is proposed and awaits your approval before firmware is written (project rule: design approved first).### Verification of revision 1

- [x] Headless Chrome, mocked `/status`, 520 px and 390 px: normal, forced left stack and forced right stack. No overlap. Renders as expected.
- [x] Device, label version (user): no overlap in tests, including limits 1.0 apart, all-left, all-right and forced top stacks.
- [x] Look accepted by user (2026-12-24), except the iPhone check of the final font sizes.
- [ ] Firmware compile after the table and legacy removal (user, VS Code/PlatformIO).
- [ ] Device check of the page without the table (user).

### Verification of the 0.7.0 page

- [x] Compiled (zero project warnings). Firmware build passes; RAM 34.2% (unchanged), flash 53.1% (+about 2.4 KB)
- [x] Unit tested (native) for the angle mapping and clamping: `test/test_gauge_scale`, 5 tests; full native suite 235/235
- [x] Verified on hardware (user, 2026-12-21): centre reading, 2 s refresh, minSet and maxSet changes via AP and serial (pointers and table update at once), lowHard and highHard changes via AP and serial (scale and table update at once)
- [x] Verified on hardware (user, 2026-12-21): Menu button works
- [x] Verified in Windows 11 Chrome and on iPhone and iPad (user, 2026-12-21): font renders acceptably on all three
- [x] Fixed after device check: limit table rows used pale tints that did not match the pointers. Rows now use each pointer's solid colour with white text. Firmware rebuilt; device check of the new colours is pending.
- [ ] Verified on hardware (user): look against the mockup, and the new row colours

## Limitations

- Font: Arial bold is used, not the Victron font. Rendering differs slightly from the Victron look, and the iPad font list is unverified. An embedded font is deferred.
- The `/status` buffer (1024 bytes) is estimated at about 740 bytes worst case, not measured. Overflow returns HTTP 500 and does not corrupt memory.
- On a 390 px wide phone the card is wider than the screen because of the Clock value (pre-existing, not changed in revision 1).
- If several limits are close together, the stacked labels move away from their pointers. This is accepted; the user controls the limit spacing.
- Version: bumped to 0.7.1 with revision 1 (`lib/Globals/src/config.h`).
