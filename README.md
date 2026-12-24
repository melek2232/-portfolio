<p align="center">
  <img src="assets/banner.jpg" alt="Melek Chourabi, embedded systems, robotics and electronics">
</p>

<p align="center">
  <a href="https://github.com/melek2232/-portfolio/actions/workflows/ci.yml"><img src="https://github.com/melek2232/-portfolio/actions/workflows/ci.yml/badge.svg" alt="CI status"></a>
  <img src="https://img.shields.io/badge/projects-8-1f6fb2?style=flat-square" alt="8 projects">
  <a href="https://www.linkedin.com/in/chourabi-melek-62291a182"><img src="https://img.shields.io/badge/LinkedIn-0A66C2?style=flat-square" alt="LinkedIn"></a>
  <a href="mailto:melekchourabi@gmail.com"><img src="https://img.shields.io/badge/Email-444444?style=flat-square" alt="Email"></a>
</p>

# Melek Chourabi: engineering portfolio

I build things where **electronics, firmware and software meet**: robots, instruments, connected sensors and embedded vision. I am a final-year
electrical engineering student at **ENIT** (École Nationale d'Ingénieurs de Tunis, Tunisia).

**Short on time? Start here:**

| If you are interested in | Look at |
|---|---|
| 🤖 Robotics | [ROS 2 lidar robot](ros2-lidar-robot/README.md): live mapping on the real robot, driven from a PC panel; click-to-go navigation validated in simulation |
| ⚙️ Firmware and control | [Self-balancing robot](self-balancing-robot-stm32/README.md): FreeRTOS on STM32, with the control code tested on a simulated robot |
| 🧩 Software tools | [ROS 2 System Builder](ros2-system-builder/README.md): draw a robot system, download the code |
| 🔌 Electronics | [Cable cut detector](cable-cut-detection-pfa/README.md): from schematic to a working board |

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
      <a href="self-balancing-robot-stm32/README.md"><img src="self-balancing-robot-stm32/images/simulation.gif" alt="Animation: the simulated robot recovers after a push"></a>
      <h3>⚖️ <a href="self-balancing-robot-stm32/README.md">Self-balancing robot</a> <sub>🚧 in development</sub></h3>
      <p>Two-wheeled inverted pendulum on an STM32L4S5. Four FreeRTOS tasks, 200 Hz PID control, Kalman filter and live gain tuning from MATLAB over USB. Built with Mohamed Gabsi.</p>
      <p><sub>STM32 · FreeRTOS · C · Kalman filter · PID · MATLAB<br>Animation: simulation running the robot's C code. 31/31 checks pass; tuning on the real robot in progress.</sub></p>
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
</table>

---

## 🛠️ Skills

| Domain | What I work with |
|---|---|
| 🤖 **Robotics** | ROS 2 (nodes, TF, launch, lifecycle), SLAM and navigation (slam_toolbox, Nav2), differential-drive kinematics, safety layers (dead-man, e-stop, obstacle stop), PID control and Kalman filtering |
| 🔌 **Embedded / hardware** | STM32 (HAL, FreeRTOS tasks, queues, mutexes and semaphores), Raspberry Pi (GPIO, camera), Arduino (I²C, PWM, serial protocols), H-bridge motor drivers, PIC12F675, ADCs and analog front-ends, digital logic (FSMs) |
| 💻 **Software** | Python (Tkinter, pyserial, pytest), C for microcontrollers and Linux kernel modules, computer vision (YOLOv8, ONNX Runtime), Docker, Git and CI |
| 📡 **Networks / IoT** | MQTT (Mosquitto, paho-mqtt, topics and QoS), Bluetooth Low Energy (GATT, notifications), Node-RED dashboards, JSON telemetry |
| 📐 **Design tools** | KiCad, Proteus, SolidWorks, MATLAB, STM32CubeIDE, LaTeX / TikZ, functional specifications (bête à cornes, pieuvre) |

---

## 🧭 What I am looking for

Internships and projects in **robotics, embedded systems and automation**. If one of these projects interests you, write to me at [melekchourabi@gmail.com](mailto:melekchourabi@gmail.com) or on [LinkedIn](https://www.linkedin.com/in/chourabi-melek-62291a182).

<p align="center"><sub>Repository layout: one folder per project, each with its own README. Two projects also have their own repository. Every push runs the tests of the lidar robot, the balancing robot and the inventory cart.</sub></p>
