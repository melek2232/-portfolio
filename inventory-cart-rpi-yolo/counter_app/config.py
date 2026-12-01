"""Configuration for the Object / Barcode Counter application.

Edit the values below to match your hardware. Nothing in the other files
needs to change for normal tuning.
"""

# ---- Camera settings ----
# 0 (or 1, 2...) selects a USB webcam through OpenCV.
# Set to "picamera" to use the official Raspberry Pi Camera Module via
# picamera2 instead (requires `sudo apt install python3-picamera2`).
CAMERA_SOURCE = 0
FRAME_WIDTH = 1280
FRAME_HEIGHT = 720

# Run the (relatively expensive) detection model every N frames instead of
# every single frame. 2-3 is a good balance on a Raspberry Pi. The video preview
# still updates every frame; only the object count/boxes lag slightly.
DETECT_EVERY_N_FRAMES = 2

# ---- Object detection settings ----
# Path to the ONNX-exported YOLOv8n model. Inference runs through
# onnxruntime only (no torch/ultralytics on the Pi): the generic PyTorch
# wheel crashes with SIGILL ("illegal instruction") on the Pi's ARM core.
# The trained weights are not in the repository (*.onnx is git-ignored).
MODEL_PATH = "best.onnx"
# Threshold at the F1 maximum of the validation set (F1 = 0.41 at 0.39).
CONFIDENCE_THRESHOLD = 0.39
NMS_IOU_THRESHOLD = 0.45

# Class index -> name, in the order of the exported model (Roboflow sorts
# the classes alphabetically). onnxruntime does not carry class names, so
# they must match the model MODEL_PATH points to.
CLASS_NAMES = {
    0: "blindage",  # metal shields protecting sensitive components
    1: "passif",    # reels of resistors, inductors and capacitors
    2: "soc",       # reels of SoCs / integrated circuits
}

# Classes to count; [] counts every detected reel, whatever its class.
CLASSES_OF_INTEREST = []

# ---- Barcode scanner settings ----
# Most Zebra scanners (DS22xx, LI36xx, DS3608, CS4070...) ship configured
# as a USB "HID Keyboard Wedge": to the computer they look exactly like
# someone typing the barcode very fast and pressing Enter. No special
# driver is required, this app just listens for keystrokes.
#
# If your scanner does NOT send an Enter/Return after each scan, open the
# Zebra "Product Reference Guide" for your model and scan the setup
# barcode for "Suffix = Enter" (sometimes called "Add CR/LF Suffix").
MIN_BARCODE_LENGTH = 3
# Max time (seconds) allowed between keystrokes of the SAME scan before we
# assume it was human typing rather than the scanner, and reset the buffer.
MAX_KEY_GAP_SECONDS = 0.5

# Set to True if the system keyboard layout is French AZERTY: the scanner
# sends US-layout scancodes, so digits arrive as "&éé"()-è_çà" instead of
# "0123456789" unless we translate them back in code. Leave False if the
# system layout is US, or if you've already set the scanner's own
# "Keyboard Country" setting to match.
SCANNER_KEYBOARD_IS_AZERTY = True

# Prints every keystroke, buffer state, and scan result to the terminal.
# Keep this on until scanning is confirmed working end-to-end, then flip
# to False (it's noisy, but harmless — pure console output).
DEBUG_SCAN = True

# If your scanner IS configured to send Enter/CR after each barcode, that
# still works fine — DEBUG_SCAN logs confirmed some Zebra units send NO
# terminator character at all (Data Suffix = None), so relying only on
# Enter means a correctly-scanned barcode is never submitted. As a robust
# fallback that works either way: if no new keystroke arrives within this
# many milliseconds of the last one, treat the buffer as a finished scan
# and submit it automatically, exactly as if Enter had been pressed.
SCAN_IDLE_FLUSH_MS = 150

# ---- Display ----
FULLSCREEN = True
WINDOW_TITLE = "Object / Barcode Counter"
