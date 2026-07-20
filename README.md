# 🛰️ MINISAT-1 Flight Computer & Ground Station

MINISAT-1 is a complete, custom-built On-Board Computer (OBC) and Ground Station (GS) architecture designed for model rockets and miniature spaceframes. The system emphasizes robust state-machine logic, high-speed binary telemetry, and offline remote control.

** 🌐 [View the Project Portfolio Page](https://sasha081205.github.io/minisat-1/)** 

## 📐 System Architecture

The project is split into two distinct hardware nodes:
1. **OBC (Arduino Mega):** Handles real-time flight dynamics using an MPU6050 IMU. It runs a deterministic state machine to track the mission phase (from liftoff to landing) and transmits packed binary telemetry structs over UART.
2. **Ground Station (ESP32-S3):** Acts as a bridge. It intercepts the binary telemetry, runs an independent Wi-Fi Access Point, and serves a live, offline HTML/JS dashboard for flight directors to monitor G-forces and send uplink commands.

## 🔌 Hardware Connections

### Microcontroller Bridge (UART)
*Ensure a common ground. Use a level shifter or voltage divider for the Mega's TX line, as the Mega operates at 5V and the ESP32 at 3.3V.*
* **Mega TX1 (Pin 18)** ➡️ **ESP32 RX (Pin 18)** *(Level shifter recommended)*
* **Mega RX1 (Pin 19)** ⬅️ **ESP32 TX (Pin 5)**
* **Mega GND** ↔️ **ESP32 GND**

### OBC Peripherals (Arduino Mega)
* **MPU6050 IMU:** I2C (SDA -> Pin 20, SCL -> Pin 21), VCC (5V), GND
* **LCD 16x2 (I2C):** I2C (SDA -> Pin 20, SCL -> Pin 21), VCC (5V), GND
* **Buzzer:** Digital Pin 8
* **Capacitive Touch Sensor:** Digital Pin 2 (INPUT_PULLUP)
* **External Status LED:** Digital Pin 12

## 📚 Required Libraries

**For Arduino Mega (OBC):**
* `Wire.h` (Standard)
* `Adafruit_MPU6050` by Adafruit
* `Adafruit_Sensor` by Adafruit
* `LiquidCrystal_I2C` by Frank de Brabander

**For ESP32-S3 (Ground Station):**
* `WiFi.h` (Standard ESP32)
* `WebServer.h` (Standard ESP32)
* `HardwareSerial.h` (Standard ESP32)

## 🚀 Mission State Machine (Operation Modes)

The OBC operates autonomously based on IMU acceleration data, progressing through the following phases:
1. **STANDBY:** Boot complete, waiting for physical touch/arming command.
2. **ARMED:** Systems hot. Waiting for launch command or liftoff detection.
3. **ASCENT:** Motor burn / active vertical acceleration detected. 
4. **APOGEE:** Zero-G or deceleration detected at the peak of the trajectory.
5. **DESCENT:** Parachute deployment phase.
6. **LANDED:** Stabilization at ~1G detected. Triggers a high-frequency recovery beacon (buzzer) to locate the hardware.
7. **ABORT:** Manual override state. Halts autonomous transitions and resets the mission after 5 seconds.
