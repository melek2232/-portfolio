# Self-balancing robot: STM32L4S5 + FreeRTOS

Two-wheeled self-balancing robot (mobile inverted pendulum) built on the ST B-L4S5I-IOT01A board. Firmware in C with **FreeRTOS**, PID control at 200 Hz, Kalman filter and MATLAB tuning over USB.

**Authors:** Melek Chourabi and Mohamed Gabsi, ENIT (École Nationale d'Ingénieurs de Tunis), 2026-2027

> **Status: work in progress.** All 31 simulation checks pass. The real robot has balanced for a full 8 s recording, but it still shakes at about 14 Hz and can fall.

<p align="center"><img src="images/simulation.gif" width="640" alt="Animation: the simulated robot starts tilted, stands up, then recovers after a push"></p>
<p align="center"><sub>Simulation running the robot's own C code: it starts tilted, then recovers after a push.</sub></p>

## On the real robot

![Real robot balancing for 8 s](images/real-robot-balancing.png)

*Tilt angle of the real robot (degrees) over 8 s.*

## Hardware

| Part | Model |
| --- | --- |
| Board | B-L4S5I-IOT01A (STM32L4S5, Cortex-M4F, 120 MHz) |
| IMU | LSM6DSL, on the board (I2C) |
| Motor driver | L298N |
| Motors | 2 TT gear motors, 1:48 |
| Wheel sensors | 2 LM393 slot sensors, 20-slot discs |
| Battery | 2S LiPo |

![Wiring diagram](images/wiring.png)

## FreeRTOS architecture

| Task | Priority | Wakes up | Role |
| --- | --- | --- | --- |
| ControlTask | 6 | every 5 ms | IMU, Kalman, observer, PID, PWM |
| SupervisorTask | 4 | every 20 ms | state machine, safety, battery, watchdog |
| CommandTask | 3 | on USB data | PID gains over USB |
| TelemetryTask | 2 | every 20 ms | CSV data to MATLAB |

The tasks communicate through 2 queues, 1 stream buffer, 1 mutex, 1 binary semaphore and 1 direct task notification. In the code, each use has a tag such as `[RTOS-5]`, explained in the code document.

![FreeRTOS architecture](images/freertos-architecture.png)

## Files

| Path | Content |
| --- | --- |
| [`docs/technical-report-fr.pdf`](docs/technical-report-fr.pdf) | Technical report, 35 pages (French) |
| [`docs/code-and-freertos-explained-fr.pdf`](docs/code-and-freertos-explained-fr.pdf) | Every function and FreeRTOS mechanism explained (French) |
| [`docs/verification.md`](docs/verification.md) | Results of the 31 checks (French) |
| [`firmware`](firmware) | Robot firmware, MATLAB tuning scripts and PC verification |
| [`hardware_test`](hardware_test) | Separate program that tests the IMU, motors and wheel sensors |

## Build and flash

1. In STM32CubeIDE: File > Import > Existing Projects into Workspace, then select the `firmware` folder.
2. Set the board orientation and motor directions in `App/Inc/robot_setup.h`.
3. Build and run.

Without CubeIDE, run `make` in the same folder and copy `build/balbot_lite.bin` to the board's USB drive.

Lift the wheels off the ground for the first power-up.

## Check on a PC

```
cd firmware
python tools/verify_firmware.py
```

This compiles the robot's own C code for the PC and runs it against a simulated robot. It needs gcc, and `pip install numpy scipy`.

![Robustness to model errors](images/robustness.png)

*Maximum tilt after the same push, for 16 simulated robots that differ from the model. 14 of them stay up.*

## Third-party code

FreeRTOS, the STM32 HAL and CMSIS keep their own licences, included in their folders.

---

**Melek Chourabi** · Electrical Engineering, ENIT · [More projects in the portfolio](../README.md)
