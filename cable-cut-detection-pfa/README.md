# Cable Cut Detection System

> **Detects the interruption of a monitored cable by watching for a 25 kHz supervision signal, and raises a local
> audible and visual alarm when it disappears. Two architectures were designed and compared: a discrete analog/logic
> circuit and a PIC12F675 microcontroller circuit on a custom KiCad PCB.**

<p align="center">
  <img src="images/final-prototype.jpg" width="420" alt="Assembled PIC12F675 detection board">
</p>
<p align="center"><b>The assembled PIC12F675 board</b></p>

**Context:** Projet de fin d'année II (PFA), 2nd year Electrical Engineering, **ENIT**, defended on 2 May 2026.
Team of 2 with **Mohamed Achref Cherni**, supervised by **M. Ferid Kourda** (ENIT) and
**M. Lotfi Mohamed Derrouiche** (industrial supervisor).

**My part:** the microcontroller architecture: the PIC12F675 circuit and its detection logic, and the KiCad
schematic and PCB. My teammate designed the discrete analog architecture. The signal-conditioning stage is shared by both.

---

## Overview

A 25 kHz / 1 V supervision signal is injected into the monitored cable. As long as the cable is intact, the receiver
sees the signal. When the signal disappears for longer than a set delay, the system declares the cable cut and turns on
a buzzer and an LED.

Requirements from the specification:

- detect a cut automatically, without an operator;
- reject the 50 Hz mains component and low-frequency disturbances;
- limit false alarms;
- keep consumption low enough for battery operation;
- use low-cost standard components.

---

## Architecture

Both solutions share the same conditioning stage, then differ in how they decide that the signal is gone.

```text
 monitored cable ─► LC high-pass filter (≈ 22.5 kHz) ─► Greinacher ×4 voltage multiplier ─┬─► Solution 1: analog / logic
                                                                                            └─► Solution 2: PIC12F675
```

| Stage | Solution 1: analog / logic | Solution 2: PIC12F675 (my part) |
|---|---|---|
| Detection | 2N7000 MOSFET | RC "memory" + voltage divider + PIC ADC |
| Decision | 74HCT132 Schmitt-trigger gates (astable) + TLC555 monostable | threshold on the ADC reading (85 counts) |
| Alarm driver | NPN transistor → buzzer + LED | 2N2222 → buzzer + LED |
| Programmable | no | yes (XC8, MPLAB IDE) |

### Common conditioning stage

- **LC high-pass filter.** C1 = C2 = 100 nF in series (50 nF) with L = 1 mH gives a cut-off of
  1 / (2π √(LC)) ≈ 22.5 kHz: the 50 Hz component is strongly attenuated and the 25 kHz signal passes.
- **Greinacher voltage quadrupler.** Two cascaded doubler stages raise the small 25 kHz signal (ideally to 4 × Vpeak)
  so it can drive the detector. Schottky diodes keep the forward-voltage losses low.

### Solution 1: analog / logic circuit

<p align="center">
  <img src="images/analog-schematic.png" width="760" alt="Schematic of the analog/logic solution: filter, multiplier, 2N7000, 74HCT132, TLC555 and alarm driver">
</p>
<p align="center"><b>Analog/logic solution (schematic from the project report)</b></p>

<p align="center">
  <img src="images/analog-prototype.png" width="360" alt="Analog board as built">
</p>
<p align="center"><b>Analog board as built</b></p>

### Solution 2: PIC12F675 circuit

The conditioned signal charges an RC "memory" capacitor. Its voltage is scaled by a divider and read by the PIC's ADC.
While the signal is present the capacitor stays charged; when it disappears the capacitor discharges and the reading
falls below the threshold of 85 ADC counts, which triggers the alarm.

<p align="center">
  <img src="images/digital-schematic.png" width="900" alt="KiCad schematic of the PIC12F675 solution">
</p>
<p align="center"><b>PIC12F675 solution, KiCad schematic</b></p>

---

## PCB

The board was designed in KiCad (schematic, routing, 3D check) and then fabricated and assembled. It includes the
PIC12F675, the conditioning stage, the voltage multiplier, input protection, the alarm driver, the power connections,
an ICSP header for programming and mounting holes.

<table>
  <tr>
    <td width="50%"><img src="images/digital-pcb.png" alt="PCB layout in KiCad"></td>
    <td width="50%"><img src="images/digital-pcb-3d.png" alt="3D view of the PCB in KiCad"></td>
  </tr>
  <tr>
    <td align="center"><sub>PCB layout (KiCad)</sub></td>
    <td align="center"><sub>3D view (KiCad)</sub></td>
  </tr>
</table>

<p align="center">
  <img src="images/prototype-detail.jpg" width="420" alt="The PIC board during a bench test">
</p>
<p align="center"><b>The board during a bench test</b></p>

---

## Measurements

The discharge of the RC memory capacitor was measured on the oscilloscope and compared with the calculation.

<p align="center">
  <img src="images/oscilloscope.png" width="760" alt="Oscilloscope capture of the capacitor discharge">
</p>

| Parameter | Calculated | Measured |
|---|---:|---:|
| Discharge time | 402.4 s | 120 s |
| Time constant τ | 206.8 s | 61.7 s |
| Equivalent discharge resistance | 440 kΩ | 131 kΩ |

The capacitor discharges about 3.4 times faster than calculated. The measured equivalent resistance (131 kΩ) is what
440 kΩ would give in parallel with about 190 kΩ, so the most likely cause is a discharge path left out of the
calculation, such as the voltage divider and the ADC input that load the capacitor. Capacitor leakage and component
tolerances add to it. The detection delay therefore has to be set from the measured τ, not the calculated one.

---

## Tools

KiCad (schematic and PCB) · PSIM and PSpice (simulation) · MPLAB IDE and XC8 (PIC firmware) · oscilloscope and bench
supply (validation)

## Next steps

- Publish the XC8 firmware, the KiCad project and the simulation files in this repository.
- Recalculate the RC memory with the divider load included, and set the detection delay from it.
- Measure the battery consumption of the PIC board in its normal state.

---

## Repository structure

```text
cable-cut-detection-pfa/
├── README.md
└── images/
    ├── analog-schematic.png     # analog / logic circuit (from the report)
    ├── analog-prototype.png     # analog board as built
    ├── digital-schematic.png    # PIC12F675 circuit (KiCad)
    ├── digital-pcb.png          # PCB layout (KiCad)
    ├── digital-pcb-3d.png       # 3D view of the PCB
    ├── final-prototype.jpg      # assembled PIC board
    ├── prototype-detail.jpg     # board during testing
    └── oscilloscope.png         # capacitor discharge on the scope
```

## Author

**Melek Chourabi** · Electrical Engineering, ENIT · [Portfolio](../README.md)

<sub>Parts of the documentation were written with AI assistance (Claude).</sub>
