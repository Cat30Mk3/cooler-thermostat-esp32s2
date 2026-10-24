# Serial logger

`tools\serial_log.py` runs on the PC. It opens the board's USB serial port (COM7), shows the board's output, saves it to a log file when you ask, and sends any other line you type to the board's CLI.

## Run it

### Launcher (recommended)

From the project folder, in PowerShell:

```powershell
.\tools\start_logger.ps1
```

This opens the logger in its own new window on COM7. To use another port:

```powershell
.\tools\start_logger.ps1 -Port COM6
```

The launcher does not wait for the logger. Your PowerShell prompt returns at once, and the logger runs in the new window. Starting a second logger while one already holds the port fails, so close the existing logger window first (`:quit`).

If PowerShell refuses to run the script, use this once for the current session:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
```

### Launch command (without the launcher)

This is the command the launcher runs. It opens a new window:

```powershell
Start-Process -FilePath "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -ArgumentList "tools\serial_log.py --port COM7" -WorkingDirectory "d:\Active_Projects\Microcontrollers\Projects\2026-10-02 - cooler thermostat - esp32s2\cooler thermostat - esp32s2"
```

### Run in the current window

Running the logger in the PowerShell window itself is not recommended. Its output is buffered and may not appear until the logger exits. To run it there anyway:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools\serial_log.py
```

The port defaults to COM7. To use another port, add `--port COM6`.

Leave the logger window open while you work. Type `:quit` (or press Ctrl+C) to stop it. The window closes when the logger exits, so run the launcher again to open a new one.

## Commands

Type these in the logger window and press Enter:

| Input | Action |
|---|---|
| `:log on` | Start saving everything the board prints to `logs\serial_YYYYMMDD_HHMMSS.log`. |
| `:log off` | Stop saving. The port stays open. |
| `:quit` | Close the port and exit. |
| any other text | Sent to the board's CLI, for example `cal show` or `status`. |

Lines are saved with a time stamp. Anything printed while logging is off is shown on screen but not saved.

## How it behaves

- **Reset or power cycle:** the logger does not need to be restarted. When the port disappears it prints `[port lost, will reconnect]`, then reconnects by itself and prints `[connected COM7]`. Logging stays in the state you left it.
- **Typed lines:** the logger echoes what you type, because the board does not echo input. Lines typed while the board is disconnected are not sent and show `[not connected, line not sent]`.
- **Opening the port does not reset the board.** The logger sets DTR high and RTS low when it opens the port. On this board, opening the port did not reset it (uptime kept counting). Without DTR high the board's output was silent.
- **One program at a time:** Windows allows only one program to hold COM7. Close any other serial terminal (VS Code serial monitor, PlatformIO monitor, Arduino IDE) before starting the logger.
- **The board's CLI is not changed.** The logger only relays text. Commands work the same as in any terminal.

## Boot mode and uploading firmware

The board's port number changes:

- **Run mode:** COM7. The logger uses this.
- **Boot mode** (hold GPIO0, press and release RESET, release GPIO0): COM6. Upload goes here.
- **After a reset:** back to COM7.

Full upload steps are in [flashing.md](./flashing.md).

The logger only watches COM7. While the board is in boot mode, it shows `[port lost, will reconnect]` and keeps retrying. After the board is reset, it reconnects on COM7 by itself.

Upload is not yet tested with the logger running. Until it is, stop the logger before uploading (`:quit`), then start it again after the board reboots.

## Limitations

- Upload with the logger running is untested.
- The DTR/RTS behavior was tested on this board with the USB data-only adapter. Recheck it if the adapter or board changes.
- Logs are saved only while `:log on` is active. The log files are git-ignored (`logs/`).
