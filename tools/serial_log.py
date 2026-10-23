"""Serial console with on/off logging for the cooler controller (Windows).

Opens the port once with DTR and RTS held low, so opening it does not reset the
board. The port stays open while logging is switched on and off.

Type a line and press Enter:
  :log on     start writing lines to logs\\serial_<time>.log
  :log off    stop writing (the port stays open)
  :quit       close the port and exit
Any other line is sent to the board, for example: cal show

After a reset or power cycle the script reconnects by itself, so the console
does not need to be reopened. Logging stays in the state it was left in.

Run with the PlatformIO Python, which includes pyserial:
  & "$env:USERPROFILE\\.platformio\\penv\\Scripts\\python.exe" tools\\serial_log.py --port COM7
"""

import argparse
import datetime
import os
import time

import serial

try:
    import msvcrt
except ImportError:  # pragma: no cover - Windows only
    msvcrt = None

RECONNECT_S = 1.0


def open_port(port, baud):
    ser = serial.Serial()
    ser.port = port
    ser.baudrate = baud
    ser.timeout = 0.05
    ser.dtr = False
    ser.rts = False
    ser.open()
    ser.dtr = True
    ser.rts = False
    return ser


class LogFile:
    def __init__(self, folder):
        self.folder = folder
        self.fh = None
        self.name = None

    def start(self):
        os.makedirs(self.folder, exist_ok=True)
        self.name = datetime.datetime.now().strftime("serial_%Y%m%d_%H%M%S.log")
        self.fh = open(os.path.join(self.folder, self.name), "a", encoding="utf-8")
        self.write("[log started]")
        return self.name

    def stop(self):
        if self.fh:
            self.write("[log stopped]")
            self.fh.close()
            self.fh = None

    def write(self, text):
        if self.fh:
            self.fh.write(time.strftime("%H:%M:%S ") + text + "\n")
            self.fh.flush()

    @property
    def active(self):
        return self.fh is not None


def handle_command(line, logf, state):
    cmd = line[1:].strip().lower()
    if cmd == "log on":
        if logf.active:
            print("[already logging to " + logf.name + "]")
        else:
            print("[logging to " + logf.start() + "]")
    elif cmd == "log off":
        if logf.active:
            logf.stop()
            print("[logging stopped]")
        else:
            print("[not logging]")
    elif cmd == "quit":
        state["quit"] = True
    else:
        print("[unknown command: " + line + "]")


def main():
    default_logs = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "logs")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="COM7")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--logdir", default=default_logs)
    args = ap.parse_args()

    if msvcrt is None:
        raise SystemExit("This tool needs Windows (msvcrt keyboard input).")

    logf = LogFile(args.logdir)
    state = {"quit": False}
    ser = None
    next_try = 0.0
    rx_buf = ""
    typed = ""

    print("[" + args.port + " at " + str(args.baud) + ". Type :log on, :log off, :quit. Other lines go to the board.]")

    try:
        while not state["quit"]:
            now = time.monotonic()
            if ser is None and now >= next_try:
                next_try = now + RECONNECT_S
                try:
                    ser = open_port(args.port, args.baud)
                    print("[connected " + args.port + "]")
                    logf.write("[connected " + args.port + "]")
                except (serial.SerialException, OSError):
                    pass

            if ser is not None:
                try:
                    data = ser.read(ser.in_waiting or 1)
                except (serial.SerialException, OSError):
                    print("[port lost, will reconnect]")
                    logf.write("[port lost]")
                    try:
                        ser.close()
                    except (serial.SerialException, OSError):
                        pass
                    ser = None
                    next_try = time.monotonic() + RECONNECT_S
                    data = b""
                if data:
                    rx_buf += data.decode("utf-8", errors="replace")
                    while "\n" in rx_buf:
                        line, rx_buf = rx_buf.split("\n", 1)
                        line = line.rstrip("\r")
                        print(line)
                        logf.write(line)

            while msvcrt.kbhit():
                ch = msvcrt.getwch()
                if ch in ("\r", "\n"):
                    print()
                    entry = typed
                    typed = ""
                    if entry.startswith(":"):
                        handle_command(entry, logf, state)
                    elif entry.strip() and ser is not None:
                        try:
                            ser.write((entry + "\n").encode("utf-8"))
                        except (serial.SerialException, OSError):
                            print("[not connected, line not sent]")
                elif ch == "\b":
                    if typed:
                        typed = typed[:-1]
                        print("\b \b", end="", flush=True)
                else:
                    typed += ch
                    print(ch, end="", flush=True)

            time.sleep(0.02)
    except KeyboardInterrupt:
        pass
    finally:
        logf.stop()
        if ser is not None:
            ser.close()
        print("[closed]")


if __name__ == "__main__":
    main()
