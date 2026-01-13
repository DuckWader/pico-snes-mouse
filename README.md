# Pico SNES Mouse

[🇷🇺 Русская версия](README_RU.md)

USB HID Mouse to SNES Mouse/Gamepad adapter firmware for Raspberry Pi Pico (RP2040).

Connect any standard USB mouse to your Super Nintendo! Play Mario Paint, use mouse in supported games, or use the gamepad mode for games that don't support mouse.

**📢 Project by [Музей Вычислительной Техники Дмитрия Бачило](https://t.me/retro_museum)**  


## Features

- **Dual Mode Operation**:
  - **Mouse Mode**: Full SNES Mouse emulation (32-bit protocol)
  - **Gamepad Mode**: SNES controller emulation (16-bit protocol)
- **Mode Switching**: Hold middle mouse button for 3 seconds to toggle modes
- **USB Host**: Supports any USB HID mouse via built-in USB controller
- **Visual Feedback**: WS2812 LED status indication
- **Adjustable Sensitivity**: Three speed settings (slow/medium/fast)

## LED Status

| Mode | LED Color |
|------|-----------|
| Mouse mode, SLOW speed | 🟢 Green (solid) |
| Mouse mode, MEDIUM speed | 🟡 Yellow (solid) |
| Mouse mode, FAST speed | 🔴 Red (solid) |
| Gamepad mode | 🟢 Green (blinking 4Hz) |
| No USB mouse connected | 🔴 Red (slow blinking) |
| USB error | 🟡 Yellow (solid) |

## Controls

### Mouse Mode
- **Move mouse** → Move cursor
- **Left button** → Left click
- **Right button** → Right click
- **Middle button (click)** → Cycle sensitivity (slow → medium → fast)
- **Middle button (hold 3 sec)** → Switch to Gamepad mode

### Gamepad Mode
- **Move mouse** → D-pad (with axis filtering to avoid diagonals)
- **Left button** → A button
- **Right button** → B button
- **Scroll wheel up** → X button
- **Scroll wheel down** → Y button
- **Middle button (click)** → Start button (held for 1 second)
- **Middle button (hold 3 sec)** → Switch to Mouse mode

## Hardware Requirements

- **MCU**: Raspberry Pi Pico or compatible RP2040 board
- **USB Mouse**: Any standard USB HID mouse (wired)
- **SNES Console**: Original SNES/Super Famicom
- **Level Shifter**: Recommended for 3.3V ↔ 5V conversion

## Pin Configuration

| Signal | GPIO | Direction | Description |
|--------|------|-----------|-------------|
| SNES DATA | GPIO9 | Output | Serial data to SNES |
| SNES LATCH | GPIO10 | Input | Latch strobe from SNES |
| SNES CLOCK | GPIO13 | Input | Clock from SNES |
| WS2812 LED | GPIO16 | Output | Status LED |
| USB | Built-in | - | Uses board's USB connector |

## SNES Controller Port Pinout

```
    ______________________________
   | (1) (2) (3) (4) | (5) (6) (7)\  
   |_________________|____________/

Pin 1: +5V
Pin 2: CLOCK  → GPIO13
Pin 3: LATCH  → GPIO10
Pin 4: DATA   ← GPIO9
Pin 7: GND
```

## Connection Diagram

![Connection Diagram](docs/connection_diagram.png)

*Detailed wiring diagram showing RP2040 to SNES controller port connections*

## Building

### Prerequisites

1. **Pico SDK** (set `PICO_SDK_PATH` environment variable)
   ```bash
   git clone https://github.com/raspberrypi/pico-sdk.git
   cd pico-sdk
   git submodule update --init
   export PICO_SDK_PATH=/path/to/pico-sdk
   ```
2. **ARM GCC Toolchain** ([Download](https://developer.arm.com/tools-and-software/open-source-software/developer-tools/gnu-toolchain/gnu-rm))
3. **CMake** (3.13+)
4. **Ninja** or **Make**

### Clone Repository

```bash
git clone https://github.com/YOUR_USERNAME/pico-snes-mouse.git
cd pico-snes-mouse/firmware
```

### Build Commands

```bash
mkdir build && cd build
cmake .. -G Ninja
ninja pico_snes_mouse_adapter
```

### Output Files

- `pico_snes_mouse_adapter.uf2` - Main firmware (USB Host via built-in controller)
- `pico_snes_mouse_test.uf2` - Interactive test firmware (via USB serial)

### Flashing

1. Hold **BOOTSEL** button on Pico
2. Connect to PC via USB
3. Release BOOTSEL - Pico appears as USB drive
4. Copy `.uf2` file to the drive
5. Pico reboots automatically

## Test Firmware

The test firmware (`pico_snes_mouse_test.uf2`) allows testing via USB serial (115200 baud):

| Command | Action |
|---------|--------|
| `G` | Switch to Gamepad mode |
| `P` | Switch to Mouse mode |
| `L/l` | Left button press/release (A in gamepad) |
| `R/r` | Right button press/release (B in gamepad) |
| `M/m` | Middle button press/release |
| `w/a/s/d` | Movement / D-pad |
| `n` | Scroll up / X button |
| `,` | Scroll down / Y button |
| `?` | Show status |
| `h` | Help |

## Configuration

Edit `src/config.h` or pass CMake defines:

| Option | Default | Description |
|--------|---------|-------------|
| `SNES_DATA_PIN` | 9 | DATA output GPIO |
| `SNES_LATCH_PIN` | 10 | LATCH input GPIO |
| `SNES_CLOCK_PIN` | 13 | CLOCK input GPIO |
| `SNES_DATA_INVERT` | 1 | Invert DATA line (for level shifters) |
| `WS2812_PIN` | 16 | LED GPIO |

## Level Shifting

⚠️ **RP2040 GPIO is 3.3V. SNES uses 5V logic.**

Recommended: Use bidirectional level shifter (TXS0108E or similar).

## Compatible Games

### Mouse Mode
- Mario Paint
- Mario & Wario
- Cannon Fodder
- Civilization
- SimCity

### Gamepad Mode
- Any SNES game

## Troubleshooting

| Problem | Solution |
|---------|----------|
| LED doesn't light up | Check WS2812 wiring, verify GPIO16 |
| Mouse not detected | Try different mouse, check USB connection |
| Wrong cursor direction | Enable `INVERT_X`/`INVERT_Y` in config.h |
| All gamepad buttons pressed | Check `SNES_DATA_INVERT` setting |
| SNES doesn't recognize device | Verify level shifter, check DATA/LATCH/CLOCK wiring |

## License

MIT License - See [LICENSE](LICENSE) file.

## Credits

**Project by [Музей Вычислительной Техники Дмитрия Бачило](https://t.me/retro_museum)**  
Computer History Museum in Novosibirsk, Russia (ul. Lavrent'eva 6, open Saturdays 15:00-18:00)

**Libraries:**
- [TinyUSB](https://github.com/hathach/tinyusb) - USB Host stack
- [Pico SDK](https://github.com/raspberrypi/pico-sdk) - RP2040 framework
