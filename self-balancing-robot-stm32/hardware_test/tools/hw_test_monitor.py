#!/usr/bin/env python3
"""
PC side of the hardware test: reads what the board sends over the USB cable
(ST-LINK virtual serial port, 115200 baud), colours it, saves it to a file, and
sends your keys to the board.

    pip3 install pyserial
    python3 tools/hw_test_monitor.py              (finds the ST-LINK port by itself)
    python3 tools/hw_test_monitor.py /dev/tty.usbmodem1103

Keys (type, then Enter):  r full test   m motors   a / b channel A / B for 2 s
                          l live values on/off   h help   q quit
"""
import datetime
import glob
import os
import shutil
import sys
import threading

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial is missing: pip3 install pyserial")

GREEN, RED, YELLOW, CYAN, BOLD, END = "\033[32m", "\033[31m", "\033[33m", "\033[36m", "\033[1m", "\033[0m"
if os.name == "nt":
    os.system("")          # enables colours in the Windows terminal


def find_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == 0x0483:                       # STMicroelectronics (ST-LINK)
            return p.device
    cands = glob.glob("/dev/tty.usbmodem*") + glob.glob("/dev/ttyACM*")
    return cands[0] if cands else None


def colour(line):
    if line.startswith("[ OK ]"):
        return GREEN + line + END
    if line.startswith("[FAIL]"):
        return RED + BOLD + line + END
    if line.startswith("[INFO]"):
        return YELLOW + line + END
    if line.startswith("RESULT") or line.startswith("=>") or line.startswith("==="):
        return BOLD + line + END
    return line


def summary(line):
    """RESULT ok=12 fail=1 info=9 -> box."""
    vals = dict(kv.split("=") for kv in line.split()[1:] if "=" in kv)
    ok, fail = int(vals.get("ok", 0)), int(vals.get("fail", 0))
    col = GREEN if fail == 0 else RED
    print(col + BOLD + "+" + "-" * 46 + "+")
    print(f"|  HARDWARE TEST: {ok} OK, {fail} FAIL".ljust(47) + "|")
    print(("|  everything works" if fail == 0 else "|  fix each [FAIL] line, then press r").ljust(47) + "|")
    print("+" + "-" * 46 + "+" + END)


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else find_port()
    if not port:
        sys.exit("No ST-LINK serial port found. Is the board plugged in by its ST-LINK USB connector?")
    ser = serial.Serial(port, 115200, timeout=0.2)
    logname = datetime.datetime.now().strftime("hw_test_%Y%m%d_%H%M%S.txt")
    log = open(logname, "w")
    print(f"{CYAN}connected to {port}, saving to {logname}. Press the board's black RESET button to restart "
          f"the test. Keys: r m a b l h, q to quit.{END}")
    stop = threading.Event()

    def reader():
        buf = b""
        live_shown = False
        while not stop.is_set():
            buf += ser.read(256)
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("utf-8", "replace").rstrip("\r")
                log.write(line + "\n")
                log.flush()
                if line.startswith("LIVE"):
                    w = max(20, shutil.get_terminal_size((120, 20)).columns - 1)
                    sys.stdout.write("\r" + CYAN + line[:w].ljust(w) + END)
                    sys.stdout.flush()
                    live_shown = True
                    continue
                if live_shown:
                    print()
                    live_shown = False
                if line.startswith("VITESSE ROUE"):
                    print(BOLD + YELLOW + ">>> " + line + END)
                    continue
                print(colour(line))
                if line.startswith("RESULT"):
                    summary(line)

    t = threading.Thread(target=reader, daemon=True)
    t.start()
    try:
        while True:
            cmd = input()
            if cmd.strip().lower() == "q":
                break
            if cmd.strip():
                ser.write(cmd.strip()[0].encode())
    except (KeyboardInterrupt, EOFError):
        pass
    stop.set()
    t.join(1)
    ser.close()
    log.close()
    print(f"\nlog saved in {logname}")


if __name__ == "__main__":
    main()
