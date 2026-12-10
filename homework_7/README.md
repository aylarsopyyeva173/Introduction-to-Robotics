# Sensor Arcade – Space Runner

## 1. Project Overview

Sensor Arcade is an interactive mini arcade game developed using an ESP32 microcontroller and several electronic components.

The main objective of the game is to control a player character and avoid incoming asteroids. The player can move between two rows using a joystick or by tilting the MPU6050 sensor.

The game includes a scoring system, three lives, sound effects, and an ultrasonic-based shield mechanism. The game becomes progressively faster as the player's score increases.

## 2. Hardware Components

The project uses the following components:

| Component | Purpose |
|---|---|
| ESP32 | Main microcontroller |
| 16x2 LCD Display | Displays the game |
| Joystick Module | Controls player movement |
| HC-SR04 Ultrasonic Sensor | Activates the shield |
| MPU6050 | Tilt-based movement |
| Passive Buzzer | Sound effects |
| Connecting Wires | Electrical connections |
| Breadboard | Circuit assembly |

## 3. Pin Connections

The following table shows the GPIO configuration used in the project.

### LCD Display (4-bit mode)

| LCD Pin | ESP32 GPIO |
|---|---|
| RS | GPIO 23 |
| E | GPIO 22 |
| D4 | GPIO 21 |
| D5 | GPIO 19 |
| D6 | GPIO 18 |
| D7 | GPIO 17 |

### Joystick

| Joystick Pin | ESP32 GPIO |
|---|---|
| VRx | GPIO 34 |
| Vry | GPIO 35 |
| SW | GPIO 32 |

### HC-SR04 Ultrasonic Sensor

| Sensor Pin | ESP32 GPIO |
|---|---|
| TRIG | GPIO 25 |
| ECHO | GPIO 26 |

### MPU6050

| MPU6050 Pin | ESP32 GPIO |
|---|---|
| SDA | GPIO 4 |
| SCL | GPIO 5 |

I2C Address: 0x68

### Buzzer

| Buzzer Pin | ESP32 GPIO |
|---|---|
| Signal | GPIO 13 |

## 4. How the Game Works

When the system starts, the LCD displays the start screen. The player presses the joystick button to begin the game.

The player controls a character that can move between two rows. Asteroids approach from the right side of the display.

The player must avoid collisions. Each collision reduces the number of available lives. The game ends when all three lives are lost.

When an asteroid is successfully avoided, the player's score increases. As the score increases, the asteroid movement becomes faster.

The ultrasonic sensor provides an additional shield mechanism. When an object is detected within the configured distance, the shield is activated temporarily.

The MPU6050 also allows the player to control movement by tilting the sensor.

## 5. Main Features

- Two-row player movement.
- Joystick-based control.
- MPU6050 tilt-based control.
- Three-life system.
- Real-time score tracking.
- Animated asteroid obstacles.
- Increasing game difficulty.
- Ultrasonic sensor-based temporary shield.
- Buzzer sound effects for collisions, points, and shield activation.
- Start screen and Game Over screen.
- Restart functionality.

## 6. Game Logic and Calculations

### Scoring System

The score increases by one every time an asteroid passes the player.

### Adaptive Game Speed

The game speed depends on the player's score.

The movement interval is calculated using:

`speed = 300 - (score / 5) * 25`

The minimum movement interval is limited to 120 milliseconds.

### Ultrasonic Distance Measurement

The HC-SR04 measures distance using the duration of the echo signal.

The distance is calculated using:

`distance (cm) = echo duration (microseconds) / 58`

When the measured distance is 20 cm or less, the shield can be activated.

## 7. Software and Development Environment

- Programming Language: C++
- Framework: ESP-IDF
- Microcontroller: ESP32
- Development Environment: Visual Studio Code
- Build System: PlatformIO

The program uses ESP32 GPIO, ADC, I2C, LEDC, FreeRTOS, and timer functions.

The game loop continuously updates the player movement, asteroid position, collision detection, sound effects, sensors, and LCD display.

## 8. Circuit Diagram and Project Photos

This section contains the circuit schematic and photographs of the assembled hardware.

- Circuit schematic: To be added.
- Hardware assembly: To be added.
- LCD display during gameplay: To be added.
- Final project setup: To be added.

## 9. Source Code

The complete source code is available in this repository.

Main source file:

`main/main.cpp`

The code contains the LCD driver, joystick configuration, ultrasonic sensor functions, MPU6050 communication, buzzer control, game logic, and main application loop.

## 10. Demonstration Video

A demonstration video showing the assembled hardware and the game functionality will be provided here.

(https://github.com/aylarsopyyeva173/Introduction-to-Robotics/blob/main/homework_7/WhatsApp%20Video%202026-12-10%20at%208.17.13%20PM.mp4)

## 11. Conclusion

Sensor Arcade combines embedded programming, sensor integration, and interactive game development in one project.

It demonstrates how different hardware components can communicate with an ESP32 to create a real-time interactive system. The project also uses non-blocking timing techniques to manage multiple functions simultaneously.
