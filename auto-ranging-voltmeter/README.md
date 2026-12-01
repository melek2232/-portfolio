# Auto-Ranging Digital Voltmeter

**Arduino UNO + ADS1115 (16-bit ADC) + CD4051 multiplexer + switchable resistive dividers**

> An auto-ranging voltmeter that chooses, for each reading, the most sensitive of four divider ratios that keeps the
> ADC input safe. Designed during my **1st-year observation internship at Sagemcom** (summer 2025), supervised by
> **M. Abd El Krim Ayari**, as part of the **ENIT** Electrical Engineering curriculum. Firmware revised in 2026
> ([CHANGELOG](CHANGELOG.md)).

**Status:** circuit captured and simulated in Proteus; firmware checked by 20 host tests against a simulated ADC.
No measurements of a built prototype are published yet.

---

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Hardware](#hardware)
- [How It Works](#how-it-works)
- [Voltage Divider Design](#voltage-divider-design)
- [Resolution and Input Limits](#resolution-and-input-limits)
- [Auto-Ranging Algorithm](#auto-ranging-algorithm)
- [Tests](#tests)
- [Getting Started](#getting-started)
- [Calibration](#calibration)
- [Known Limitations and Roadmap](#known-limitations-and-roadmap)
- [Repository Structure](#repository-structure)

---

## Overview

A single fixed attenuation forces a trade-off between range and resolution. This design keeps one low-cost 16-bit ADC
and switches between four resistive dividers instead: high voltages go through a strong attenuation, small voltages
through a weak one, so that low readings keep their resolution. The target range is from a few millivolts up to about
100 V; with the current topology, 100 V can only be applied safely once each divider tap is clamped
(see [Known Limitations](#known-limitations-and-roadmap)).

## Features

- **4 measurement ranges**: 1:1, 1:10, 1:50, 1:100
- **Automatic range selection with hysteresis**, so a reading on a range boundary does not flicker between two ranges
- **Safe probing**: every measurement starts on the most attenuated range (1:100) before a more sensitive one is chosen
- **Saturation handling**: if the ADC saturates on the chosen range, the firmware steps up to the next range and
  measures again; a reading still saturated on 1:100 is flagged `OVER-RANGE`
- **Averaged sampling** on the most sensitive range, and printed precision that matches each range's resolution
- **Calibration hooks** (offset and gain) for adjustment against a reference

## Hardware

| Component | Role |
|---|---|
| **Arduino UNO** (ATmega328P) | Drives the multiplexer and reads the ADC over I²C |
| **ADS1115** | 16-bit I²C ADC with programmable gain amplifier (PGA) |
| **CD4051** | 8-channel analog multiplexer: routes the selected divider output to the ADC input |
| **Resistive dividers** | 1:1 direct link, then 1:10, 1:50 and 1:100 dividers, each with its own R_bas = 10 kΩ |
| **Protection network** | Series limiting resistors (ADS1115 input current: 10 mA continuous, 100 mA momentary), clamp/TVS diodes, RC filtering, fuse |

## Schematic

![Proteus schematic of the voltmeter](docs/schematic.png)

*Proteus 8 capture from the internship: Arduino UNO, ADS1115 over I²C and the CD4051 selecting a tap of the resistor
network R1–R5. The resistor values in this capture differ from the divider table below, which is the set the firmware
assumes; see [`docs/schematic-notes.md`](docs/schematic-notes.md).*

## How It Works

1. The input voltage feeds the four resistive dividers.
2. The CD4051 routes the output of the selected divider to the ADS1115 input.
3. The ADS1115 converts it to a 16-bit value over I²C.
4. The Arduino reconstructs the input voltage:

   ```
   V_ADC = counts × 0.1875 mV      (PGA = ±6.144 V)
   V_in  = V_ADC × F                (F = divider factor: 1, 10, 50 or 100)
   ```

## Voltage Divider Design

```
F = V_in / V_ADC = (R_haut + R_bas) / R_bas
R_haut = (F − 1) × R_bas
```

With `R_bas = 10 kΩ`:

| Ratio (F) | R_bas | R_haut | CD4051 channel |
|---|---|---|---|
| 1:1 | — | — (direct link) | X0 |
| 1:10 | 10 kΩ | 90 kΩ | X1 |
| 1:50 | 10 kΩ | 490 kΩ | X2 |
| 1:100 | 10 kΩ | 990 kΩ | X3 |

## Resolution and Input Limits

The PGA is set to ±6.144 V (`GAIN_TWOTHIRDS`), which gives 0.1875 mV per count. The ADS1115 input pin itself must stay
between GND − 0.3 V and VDD + 0.3 V (about 5.3 V at VDD = 5 V), so the ±6.144 V scale never adds usable range above
VDD. It only keeps the PGA from clipping inside the pin's window. The firmware treats anything above 26,000 counts
(about 4.9 V at the pin) as saturated.

| Range | Resolution at the input | Highest valid input (ADC pin at 4.9 V) | Used when the input is about |
|---|---:|---:|---|
| 1:1 | 0.19 mV | 4.9 V | below 0.10–0.12 V |
| 1:10 | 1.9 mV | 49 V | 0.10–0.12 V to 4.5–5 V |
| 1:50 | 9.4 mV | 245 V | 4.5–5 V to 22–25 V |
| 1:100 | 18.8 mV | 490 V | above 22–25 V |

The pairs of values in the last column are the hysteresis bands: the upper value is used when the input rises, the
lower one when it falls. The thresholds are deliberately far below each range's limit, which leaves a safety margin
against a wrong estimate.

## Auto-Ranging Algorithm

```mermaid
flowchart TD
    A[Start measurement] --> B[Probe on the safest range: 1:100]
    B --> C{Saturated on 1:100?}
    C -- Yes --> D[Flag OVER-RANGE]
    C -- No --> E[Choose a range from the estimate,<br/>with hysteresis around the previous range]
    E --> F{1:10 or 1:1?}
    F -- Yes --> G[Refine the estimate on 1:10<br/>then choose between 1:10 and 1:1]
    F -- No --> H[Measure on the chosen range]
    G --> H
    H --> I{Saturated?}
    I -- Yes, not on 1:100 --> J[Step up to the next range] --> H
    I -- Yes, on 1:100 --> D
    I -- No --> K[Apply calibration, print with the range's precision]
```

The hysteresis logic is a separate function, `selectRange(estimate, previousRange)`, with no hardware access, so it
can be tested on its own.

## Tests

`test/run_tests.sh` compiles the sketch on a PC against mocked Arduino and ADS1115 headers (the mock converts a
simulated input voltage through the divider that the select pins choose) and runs 20 checks:

- range selection on both sides of every hysteresis band;
- readings of 0.05 V, 2 V, 12 V and 60 V on the expected range, within one resolution step;
- a rising and falling input around 5 V that does not flicker between 1:10 and 1:50;
- a wrong first estimate: saturation on 1:10 steps up to 1:50 and still reads 100 V;
- 600 V flagged as `OVER-RANGE`;
- printed precision on the 1:10 range.

```bash
./test/run_tests.sh      # needs g++; also runs in CI
```

## Getting Started

### Requirements

- Arduino IDE (or PlatformIO)
- [`Adafruit_ADS1X15`](https://github.com/adafruit/Adafruit_ADS1X15) library (Library Manager → "Adafruit ADS1X15")
- Arduino UNO, ADS1115 breakout, CD4051 breakout and the resistor network described above

### Wiring

| Signal | Arduino UNO pin |
|---|---|
| I²C SDA | A4 |
| I²C SCL | A5 |
| CD4051 select S0 | D2 |
| CD4051 select S1 | D3 |
| CD4051 select S2 | D4 (held low: only X0–X3 are used) |

### Upload

```bash
git clone https://github.com/melek2232/-portfolio.git portfolio
cd portfolio/auto-ranging-voltmeter/src/voltmeter
# Open voltmeter.ino in the Arduino IDE, select "Arduino UNO", and upload.
```

Serial Monitor at **9600 baud**:

```
Voltage: 12.35 V  (Range: 1:50)
```

## Calibration

Measure a known reference voltage on each range and adjust the constants near the top of `voltmeter.ino`:

```cpp
const float CAL_OFFSET_V = 0.0f;  // additive offset, in volts
const float CAL_GAIN     = 1.0f;  // multiplicative correction
```

## Known Limitations and Roadmap

- [ ] **Multiplexer overvoltage.** The CD4051 sits after the dividers, so all four taps are always connected to its
      inputs, whichever channel is selected. A tap must never exceed the CD4051 supply (5 V): without protection, the
      1:1 tap limits the input to about 5 V and the 1:10 tap to about 50 V. To reach 100 V, clamp each tap to the supply
      through a series resistor (Schottky diodes), or switch on the input side instead of after the dividers.
- [ ] **No galvanic isolation**: not for mains-connected circuits.
- [ ] **Hardware validation**: measure a built prototype against a reference meter on each range and publish the results.
- [ ] Update the Proteus capture to the divider values in this README.
- [ ] Local display (LCD/TFT) or Modbus/RS-485 output; automated multi-point calibration.

## Repository Structure

```
auto-ranging-voltmeter/
├── README.md
├── CHANGELOG.md
├── LICENSE
├── src/voltmeter/voltmeter.ino      # firmware
├── test/
│   ├── host_test.cpp                # 20 host tests
│   ├── run_tests.sh
│   └── stubs/                       # mocked Arduino, Wire and ADS1115 headers
└── docs/
    ├── schematic.png                # Proteus capture
    └── schematic-notes.md           # wiring, bill of materials, ADS1115 limits
```

## Acknowledgments

Carried out during my observation internship at **Sagemcom**, supervised by **M. Abd El Krim Ayari**, as part of the
Electrical Engineering curriculum at **École Nationale d'Ingénieurs de Tunis (ENIT)**, summer 2025.

## License

Released under the [MIT License](LICENSE).

<sub>Parts of the code and documentation were written with AI assistance (Claude).</sub>
