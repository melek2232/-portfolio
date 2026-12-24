# ⚡ Cable Cut Detection System

> **Real-time embedded system for detecting cable interruption and triggering a local audible and visual alarm.**

<p align="center">
  <img src="images/final-prototype.jpg" width="600">
</p>

<p align="center">
  <b>Final assembled prototype</b>
</p>

---

## Project at a glance

| | |
|---|---|
| **Problem** | Raise an alarm as soon as a monitored cable is cut, whether or not it is energized |
| **Solution** | Send a weak 25 kHz signal through the cable and trigger a buzzer and an LED when it disappears |
| **Key idea** | Two designs share the same input stage and are compared: discrete analog, and a PIC12F675 microcontroller |
| **Technologies** | Analog design, PIC12F675 (XC8), KiCad, PSIM, PSpice |
| **Result** | Board built and measured on the bench |
| **Context** | End-of-year project (PFA), ENIT |

---

## 📌 Overview

This project focuses on the **design, simulation, PCB development, and implementation of a cable-cut detection system** capable of continuously monitoring the integrity of a transmission cable.

The system uses a **25 kHz supervision signal** transmitted through the monitored cable. As long as the cable remains intact, the receiver detects the signal. When the signal disappears beyond a defined detection threshold, the system identifies a cable interruption and activates a **visual and audible alarm**.

The system was designed to operate both **without the cable being energized and under mains voltage**, while maintaining low power consumption for battery-powered operation.

---

## 🎯 Objectives

The main objectives of the project are:

- Detect cable interruption automatically and in real time
- Monitor the presence of a **25 kHz / 1 V supervision signal**
- Filter unwanted low-frequency disturbances
- Detect the disappearance of the supervision signal
- Trigger a **buzzer and LED alarm**
- Reduce false alarms
- Limit energy consumption for battery operation
- Design a low-cost solution using standard electronic components
- Compare a discrete analog/digital solution with a microcontroller-based solution
- Design and manufacture the corresponding PCB

---

## 🏗️ System Architecture

The system was developed using two different detection architectures sharing the same signal-conditioning stage.

### Common Signal-Conditioning Stage

```mermaid
flowchart LR
    A[Monitored cable] --> B[LC filter<br/>25 kHz] --> C[Greinacher ×4<br/>voltage multiplier]
    C --> D[Solution 1<br/>analog / discrete]
    C --> E[Solution 2<br/>PIC12F675]
    D --> F[Buzzer + LED]
    E --> F
```

The input signal is first filtered using an **LC high-pass filter** and then passed through a **Greinacher voltage quadrupler**.

The filter is designed to attenuate the 50 Hz component while allowing the 25 kHz supervision signal to pass.

---

## 🔧 Solution 1 — Analog / Discrete Architecture

The first solution implements the detection and alarm functions using standard analog and digital components without a programmable microcontroller.

### Functional Chain

```mermaid
flowchart LR
    A[Cable] --> B[LC filter] --> C[Greinacher ×4] --> D[2N7000] --> E[74HCT132] --> F[TLC555] --> G[2N2222] --> H[Buzzer + LED]
```

### Complete Circuit

<p align="center">
  <img src="images/analog-schematic.png" width="950">
</p>

<p align="center">
  <b>Complete analog/discrete detection circuit</b>
</p>

<p align="center">
  <img src="images/analog-prototype.png" width="420">
</p>

<p align="center">
  <b>Analog board as built</b>
</p>

### Main Components

| Component | Function |
|---|---|
| LC Filter | 25 kHz signal selection |
| Greinacher ×4 | Voltage multiplication |
| 2N7000 | Signal detection |
| 74HCT132 | Logic / timing stage |
| TLC555 | Monostable timing |
| 2N2222 | Alarm output switching |
| Buzzer | Audible alarm |
| LED | Visual alarm |

---

## 🧠 Solution 2 — PIC12F675 Embedded Architecture

The second solution integrates the detection logic into a **PIC12F675 microcontroller**.

The conditioned signal is stored using an RC stage and measured by the PIC's ADC. A programmable threshold determines whether the supervision signal is still present.

### Functional Chain

```mermaid
flowchart LR
    A[Cable] --> B[LC filter] --> C[Greinacher ×4] --> D[RC memory] --> E[Divider] --> F[PIC12F675 ADC<br/>threshold 85] --> G[2N2222] --> H[Buzzer + LED]
```

### Complete Schematic

<p align="center">
  <img src="images/digital-schematic.png" width="950">
</p>

<p align="center">
  <b>PIC12F675-based detection circuit</b>
</p>

---

## 💻 Firmware

The PIC12F675 firmware was developed using **XC8**.

The microcontroller continuously measures the conditioned signal using its ADC and compares the measured value with a predefined threshold.

The implemented detection threshold is:

```text
THRESHOLD = 85 ADC counts
```

Below the threshold, the signal is considered absent and the alarm starts; above it, the system stays silent.

---

## 📐 Key Electrical Parameters

### Supervision Signal

| Parameter | Value |
|---|---:|
| Frequency | **25 kHz** |
| Amplitude | **1 V** |

### LC Filter

| Parameter | Value |
|---|---:|
| C1 | 100 nF |
| C2 | 100 nF |
| Equivalent capacitance | 50 nF |
| Inductance | 1 mH |
| Calculated cutoff frequency | **≈ 22.5 kHz** |

The calculated cutoff frequency is close to the target supervision frequency of 25 kHz.

---

## ⚡ Greinacher Voltage Quadrupler

The signal-conditioning stage uses a **Greinacher ×4 voltage multiplier**.

The circuit is constructed from two cascaded voltage-doubling stages.

Ideally:

```text
Vout ≈ 4 × Vpeak
```

In the practical circuit, **Schottky diodes** were used to reduce voltage losses caused by diode forward voltage.

---

## 🖥️ PCB Design

The PCB was designed using **KiCad**, starting from the electrical schematic and progressing to PCB routing and 3D visualization.

### PCB Layout

<p align="center">
  <img src="images/digital-pcb.png" width="950">
</p>

<p align="center">
  <b>PCB layout designed with KiCad</b>
</p>

### 3D PCB Model

<p align="center">
  <img src="images/digital-pcb-3d.png" width="700">
</p>

<p align="center">
  <b>3D visualization of the PCB</b>
</p>

The PCB design includes:

- PIC12F675
- Signal-conditioning stage
- Voltage multiplier
- Protection circuitry
- Alarm driver
- Power supply connections
- ICSP programming interface
- Mounting holes

---

## 🔬 Final Hardware

After schematic design, simulation, PCB design, and fabrication, the system was assembled as a physical prototype.

<p align="center">
  <img src="images/final-prototype.jpg" width="600">
</p>

<p align="center">
  <b>Final assembled electronic board</b>
</p>

<p align="center">
  <img src="images/prototype-detail.jpg" width="600">
</p>

<p align="center">
  <b>The board during a test on the bench</b>
</p>

The prototype demonstrates the transition from the theoretical design to a physical hardware implementation.

---

## 📈 Experimental Measurement

Experimental measurements were performed to verify the behavior of the designed circuit.

### Oscilloscope Measurement

<p align="center">
  <img src="images/oscilloscope.png" width="950">
</p>

<p align="center">
  <b>Oscilloscope measurement of the capacitor discharge</b>
</p>

The RC memory stage was analyzed theoretically and experimentally.

| Parameter | Theoretical | Measured |
|---|---:|---:|
| Discharge time | 402.4 s | 120 s |
| Time constant τ | 206.8 s | 61.7 s |
| Equivalent resistance | 440 kΩ | 131 kΩ |

The difference between theoretical and measured values is attributed to real-world effects such as component tolerances, capacitor leakage, input resistance of the following stage, and diode characteristics.

---

## 🧪 Development Workflow

```mermaid
flowchart LR
    A[Requirements] --> B[Calculations] --> C[Simulation<br/>PSIM, PSpice] --> D[Schematic and PCB<br/>KiCad] --> E[Fabrication<br/>and assembly] --> F[Measurements]
```

---

## 🛠️ Technologies & Tools

### Electronics

- Analog Electronics
- Digital Electronics
- Signal Conditioning
- LC Filtering
- Voltage Multipliers
- Transistor Switching
- ADC Measurement
- Embedded Systems
- Battery-Powered Electronics

### Microcontroller

- **PIC12F675**
- Embedded C
- XC8
- ADC
- GPIO
- ICSP

### Software

| Tool | Purpose |
|---|---|
| **KiCad** | Schematic and PCB design |
| **PSIM** | System and circuit simulation |
| **PSpice** | Detailed circuit simulation |
| **MPLAB IDE** | PIC firmware development |

---

## 📚 Skills Developed

Analog and digital circuit design · filtering and signal detection · voltage multipliers · embedded C and ADC measurement on a PIC · circuit simulation · PCB design and routing in KiCad · hardware debugging and bench measurement

---

## 🚀 Possible Future Improvements

Future versions of the system could include:

- Adjustable detection thresholds
- Improved false-alarm rejection
- Lower-power operating modes
- Battery-level monitoring
- More compact PCB design
- Remote alarm notification
- Wireless communication
- Cable fault localization
- Advanced digital signal processing

---

## 📁 Repository Structure

```text
cable-cut-detection-pfa/
├── README.md
└── images/
    ├── analog-schematic.png     # analog / discrete circuit
    ├── analog-prototype.png     # analog board as built
    ├── digital-schematic.png    # PIC12F675 circuit (KiCad)
    ├── digital-pcb.png          # PCB layout (KiCad)
    ├── digital-pcb-3d.png       # 3D view of the PCB
    ├── final-prototype.jpg      # assembled digital board
    ├── prototype-detail.jpg     # board during testing
    └── oscilloscope.png         # capacitor discharge measured on the scope
```

> 📌 The PIC12F675 firmware (XC8), the PSIM / PSpice simulations, the KiCad project files and the project report are not yet
> published in this repository; they will be added.

---

## Author

**Melek Chourabi** · Electrical Engineering, ENIT · [Portfolio](../README.md)
