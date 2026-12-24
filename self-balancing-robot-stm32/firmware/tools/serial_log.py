#!/usr/bin/env python3
"""
Enregistre la telemetrie du robot (CSV a 50 Hz sur le port COM du ST-LINK) et trace les courbes.

  pip install pyserial matplotlib
  python3 serial_log.py /dev/tty.usbmodem*  essai1.csv      (Mac)
  python3 serial_log.py COM5 essai1.csv                      (Windows)
  -> Ctrl+C pour arreter : le fichier est ecrit puis les courbes s'affichent.
  Version allegee : le robot ignore toute commande autre que K, G, S et p.
  Le script envoie 'p' au debut (telemetrie CSV 50 Hz) et a la fin (telemetrie coupee).
"""
import sys
import threading
import time

import serial


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return
    port, out = sys.argv[1], sys.argv[2]
    ser = serial.Serial(port, 115200, timeout=0.1)
    rows, header = [], None

    def sender():
        for line in sys.stdin:
            ser.write((line.strip() + "\r\n").encode())

    threading.Thread(target=sender, daemon=True).start()
    time.sleep(0.3)
    ser.write(b"p\r\n")                     # active la telemetrie CSV
    try:
        while True:
            raw = ser.readline().decode(errors="ignore").strip()
            if not raw:
                continue
            if raw.startswith("t_ms"):
                header = raw.split(",")
                continue
            if raw.startswith("#"):
                print(raw)
                continue
            parts = raw.split(",")
            if header and len(parts) == len(header):
                rows.append(parts)
                if len(rows) % 50 == 0:
                    d = dict(zip(header, parts))
                    print(f"t={d['t_ms']} mode={d['mode']} theta={d['theta_deg']} x={d['x_m']} "
                          f"u={d['uL_V']}/{d['uR_V']} vbat={d['vbat_V']} exec={d['exec_us']}us")
    except KeyboardInterrupt:
        pass
    ser.write(b"p\r\n")                     # telemetrie coupee
    if not header or not rows:
        return
    with open(out, "w") as f:
        f.write(",".join(header) + "\n")
        for r in rows:
            f.write(",".join(r) + "\n")
    print(f"{len(rows)} lignes ecrites dans {out}")

    import matplotlib.pyplot as plt
    col = {h: [float(r[i]) for r in rows] for i, h in enumerate(header)}
    t = [(v - col["t_ms"][0]) / 1000 for v in col["t_ms"]]
    fig, ax = plt.subplots(3, 1, sharex=True, figsize=(9, 7))
    ax[0].plot(t, col["theta_acc_deg"], color="0.75", lw=0.6, label="accelerometre")
    ax[0].plot(t, col["theta_deg"], "C0", label="Kalman")
    ax[0].set_ylabel("theta (deg)"); ax[0].legend()
    ax[1].plot(t, col["x_m"], "k"); ax[1].set_ylabel("x (m)")
    ax[2].plot(t, col["uL_V"], label="uL"); ax[2].plot(t, col["uR_V"], label="uR")
    ax[2].set_ylabel("tension (V)"); ax[2].set_xlabel("t (s)"); ax[2].legend()
    for a in ax:
        a.grid(alpha=0.3)
    plt.tight_layout()
    plt.show()


if __name__ == "__main__":
    main()
