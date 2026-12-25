# Self-balancing robot: STM32 + FreeRTOS

A two-wheeled robot that must keep moving its wheels to stay upright, like a broom balanced on a hand. The firmware is written in C for an STM32L4S5 and organised in real-time tasks with **FreeRTOS**.

<p align="center"><a href="images/demo.mp4"><img src="images/demo.gif" width="300" alt="The real robot standing on its two wheels while it turns"></a></p>
<p align="center"><b>The real robot, balancing on its own</b> · <a href="images/demo.mp4">▶ Watch the 22-second video</a></p>

## Project at a glance

| | |
|---|---|
| **Problem** | A two-wheeled robot falls in a fraction of a second if nothing corrects it |
| **Solution** | Measure the tilt, then drive the wheels under the robot 200 times per second |
| **Key idea** | The control task has the highest priority: safety, USB and measurements can never delay it |
| **Technologies** | STM32L4S5, FreeRTOS, C, Kalman filter, PID control, MATLAB, Python |
| **Works in simulation** | 31 of 31 checks pass with the robot's own C code |
| **On the real robot** | Stays upright without falling ([22 s video](images/demo.mp4)) |
| **Authors** | Melek Chourabi and Mohamed Gabsi, ENIT, 2026/2027 |

---

## Contents

1. [How it balances](#how-it-balances)
2. [Hardware](#hardware)
3. [Software: four FreeRTOS tasks](#software-four-freertos-tasks)
4. [Results](#results)
5. [Build and run](#build-and-run)
6. [Files and documents](#files-and-documents)
7. [Next steps](#next-steps)

## How it balances

Every 5 ms, the control task repeats the same steps:

| Step | What happens | Why |
|---|---|---|
| 1. Measure | Read the accelerometer and gyroscope | They describe how the robot is leaning and turning |
| 2. Estimate the tilt | A **Kalman filter** combines both sensors | The accelerometer is noisy and the gyroscope drifts; together they give a reliable angle |
| 3. Estimate speed and position | A model of the robot, corrected by the wheel sensors | The motors have no precise encoders |
| 4. Compute the correction | **PID** on the tilt, plus a speed and position correction | The robot stays upright and also returns to where it started |
| 5. Drive the motors | PWM through the L298N driver | The wheels move under the robot |

If the robot leans more than 45°, or if the sensor, the battery or the program fails, the motors are switched off.

## Hardware

<p align="center"><img src="images/wiring.png" width="800" alt="Wiring diagram: STM32 board, L298N driver, two motors, two wheel sensors, battery"></p>
<p align="center"><sub>Complete wiring of the robot (labels in French)</sub></p>

| Part | Model | Role |
|---|---|---|
| Board | B-L4S5I-IOT01A (STM32L4S5, 120 MHz) | Runs the firmware |
| Motion sensor | LSM6DSL, on the board | Accelerometer and gyroscope |
| Motor driver | L298N | Powers the two motors |
| Motors | 2 TT gear motors, 1:48 | Move the wheels |
| Wheel sensors | 2 LM393 slot sensors, 20-slot discs | Measure the distance travelled |
| Battery | 2S LiPo | Power supply |

## Software: four FreeRTOS tasks

| Task | Priority | Runs | Role |
|---|---|---|---|
| ControlTask | 6 (highest) | every 5 ms | The five steps above |
| SupervisorTask | 4 | every 20 ms | Start and stop, fall detection, battery, watchdog |
| CommandTask | 3 | when USB data arrives | Receives new PID gains from MATLAB |
| TelemetryTask | 2 | every 20 ms | Sends measurements to MATLAB |

| FreeRTOS mechanism | Used for |
|---|---|
| 2 queues | Latest robot state; button presses |
| 1 mutex | Only one task writes to the USB port at a time |
| 1 binary semaphore | Signals the end of a USB transmission |
| 1 stream buffer | Bytes received over USB |
| 1 task notification | Wakes the control task when the sensor has been read |

<p align="center"><img src="images/freertos-architecture.png" width="900" alt="The four tasks, the interrupts and the objects that connect them"></p>

In the code, each use of FreeRTOS has a tag such as `[RTOS-5]`, explained in the [code document](docs/code-and-freertos-explained-fr.pdf).

## Results

### On the real robot

With the final tuning, the robot stays upright without falling: the [video](images/demo.mp4) shows 22 seconds on its two wheels, connected to the PC over USB. The curve below comes from an earlier tuning session.

![Tilt of the real robot over 8 s](images/real-robot-balancing.png)

*Earlier trial, before the final tuning: tilt in degrees over 8 seconds, with an average lean of about 4° and a fast shake at about 14 Hz. Another trial with those settings ended in a fall after about 7 s.*

### In simulation

![Maximum tilt after a push for 16 simulated robots](images/robustness.png)

*Maximum tilt after the same push, for 16 simulated robots that differ from the model (heavier, weaker motors, lower battery...). 14 of them stay up. Labels in French; "chute" means it fell.*

<details>
<summary>Animation of the simulated robot after a push</summary>

![Simulated robot recovering after a push](images/simulation.gif)

</details>

## Build and run

**Before the first power-up, lift the wheels off the ground.**

1. In STM32CubeIDE: **File > Import > Existing Projects into Workspace**, then select the `firmware` folder.
2. Set the board orientation and motor directions in `App/Inc/robot_setup.h`.
3. Build and run. Keep the robot still for 2 s, then hold it upright until the LED stays on.

Without CubeIDE: run `make` in `firmware`, then copy `build/balbot_lite.bin` to the board's USB drive.

To run the 31 checks on a PC (needs gcc):

```bash
cd firmware
pip install numpy scipy
python tools/verify_firmware.py
```

## Files and documents

| Path | Content |
|---|---|
| [`docs/technical-report-fr.pdf`](docs/technical-report-fr.pdf) | Full technical report, 35 pages (French) |
| [`docs/code-and-freertos-explained-fr.pdf`](docs/code-and-freertos-explained-fr.pdf) | Every function and FreeRTOS mechanism explained (French) |
| [`docs/verification.md`](docs/verification.md) | Detail of the 31 checks (French) |
| [`firmware/App`](firmware/App) | The robot's own code: 14 source files |
| [`firmware/matlab`](firmware/matlab) | Gain tuning and recording |
| [`firmware/tools`](firmware/tools) | Robot model and PC checks |
| [`hardware_test`](hardware_test) | Separate program that tests the sensor, motors and wheel sensors |

## Next steps

- [ ] Record the tilt again with the final tuning, to compare with the earlier curve
- [ ] Measure the gear play and motor delay, and add them to the model

FreeRTOS, the STM32 HAL and CMSIS keep their own licences, included in their folders.

---

**Melek Chourabi** · Electrical Engineering, ENIT · [More projects in the portfolio](../README.md)
