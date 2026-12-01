<h1 align="center">Intelligent Inventory Cart: Object / Barcode Counter</h1>
<h3 align="center">Raspberry Pi 4 · YOLOv8n (ONNX) · Zebra barcode scanner · Tkinter · SolidWorks</h3>

<p align="center">
  <img src="https://img.shields.io/badge/Raspberry%20Pi-4-C51A4A?style=flat-square&logo=raspberry-pi&logoColor=white">
  <img src="https://img.shields.io/badge/Python-3-3776AB?style=flat-square&logo=python&logoColor=white">
  <img src="https://img.shields.io/badge/YOLOv8-ONNX%20Runtime-111111?style=flat-square">
  <img src="https://img.shields.io/badge/Barcode-Zebra%20HID-0033A0?style=flat-square">
  <img src="https://img.shields.io/badge/CAD-SolidWorks-DA291C?style=flat-square">
</p>

<p align="center">
  <img src="images/cad-drawer-open.png" width="520" alt="CAD model of the cart with a drawer pulled out">
</p>

**Context:** 2nd-year engineering internship at **Sagemcom** (Zahra site), June–August 2026, supervised by
M. Abd El Krim Ayari. **My work:** the mechanical design of the cart in SolidWorks (hand-pushed, about 200 kg of load) and
the Raspberry Pi counting software. The detection model was started during the internship and finished afterwards as a
personal project.

**The problem:** component reels leave the shelves without always being logged, and the gap is only found at the next
manual inventory.

**What I built:** a logistics cart that stores component reels (*bobines*) in drawers, with a **verifier** on top: a camera counts the reels
that are visibly present, a barcode scanner counts the reels that were officially checked in or out, and the screen tells
you whether the two numbers agree. A reel that disappears (or is added without being logged) is caught **immediately**,
not at the next manual inventory.

| 📷 Objects (camera) | 🔫 Scanned (barcode) |
|---|---|
| Objects currently seen by the camera, detected on-device with YOLOv8n (ONNX Runtime, no PyTorch) | Number of *unique* articles scanned with a Zebra scanner |

The screen shows **🟢 MATCH** when both numbers are equal and **🔴 MISMATCH** (with the difference) otherwise. A barcode can
never be counted twice. **Add** and **Remove** are both driven by the scan itself: a mode switch on screen decides whether the next scan adds or
removes an article, so nothing but the scanner is needed in normal use.

---

## How it works

```
 USB camera / Pi camera ─► detector.py (YOLOv8n ONNX, every N frames) ─┐
                                                                        ├─► inventory.py ─► app.py (Tkinter UI: counts, MATCH / MISMATCH, log)
 Zebra scanner (HID keyboard) ─► scanner.py (keystrokes → barcode) ─────┘
```

| Module | Role |
|---|---|
| `app.py` | Tkinter GUI: live video, the two counts, mode switch (add / remove), scanned list, reset |
| `detector.py` | Camera capture thread + ONNX inference + NMS; counts the objects of interest |
| `inventory.py` | Thread-safe state: set of scanned codes, camera count, `match` flag, event log |
| `scanner.py` | Rebuilds barcodes from fast keystrokes (tells a scanner from a human by typing speed; AZERTY digit fix) |
| `config.py` | Everything you may want to change: camera, model path, thresholds, class names, scanner timing |

`inventory.py` and `scanner.py` contain no hardware code, so they are unit-tested (see [Tests](#tests)).

## The cart (CAD)

The cart was designed in SolidWorks: a rolling case on casters with drawers that hold the reels.
The assembly file is in [`cad/cart_assembly.SLDASM`](cad/cart_assembly.SLDASM) (about 15 MB; assembly only, the part files are not included).

<p align="center">
  <img src="images/cad-front-view.png" width="23%" alt="Front view">
  <img src="images/cad-doors.png" width="23%" alt="Doors">
  <img src="images/cad-drawer-open.png" width="23%" alt="Drawer open">
  <img src="images/cad-drawers-top.png" width="23%" alt="Drawers seen from the top">
</p>

---

## 1. Hardware

Used on the cart during the internship:

- Raspberry Pi 4 Model B
- 7-inch TFT screen
- Raspberry Pi Camera Module (CSI); a USB webcam also works (`CAMERA_SOURCE = 0`)
- A Zebra barcode scanner (DS22xx, LI36xx, DS3608, CS4070, ...) with a USB cable. These ship in **HID Keyboard Wedge** mode: they "type" the barcode and press Enter like a keyboard, so no driver is needed.

## 2. Install (on the Pi)

```bash
sudo apt update
sudo apt install -y python3-venv python3-pip libgl1

# Only for the Pi Camera Module (CSI) instead of a USB webcam:
sudo apt install -y python3-picamera2 --no-install-recommends

cd counter_app
python3 -m venv .venv --system-site-packages
source .venv/bin/activate
pip install -r requirements.txt
```

> The Pi only runs **ONNX Runtime**. `torch` / `ultralytics` are *not* installed on the Pi: the generic PyTorch wheel
> crashes there with an illegal-instruction error (SIGILL). Training and export are done on a normal PC (next section).

## 3. The detection model and its results

**Dataset:** 654 photos of SMD component reels, taken by hand in the store shelves, labelled in Roboflow
(458 training / 130 validation / 66 test). The photos cannot be shared.

**Classes** (in the order of the exported model):

| Index | Class | What it covers | Training labels |
|---|---|---|---|
| 0 | `blindage` | metal shields that protect sensitive components | 81 |
| 1 | `passif` | reels of resistors, inductors and capacitors | 366 |
| 2 | `soc` | reels of SoCs / integrated circuits | 370 |

**Training:** YOLOv8n on Google Colab, stopped at 50 epochs (best epoch: 46), exported to ONNX.

**Validation results:**

| Metric | blindage | passif | soc | All classes |
|---|---:|---:|---:|---:|
| AP@0.5 | 0.413 | 0.314 | 0.496 | **mAP@0.5 = 0.408** |

Best F1 = 0.41 at a confidence of 0.39, which is the threshold used in `config.py`.

**What the results show:** the model is a first working version, not a finished product. Shields are often confused
with SoC reels (the class with the fewest examples), and stacked reels are poorly separated. Next steps: more photos of
shields and stacks, a check of the labels, and a longer training run.

**Using the model:** copy the exported `best.onnx` into `counter_app/`. `config.py` already lists the three classes and
counts all of them. To test the pipeline without the trained weights, export a generic model
(`yolo export model=yolov8n.pt format=onnx`) and set `CLASS_NAMES` to the COCO classes.

## 4. Configure

Open `counter_app/config.py`:

| Setting | What it does |
|---|---|
| `SCANNER_KEYBOARD_IS_AZERTY` | Digit fix for AZERTY keyboards (default `True`) |
| `FULLSCREEN` | Start in fullscreen (`Esc` leaves it) |
| `CAMERA_SOURCE` | `0` for the first USB webcam, or `"picamera"` for the Pi Camera Module |
| `MODEL_PATH`, `CLASS_NAMES` | The ONNX model and the names of its classes (must match the model) |
| `CLASSES_OF_INTEREST` | Classes to count; `[]` counts every detected object |
| `CONFIDENCE_THRESHOLD`, `NMS_IOU_THRESHOLD` | Detection filtering |
| `DETECT_EVERY_N_FRAMES` | Raise (3–4) if the video is slow, lower for more responsive counting |

## 5. Set up the Zebra scanner

Most Zebra scanners work out of the box in HID mode. If scans are not recognised:

1. Open the **Product Reference Guide** of your scanner model (Zebra support site).
2. Scan the setup barcode **"USB HID Keyboard"** if it is not already selected.
3. Scan **"Suffix = Enter"** / **"Add CR Suffix"** so each scan ends with Return: the app uses it to know a barcode is complete.

If your system keyboard is **AZERTY**, the scanner "types" punctuation (`&é"'(`) instead of digits. The fix is on by default
(`SCANNER_KEYBOARD_IS_AZERTY = True` in `config.py`); set it to `False` on a US layout.

## 6. Run

```bash
source .venv/bin/activate
python3 app.py
```

- 🖱️ Click into the window once so it has keyboard focus, then scan.
- 🔀 **Add mode / Remove mode** chooses what the next scan does.
- 🔄 **Reset all** clears every scanned article (the camera count always reflects what is in view).
- ⎋ `Esc` leaves fullscreen.

## 7. Optional: start at boot (kiosk mode)

```bash
sudo tee /etc/systemd/system/counter-app.service > /dev/null <<'EOF'
[Unit]
Description=Object/Barcode Counter
After=graphical.target

[Service]
Environment=DISPLAY=:0
User=pi
WorkingDirectory=/home/pi/counter_app
ExecStart=/home/pi/counter_app/.venv/bin/python3 /home/pi/counter_app/app.py
Restart=on-failure

[Install]
WantedBy=graphical.target
EOF

sudo systemctl enable --now counter-app.service
```

> 💡 Adjust the paths and the user name if you did not use the default `pi` user or this location.

## 8. Performance notes

- YOLOv8n on the Raspberry Pi CPU runs at a few frames per second: enough for counting objects sitting on a table or in a drawer.
- Increase `DETECT_EVERY_N_FRAMES` first; the video preview still updates every frame.

## Tests

The decision logic (inventory state and barcode assembly) is tested without any hardware:

```bash
cd counter_app
pip install pytest
python -m pytest -q tests
```

## Project structure

```
inventory-cart-rpi-yolo/
├── README.md
├── counter_app/
│   ├── app.py              # Tkinter GUI
│   ├── detector.py         # camera + ONNX YOLOv8n thread
│   ├── inventory.py        # thread-safe state
│   ├── scanner.py          # keystrokes → barcodes
│   ├── config.py           # settings
│   ├── requirements.txt
│   └── tests/              # pytest unit tests
├── cad/cart_assembly.SLDASM  # SolidWorks assembly of the cart
└── images/                   # CAD screenshots
```

---

## Author

**Melek Chourabi** · Electrical Engineering, ENIT · [Portfolio](../README.md)

<sub>Parts of the code and documentation were written with AI assistance (Claude).</sub>
