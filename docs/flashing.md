# Flashing firmware

This guide covers uploading the release and TEST builds to the Wemos/LOLIN ESP32-S2 mini from the command line. It was used for the B1-09 to B1-19 uploads.

## Environments

| Environment | Use | Extra commands |
|---|---|---|
| `lolin_esp32s2_mini` | Release (normal operation) | None |
| `lolin_esp32s2_mini_test` | TEST (bench tests) | `lvc-sim <volts>`, `wdt-hang` |

Always re-flash the release build after bench tests with the TEST build.

## Before you upload

1. Close the serial logger (type `:quit` in its window). Windows allows only one program on the COM port.
2. Note the stored `manualOn` value (`get`). The board starts with that value after a reset. If it is ON, the cooler starts running as soon as the board boots.

## Put the board in boot mode

1. Hold the **GPIO0** button.
2. Press and release **RESET** while still holding GPIO0.
3. Release GPIO0.

The board now appears on **COM6**. It stays in boot mode until you press RESET again.

## Upload from the command line (PowerShell)

Run these from the project folder.

TEST build:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e lolin_esp32s2_mini_test -t upload
```

Release build:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e lolin_esp32s2_mini -t upload
```

`pio` is not on the PATH, so use the full path above.

The upload log ends with `Hash of data verified`. An `Error 1` line may appear before the upload finishes. This is a normal esptool message in this setup.

## After the upload

1. Press **RESET** once. The board runs the new firmware on COM7.
2. Start the logger: `.\tools\start_logger.ps1`.
3. Check the build with `help`. TEST builds list `lvc-sim` and `wdt-hang`. Release builds do not.

## Known issue: PlatformIO sidebar in VS Code

The PlatformIO sidebar does not show **Project Tasks** on this PC, even after **Developer: Reload Window**. Until this is fixed, use the command line above.

Open items:
- Check that VS Code is opened on the project root (the folder that contains `platformio.ini`).
- Check that the PlatformIO extension is installed and enabled.
- Check that the PlatformIO Core version matches the one under `%USERPROFILE%\.platformio`.
- Once fixed, add the VS Code steps here.
