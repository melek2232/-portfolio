<p align="center">
  <img src="assets/banner.jpg" alt="Melek Chourabi, embedded systems, robotics and electronics">
</p>

<p align="center">
  <a href="https://github.com/melek2232/-portfolio/actions/workflows/ci.yml"><img src="https://github.com/melek2232/-portfolio/actions/workflows/ci.yml/badge.svg" alt="CI status"></a>
  <img src="https://img.shields.io/badge/projects-9-1f6fb2?style=flat-square" alt="9 projects">
  <a href="https://www.linkedin.com/in/chourabi-melek-62291a182"><img src="https://img.shields.io/badge/LinkedIn-0A66C2?style=flat-square" alt="LinkedIn"></a>
  <a href="mailto:melekchourabi@gmail.com"><img src="https://img.shields.io/badge/Email-444444?style=flat-square" alt="Email"></a>
</p>

# Melek Chourabi: engineering portfolio

I build things where **electronics, firmware and software meet**: robots, instruments, connected sensors and embedded vision. I am a final-year
electrical engineering student at **ENIT** (École Nationale d'Ingénieurs de Tunis, Tunisia).

## 📋 All projects at a glance

| Project | What it does | Main technologies | Status |
|---|---|---|---|
| [ROS 2 lidar robot](ros2-lidar-robot/README.md) | Maps a room while being driven from a PC | ROS 2, Raspberry Pi, Arduino | Mapping works on the robot; navigation in simulation |
| [Self-balancing robot](self-balancing-robot-stm32/README.md) | Stays upright on two wheels | STM32, FreeRTOS, C, PID | Balances on the real robot (video) |
| [ROS 2 System Builder](ros2-system-builder/README.md) | Generates a ROS 2 workspace from a diagram | JavaScript, Python, ROS 2 | In development |
| [Motor control in the Linux kernel](https://github.com/melek2232/beaglebone-pwm-motor-rt) | Controls a motor's speed every millisecond | C, Linux kernel, BeagleBone | Code and documentation available |
| [Inventory cart](inventory-cart-rpi-yolo/README.md) | Counts stock with a camera and a barcode scanner | Python, YOLOv8, SolidWorks | Code, tests and CAD available |
| [EEG emotion recognition](eeg-emotion-cnn/README.md) | Predicts low or high emotion ratings from brain signals | Python, PyTorch, SciPy | Trained on real data; modest but above chance on unseen people |
| [Wireless sensor monitor](ble-mqtt-sensor-monitor/README.md) | Displays and records sensor data live | BLE, MQTT, Node-RED | Working, data recorded |
| [Cable cut detector](cable-cut-detection-pfa/README.md) | Sounds an alarm when a cable is cut | Analog design, PIC, KiCad | Board built and measured |
| [Auto-ranging voltmeter](auto-ranging-voltmeter/README.md) | Measures millivolts to about 100 V | Arduino, ADS1115, Proteus | Firmware and schematic available |

Each project page starts with the same summary: the problem, my solution, the key idea, the technologies and what works today. The details follow: how it works, results, how to run it and next steps.

---

## 🚀 Projects

<table>
  <tr>
    <td width="50%" valign="top">
      <a href="ros2-lidar-robot/README.md"><img src="assets/card-robot.jpg" alt="The robot with its YDLIDAR X2"></a>
      <h3>🤖 <a href="ros2-lidar-robot/README.md">ROS 2 lidar robot</a></h3>
      <p>Raspberry Pi 5 + Arduino Mega + YDLIDAR X2. Live SLAM mapping, a PC web panel and a safety layer between every command and the motors. Lidar-odometry navigation validated in simulation.</p>
      <p><sub>ROS 2 Jazzy · slam_toolbox · Nav2 · Python · C++ · Arduino · Docker<br>Running on the real robot; offline test suite in CI.</sub></p>
    </td>
    <td width="50%" valign="top">
      <a href="self-balancing-robot-stm32/README.md"><img src="assets/card-balancing.png" alt="The self-balancing robot standing on its two wheels"></a>
      <h3>⚖️ <a href="self-balancing-robot-stm32/README.md">Self-balancing robot</a></h3>
      <p>Two-wheeled inverted pendulum on an STM32L4S5. Four FreeRTOS tasks, 200 Hz PID control, Kalman filter and live gain tuning from MATLAB over USB. Built with Mohamed Gabsi.</p>
      <p><sub>STM32 · FreeRTOS · C · Kalman filter · PID · MATLAB<br>Balances on the real robot, <a href="self-balancing-robot-stm32/images/demo.mp4">22 s video</a>; 31/31 simulation checks pass.</sub></p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <a href="ros2-system-builder/README.md"><img src="assets/card-builder.png" alt="ROS 2 System Builder editor with a PLC station example"></a>
      <h3>🧩 <a href="ros2-system-builder/README.md">ROS 2 System Builder</a> <sub>🚧 in development</sub></h3>
      <p>No-code graphical tool: draw nodes, topics, services and actions, then download a ready-to-build ROS 2 workspace for a Raspberry Pi. Industrial drivers (Modbus, CAN, MQTT) and custom message types.</p>
      <p><sub>ROS 2 · rclpy · rosidl · JavaScript · Bash · Modbus · CAN · MQTT<br>Tested on real ROS 2 Jazzy; hardware validation in progress. <a href="https://github.com/melek2232/ros2-system-builder">Source repository</a></sub></p>
    </td>
    <td width="50%" valign="top">
      <a href="https://github.com/melek2232/beaglebone-pwm-motor-rt"><img src="assets/card-beaglebone.png" alt="Block diagram of the real-time motor control kernel module"></a>
      <h3>⏱️ <a href="https://github.com/melek2232/beaglebone-pwm-motor-rt">Real-time motor control in the Linux kernel</a></h3>
      <p>Kernel module for the BeagleBone Black: a 1 kHz real-time thread reads a knob, measures the motor speed from encoder interrupts and drives the PWM, in open loop or with a PI controller. It logs its own latency.</p>
      <p><sub>C · Linux kernel module · PREEMPT_RT · Device Tree · PWM · Python<br>Own repository, documentation in French.</sub></p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <a href="inventory-cart-rpi-yolo/README.md"><img src="assets/card-cart.png" alt="Inventory cart CAD"></a>
      <h3>🛒 <a href="inventory-cart-rpi-yolo/README.md">Intelligent inventory cart</a></h3>
      <p>SolidWorks-designed cart with a Raspberry Pi verifier: camera object counting (YOLOv8 / ONNX) cross-checked in real time with barcode scans.</p>
      <p><sub>Raspberry Pi 5 · ONNX Runtime · OpenCV · Tkinter · SolidWorks · pytest</sub></p>
    </td>
    <td width="50%" valign="top">
      <a href="ble-mqtt-sensor-monitor/README.md"><img src="assets/card-mqtt.jpg" alt="Node-RED dashboard with live sensor data"></a>
      <h3>📡 <a href="ble-mqtt-sensor-monitor/README.md">Wireless sensor monitor (BLE + MQTT)</a></h3>
      <p>Arduino Nano 33 BLE Sense → BLE → Raspberry Pi gateway → Mosquitto → Node-RED dashboard. Motion, temperature, humidity and pressure at 1 Hz, with 70 minutes of logged data.</p>
      <p><sub>MQTT · Mosquitto · BLE · Node-RED · Python (bleak, paho) · Arduino</sub></p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <a href="cable-cut-detection-pfa/README.md"><img src="assets/card-pfa.jpg" alt="Cable cut detection board"></a>
      <h3>⚠️ <a href="cable-cut-detection-pfa/README.md">Cable cut detection system</a></h3>
      <p>Detects the disappearance of a 25 kHz supervision signal and raises a buzzer + LED alarm. Two architectures compared: discrete analog and PIC12F675, with a KiCad PCB.</p>
      <p><sub>KiCad · PIC12F675 · analog design · oscilloscope measurements</sub></p>
    </td>
    <td width="50%" valign="top">
      <a href="auto-ranging-voltmeter/README.md"><img src="assets/card-voltmeter.png" alt="Voltmeter schematic"></a>
      <h3>🔌 <a href="auto-ranging-voltmeter/README.md">Auto-ranging digital voltmeter</a></h3>
      <p>Arduino UNO + ADS1115 (16-bit) + CD4051 multiplexer. Automatic selection among 4 divider ratios (1:1 to 1:100), with hysteresis and over-range detection. Built during an internship at SAGEMCOM.</p>
      <p><sub>Arduino · I²C · analog front-end · Proteus</sub></p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <a href="eeg-emotion-cnn/README.md"><img src="assets/card-eeg.png" alt="From EEG recordings to spectrograms, a small CNN and a low or high answer"></a>
      <h3>🧠 <a href="eeg-emotion-cnn/README.md">EEG emotion recognition with a CNN</a></h3>
      <p>Turns brain signals from the DREAMER database into spectrogram images, then classifies valence, arousal and dominance with a 59,938-parameter CNN. Tested on people never seen in training.</p>
      <p><sub>Python · PyTorch · SciPy · signal processing · deep learning<br>AUC 0.62 for valence and 0.61 for dominance on unseen people (chance: 0.50).</sub></p>
    </td>
  </tr>
</table>

---

## 🛠️ Skills

| Domain | What I work with | Where I used it |
|---|---|---|
| 🤖 **Robotics** | ROS 2, SLAM and navigation (slam_toolbox, Nav2), differential-drive kinematics, safety layers | [lidar robot](ros2-lidar-robot/README.md), [System Builder](ros2-system-builder/README.md) |
| 🎛️ **Control** | PID and PI control, Kalman filter, modelling and simulation, MATLAB | [balancing robot](self-balancing-robot-stm32/README.md), [BeagleBone motor control](https://github.com/melek2232/beaglebone-pwm-motor-rt) |
| 🔌 **Embedded systems** | STM32 with FreeRTOS, Arduino, Raspberry Pi, PIC, Linux kernel modules, PWM, I²C, serial links | [balancing robot](self-balancing-robot-stm32/README.md), [BeagleBone motor control](https://github.com/melek2232/beaglebone-pwm-motor-rt), [lidar robot](ros2-lidar-robot/README.md), [cable cut detector](cable-cut-detection-pfa/README.md) |
| ⚡ **Electronics** | Analog circuits, signal conditioning, ADC measurement, PCB design, bench measurement | [cable cut detector](cable-cut-detection-pfa/README.md), [voltmeter](auto-ranging-voltmeter/README.md) |
| 💻 **Software** | Python, C, C++ basics, computer vision (YOLOv8, ONNX Runtime), Docker, Git, automated tests | [inventory cart](inventory-cart-rpi-yolo/README.md), [lidar robot](ros2-lidar-robot/README.md), [System Builder](ros2-system-builder/README.md) |
| 🧠 **Signal processing and deep learning** | Filtering, spectrograms, CNNs in PyTorch, evaluation without data leakage | [EEG emotion recognition](eeg-emotion-cnn/README.md) |
| 📡 **Networks and IoT** | MQTT, Bluetooth Low Energy, Node-RED, Modbus, CAN | [sensor monitor](ble-mqtt-sensor-monitor/README.md), [System Builder](ros2-system-builder/README.md) |
| 📐 **Design tools** | KiCad, Proteus, SolidWorks, STM32CubeIDE, LaTeX, functional specifications | [cable cut detector](cable-cut-detection-pfa/README.md), [voltmeter](auto-ranging-voltmeter/README.md), [inventory cart](inventory-cart-rpi-yolo/README.md) |

---

## 🧭 What I am looking for

Internships and projects in **robotics, embedded systems and automation**. If one of these projects interests you, write to me at [melekchourabi@gmail.com](mailto:melekchourabi@gmail.com) or on [LinkedIn](https://www.linkedin.com/in/chourabi-melek-62291a182).

<p align="center"><sub>Repository layout: one folder per project, each with its own README. Two projects also have their own repository. Every push runs the tests of the lidar robot, the balancing robot and the inventory cart.</sub></p>
