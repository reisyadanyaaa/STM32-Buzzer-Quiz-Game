
# Smart Buzzer Quiz Game

![STM32](https://img.shields.io/badge/STM32-F411CEU6-blue)
![Language](https://img.shields.io/badge/Language-C-orange)
![Framework](https://img.shields.io/badge/Framework-CMSIS-green)
![Platform](https://img.shields.io/badge/Platform-PlatformIO-red)

## Project Overview

Smart Buzzer Quiz Game merupakan sistem kuis interaktif
berbasis mikrokontroler STM32F411CEU6 yang dirancang
untuk empat peserta dengan mekanisme first-press lockout,
sistem penilaian otomatis, countdown timer, reaction time,
dan antarmuka LCD 16x2.

Sistem dikembangkan menggunakan register-based programming
dengan CMSIS tanpa menggunakan HAL maupun Arduino Framework.

Project ini dikembangkan untuk memenuhi Tugas Besar
Mikroprosesor dan Antarmuka, Program Studi Teknik Komputer,
Telkom University.

## Team Members

Kelompok 5

| Nama | NIM |
|---|---|
| Reisya Danya Tahira | 101032400115 |
| Aksama Widi Nugraha | 101032400164 |
| Haykal Ihsan Raditya | 101032430011 |
| Danu Yoda Lingga Ramadhan | 101032400078 |

## Features

- Four-player quiz system
- First-press lockout mechanism
- External interrupt using EXTI and NVIC
- Automatic player LED indicator
- Countdown timer of 10 seconds
- Reaction time with 1 ms resolution
- Correct answer: +10 points
- Wrong answer: -5 points
- Automatic timeout detection
- Real-time scoreboard
- Leaderboard
- Round counter
- PWM buzzer sound effects
- Startup LED animation
- Moderator button debounce
- Short press reset for next round
- Long press reset for all scores
- LCD 16x2 user interface

## Hardware Components

| Component | Quantity |
|---|---:|
| STM32F411CEU6 Black Pill | 1 |
| LCD 16x2 with I2C PCF8574 | 1 |
| Push Button | 7 |
| LED | 4 |
| LED Current Limiting Resistor | 4 |
| Buzzer Module | 1 |
| ST-LINK V2 | 1 |
| Breadboard | As required |
| Jumper Wire | As required |
| Player Enclosure | 4 |

## Pin Configuration

| Component | STM32 Pin | Function |
|---|---|---|
| Player 1 Button | PA0 | EXTI0 |
| Player 2 Button | PA1 | EXTI1 |
| Player 3 Button | PA2 | EXTI2 |
| Player 4 Button | PA3 | EXTI3 |
| Reset Button | PA4 | GPIO Input |
| Correct Button | PA5 | GPIO Input |
| Wrong Button | PA6 | GPIO Input |
| Player 1 LED | PB0 | GPIO Output |
| Player 2 LED | PB1 | GPIO Output |
| Player 3 LED | PB12 | GPIO Output |
| Player 4 LED | PB13 | GPIO Output |
| Buzzer | PA8 | TIM1_CH1 PWM |
| LCD SCL | PB6 | I2C1 SCL |
| LCD SDA | PB7 | I2C1 SDA |
| ST-LINK SWDIO | PA13 | SWD |
| ST-LINK SWCLK | PA14 | SWD |

All push buttons use internal pull-up resistors
with active-low configuration.

All modules must share a common ground.

Ensure the I2C bus voltage is compatible with the
STM32 pin specifications.

## System Architecture

```mermaid
flowchart LR
    P1[Player 1] --> MCU
    P2[Player 2] --> MCU
    P3[Player 3] --> MCU
    P4[Player 4] --> MCU
    MOD[Moderator Buttons] --> MCU
    MCU[STM32F411CEU6] --> LED[LED Indicators]
    MCU --> LCD[LCD 16x2 I2C]
    MCU --> BUZ[PWM Buzzer]
```

## Game Flow

```mermaid
flowchart TD
    A[System Initialization] --> B[Startup Animation]
    B --> C[Ready to Play]
    C --> D{Player Button Pressed?}
    D -->|No| C
    D -->|Yes| E[Lock Other Players]
    E --> F[Activate LED and Buzzer]
    F --> G[Start Countdown]
    G --> H{Answer Result}
    H -->|Correct| I[Add 10 Points]
    H -->|Wrong| J[Subtract 5 Points]
    H -->|Timeout| K[No Score Change]
    I --> L[Display Scoreboard]
    J --> L
    K --> L
    L --> M{Reset Button}
    M -->|Short Press| C
    M -->|Long Press| N[Reset All Scores]
    N --> C
```

## Peripheral Implementation

| Peripheral | Implementation |
|---|---|
| RCC | Peripheral clock configuration |
| GPIO | Button input and LED output |
| TIM1 | PWM buzzer generation |
| TIM2 | 1 ms system time base |
| EXTI | Player button interrupt |
| NVIC | Interrupt priority and management |
| I2C1 | LCD communication |
| SYSCFG | EXTI port configuration |

## Timer Configuration

### TIM2 - System Timer

| Parameter | Value |
|---|---:|
| Clock Source | HSI 16 MHz |
| Timer Clock | 16 MHz |
| Prescaler | 15 |
| Auto Reload Register | 999 |
| Update Frequency | 1000 Hz |
| Interrupt Period | 1 ms |

Timer frequency calculation:

    f_update = f_timer / ((PSC + 1) * (ARR + 1))

    f_update = 16000000 / (16 * 1000)

    f_update = 1000 Hz

    T_interrupt = 1 / 1000

    T_interrupt = 1 ms

Countdown calculation:

    Countdown = 10000 ticks * 1 ms

    Countdown = 10 seconds

### TIM1 - PWM Buzzer

| Parameter | Value |
|---|---:|
| Timer Clock | 16 MHz |
| Prescaler | 15 |
| ARR | 499 |
| CCR1 | 250 |
| PWM Frequency | 2000 Hz |
| Duty Cycle | 50% |

PWM frequency calculation:

    f_PWM = 16000000 / ((15 + 1) * (499 + 1))

    f_PWM = 2000 Hz

Duty cycle calculation:

    Duty Cycle = CCR1 / (ARR + 1) * 100%

    Duty Cycle = 250 / 500 * 100%

    Duty Cycle = 50%

These values represent the nominal PWM configuration
when a player button is pressed. Other sound effects
use different PWM frequencies.

## LCD Interface

### Standby

    ROUND 01
    READY TO PLAY

### Player Turn

    PLAYER 1 TURN
    TIME LEFT: 10s

### Reaction Time

    PLAYER 1 TURN
    REACT: 325ms

### Correct Answer

    P1 CORRECT +10
    SCORE: 10

### Wrong Answer

    P2 WRONG -5
    SCORE: -5

### Timeout

    P3 TIME OUT
    NO SCORE CHANGE

### Scoreboard

    P1:10 P2:-5
    P3:0 P4:0

### Leaderboard

    LEADER: P1
    SCORE: 10

The LCD values above are illustrative examples.

## Moderator Controls

| Button | Action |
|---|---|
| Correct | Add 10 points |
| Wrong | Subtract 5 points |
| Reset - Short Press | Start next round |
| Reset - Long Press | Reset all scores |

A long press is detected after 2 seconds.

## Software and Development Tools

- Visual Studio Code
- PlatformIO IDE
- CMSIS Framework
- C Programming Language
- ARM GCC Toolchain
- OpenOCD
- ST-LINK V2
- Git and GitHub

## Installation

Clone the repository:

```bash
git clone https://github.com/reisyadanyaaa/STM32-Buzzer-Quiz-Game.git
```

Open the project folder:

```bash
cd STM32-Buzzer-Quiz-Game
```

Open the folder using Visual Studio Code and install
the PlatformIO IDE extension.

## PlatformIO Configuration

```ini
[env:blackpill_f411ce]
platform = ststm32
board = blackpill_f411ce
framework = cmsis
upload_protocol = stlink
debug_tool = stlink
upload_speed = 100
monitor_speed = 9600
```

## Build and Upload

Compile the firmware:

```bash
pio run
```

Upload the firmware using ST-LINK:

```bash
pio run -t upload
```

For Windows PowerShell, if the pio command is not
available in PATH:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -t upload
```

## Functional Testing

| Test | Status |
|---|---|
| Player 1 Button and LED | Passed |
| Player 2 Button and LED | Passed |
| Player 3 Button and LED | Passed |
| Player 4 Button and LED | Passed |
| Player Lockout | Passed |
| LCD Display | Passed |
| PWM Buzzer | Passed |
| Countdown Timer | Passed |
| Reaction Time Display | Passed |
| Correct Answer Scoring | Passed |
| Wrong Answer Scoring | Passed |
| Moderator Reset | Passed |
| Scoreboard | Passed |
| Timeout Detection | Passed |

Functional testing is based on prototype operation.

Timer accuracy and interrupt latency have not been
quantitatively verified using external instruments.

## Repository Structure

```text
STM32-Buzzer-Quiz-Game/
├── src/
│   └── main.c
├── platformio.ini
├── .gitignore
└── README.md
```

## Hardware Documentation

Hardware photographs, wiring diagrams, and demonstration
videos will be added to the repository when available.

## Future Development

- UART communication for external monitoring
- Computer-based scoreboard dashboard
- Wireless player buttons
- Adjustable countdown duration
- Configurable scoring system
- Quantitative timer accuracy measurement
- Interrupt latency measurement

## References

- STM32F411xC/E Datasheet
- STM32F411 Reference Manual RM0383
- ARM Cortex-M4 Technical Documentation
- ARM CMSIS Documentation
- PCF8574 I2C I/O Expander Datasheet
- HD44780 LCD Controller Datasheet

## Project Status

Functional Prototype Completed.

## Acknowledgement

Developed as a final project for the Microprocessor
and Interface course, Computer Engineering,
Telkom University.
