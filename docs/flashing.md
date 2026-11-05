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

1. Remove power from the board.
2. Hold the **GPIO0** button.
3. Apply power (power cycle) while still holding GPIO0. Do not press RESET to enter boot mode.
4. Release GPIO0.

The board now appears on **COM6**. Pressing RESET alone does not enter boot mode on this board.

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

1. Press **RESET** alone, once. This starts the new firmware on COM7. The board does not start on its own after an upload.
2. Start the logger: `.\tools\start_logger.ps1`.
3. Check the build with `help`. TEST builds list `lvc-sim` and `wdt-hang`. Release builds do not.

## Native tests: host g++ on PATH

The `native` environment (`pio test -e native -f test_<name>`) builds with the host MinGW g++, not the ESP32 toolchain. The PlatformIO `toolchain-xtensa*` and `toolchain-riscv32-esp` g++ binaries are cross-compilers and cannot run host tests.

- Host g++ is WinLibs MinGW-w64 (g++ 16.2.0, installed by WinGet as `BrechtSanders.WinLibs.POSIX.UCRT`).
- Path: `%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin`
- Set it for the current command, in the same PowerShell call as the test:

  ```powershell
  $env:PATH = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin;" + $env:PATH
  & "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" test -e native -f test_settings
  ```

- Use the folder name for `-f` (`test_settings`, `test_control`, `test_clock_set`). The short name (`settings`) runs 0 tests and still exits 0, so check the "N test cases" line.
- Do not install another compiler. If `g++.exe` is missing from the path above, check the WinGet Packages folder first, then reinstall WinLibs through WinGet.

## Known issue: PlatformIO sidebar in VS Code

The PlatformIO sidebar does not show **Project Tasks** on this PC, even after **Developer: Reload Window**. Until this is fixed, use the command line above.

Open items:
- Check that VS Code is opened on the project root (the folder that contains `platformio.ini`).
- Check that the PlatformIO extension is installed and enabled.
- Check that the PlatformIO Core version matches the one under `%USERPROFILE%\.platformio`.
- Once fixed, add the VS Code steps here.
