# Mini Arcade (ESP32)

A small tabletop arcade cabinet with six games, built around an ESP32, a 320x240 TFT screen and a paper-covered case.

![Demo](images/demo.gif)

| Front | Side |
|---|---|
| ![Front view](images/arcade-front.jpg) | ![Side view](images/arcade-side.jpg) |

## Games

| Game | Controls |
|---|---|
| Snake | Arrows to turn |
| Breakout | Left / Right to move, A or Up to launch |
| Tetris | Left / Right to move, A to rotate, Down to fall faster, Up to drop |
| Jumper | A or Up to jump |
| Birdy | A or Up to flap |
| Chicken | Arrows to hop across the road |

## Features

- Game menu with animated icons
- High scores, volume and music setting saved in flash, so they survive a power-off
- Music and sound effects generated in code and played over I2S, in a separate FreeRTOS task
- Full-frame drawing in a sprite buffer to avoid flicker
- Buttons detect at start-up whether they are wired to GND or VCC

## Hardware

- ESP32 dev board (`esp32dev`)
- 320x240 TFT screen with ILI9341 driver (SPI)
- NS4168 I2S audio amplifier and a speaker
- Push buttons

### Wiring

| Part | Signal | ESP32 GPIO |
|---|---|---|
| Screen | MOSI | 23 |
| Screen | SCLK | 18 |
| Screen | CS | 5 |
| Screen | DC | 2 |
| Screen | RST | 4 |
| Audio | BCLK | 26 |
| Audio | LRC | 25 |
| Audio | DIN | 22 |
| Button | Up | 35 |
| Button | Down | 17 |
| Button | Left | 34 |
| Button | Right | 21 |
| Button | A | 16 |
| Button | Menu | 32 |
| Button | Pause | 33 |
| Button | Extra A (optional) | 13 |

GPIO 34 and 35 have no internal pull-up or pull-down, so those two buttons need an external resistor.

## Menu controls

- **Arrows**: choose a game
- **A** or **Pause**: start the game
- **Menu**: music on / off
- **Menu + Up / Down**: volume
- **Pause** in a game: pause. **Menu** in a game: back to the menu

## Build and upload

1. Install [VS Code](https://code.visualstudio.com/) with the PlatformIO extension.
2. Open this folder in VS Code.
3. In `platformio.ini`, set `upload_port` to your own port, or delete that line to detect it automatically.
4. Click **Upload**.

PlatformIO downloads the [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) library by itself. The screen pins are set in `platformio.ini` and the other pins at the top of `src/main.cpp`.

## Case

`patron.html` is a 1:1 template of the case (labels in Greek). Print it on A4 at 100% scale and measure your screen before cutting the window.
