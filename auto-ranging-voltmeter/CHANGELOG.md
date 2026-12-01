# Changelog

## 2026 revision

- **Library constant fixed:** `GAIN_TWOTHIRDS` for the ±6.144 V scale (the draft used `GAIN_SIX`, which the
  Adafruit library does not define), and the multiplexer reduced to the three select lines the CD4051 has.
- **Hysteresis implemented.** Range selection now depends on the previous range (`selectRange()`), with bands at
  0.10–0.12 V, 4.5–5 V and 22–25 V.
- **Saturation handled on every range.** The threshold is 26,000 counts (about 4.9 V at the pin, below VDD) instead
  of 32,000 counts (6.0 V, which the pin can never safely reach). A saturated reading steps up to the next range.
- **Low readings refined on 1:10** before choosing between 1:10 and 1:1.
- Calibration applied to every result, including over-range readings.
- Printed precision follows the resolution of each range.
- Host tests (`test/`) run in CI.

## 2025: internship version

- Proteus capture and simulation of the circuit.
- First firmware draft.
