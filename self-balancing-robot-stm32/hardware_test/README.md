# balbot_test: hardware test for the self-balancing robot

A separate program, not the robot firmware. You flash it on the STM32L4S5
board, it tests every piece of hardware and sends the full report to the PC
over the ST-LINK USB cable (virtual serial port, 115200 baud 8N1). After that it
shows the live values 5 times a second. When everything is `[ OK ]`, flash the
robot firmware again (`../firmware`).

**Before you start:** put the robot on a box with the wheels in the air. The
motors spin by themselves during the test.

## 1. Flash it (choose one)

- **Easiest:** plug in the board's ST-LINK USB connector. A drive called
  `DIS_L4IOT` appears. Drag `prebuilt/balbot_test.bin` onto it. The board
  restarts with the test program.
- **CubeIDE:** File > Import > Existing Projects into Workspace > choose the
  `hardware_test` folder > Finish. Then Project > Build, and Run.
- **Command line:** `make` builds `build/balbot_test.bin`.

## 2. Read the report on the PC (choose one)

- **Script (colours, saved log, keys):**
  ```
  pip3 install pyserial
  python3 tools/hw_test_monitor.py
  ```
  On Windows, open a terminal **in the `balbot_test` folder** and type
  `pip install pyserial` then `python tools\hw_test_monitor.py`.
  It finds the ST-LINK port by itself. You can also give it, for example
  `/dev/tty.usbmodem1103` (Mac) or `COM5` (Windows).
- **Mac terminal:** `screen /dev/tty.usbmodem* 115200` (quit with Ctrl-A then K).
- **CubeIDE:** Window > Show View > Console > Command Shell Console > Serial
  Port, 115200.

Press the black **RESET** button on the board to start the test from the beginning.

## 3. What is tested, in order

| Test | Pass when |
|---|---|
| USB / serial port | you can read the messages |
| Clock | 120 MHz |
| IMU LSM6DSL (I2C2 PB10/PB11) | WHO_AM_I = 0x6A |
| IMU reading | > 150 readings in 1 s, no I2C error |
| Accelerometer | gravity between 9.0 and 10.6 m/s²; also shows which axis points up |
| Gyroscope | drift < 8.6 °/s and noise < 2.9 °/s (robot not moving) |
| Battery (A0 = PC5, divider ×3) | ≥ the low limit; "not measured" if nothing is wired to A0 |
| Robot settings in flash | info only; the test program reads them and never changes them |
| LED1 / LED2 | blink 3 times, check by eye |
| Blue button B2 (PC13) | press it within 10 s |
| Each motor, forward then backward, 1.5 s at 3 V | no I2C errors while it runs (otherwise motor noise), the gyro feels the vibration |
| Speed sensor of each motor | pulses arrive on the right pin (OUT1/OUT2 motor → PA0, OUT3/OUT4 motor → PA6), with the wheel rpm |

The last line is `RESULT ok=.. fail=.. info=..`. The script shows it as a
green or red box. Each `[FAIL]` line says what to check.

Things only you can check, which the report reminds you of:
- the wheel really spins **forward** when the report says "EN AVANT" (if it
  spins backward, swap that motor's two wires on OUT1/OUT2 or OUT3/OUT4);
- which channel drives the **left** wheel (seen from behind). If it is channel
  B, the robot firmware fixes it with the command `m x`.

## 4. Keys

| Key | Action |
|---|---|
| `r` | run the full test again (the blue button does the same) |
| `m` | motor test only |
| `a` / `b` | channel A / B forward for 2 s, with pulses and rpm |
| `p` | pins held fixed 8 s per channel, to measure with a multimeter |
| `l` | live values on/off |
| `h` | help |

With the script: type the key then press Enter. `q` quits and saves the log
(`hw_test_YYYYMMDD_HHMMSS.txt`).

Example live line:
```
LIVE roues A 0 B 0 tr/min | fronts A 120 B 118 | D0 A=1 B=0 | acc 0.1 -0.1 9.8 | gyro 0.1 -0.2 0.0 | batt 7.62 V | bouton -
```
Turn a wheel by hand: its count goes up. If both counts go up, or the wrong
one does, the D0 wires are swapped or crossed.

## 5. Motor strength (are the motors as strong as the model?)

Wheels in the air, battery on, speed sensors working. Type `a` (Enter), then `b`
(Enter). Each motor runs 2 s at 3.0 V, then the monitor shows a highlighted line:

```
>>> VITESSE ROUE voie A : 98 tr/min a 3 V  -> OK (modele : environ 111 tr/min)
```

If it says "pas de mesure : aucun front", the speed sensor does not count: fix it
first (section 4), there is no speed without it.

| Wheel speed at 3.0 V | Meaning |
| --- | --- |
| 90 to 110 tr/min | as the model (about 111 tr/min without friction) |
| below 75 tr/min | motors more than 30 % weaker than the model: in simulation the robot then falls whatever the gains. Use a 3S battery or a TB6612 driver (0.3 V loss instead of 1.8 V) |

The two motors should be within about 10 % of each other.

## 6. Back to the robot

Flash `balbot_lite.bin` (or `balbot_pid.bin`): drag it onto `DIS_L4IOT`, or Run the
project in CubeIDE. The robot's saved gains are still there: the test program
never writes to flash.

## Files

- `Test/Src/hwtest.c`: the whole test (no FreeRTOS, one simple loop)
- `Test/Inc/app_config.h`, `config.h`: the same pins and settings as the robot
  (copied from the robot firmware; if you change the driver or the sensors there, copy
  them here too)
- `Core/`: the same CubeMX setup as the robot (pins, I2C2, TIM2, USART1, ADC1)
- `tools/hw_test_monitor.py`: the PC script
- `prebuilt/balbot_test.bin`: ready-to-flash program (L298N, TT motors, 20-slot discs)
