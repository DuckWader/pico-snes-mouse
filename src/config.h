/**
 * @file config.h
 * @brief Configuration defines for Pico SNES Mouse
 * 
 * This file contains all configurable parameters for the adapter.
 * Pin assignments, timing parameters, and feature toggles are defined here.
 * 
 * Most of these can be overridden via CMakeLists.txt compile definitions.
 */

#ifndef CONFIG_H
#define CONFIG_H

// =============================================================================
// PIN CONFIGURATION
// =============================================================================

/**
 * SNES Controller Port Pins
 * 
 * These connect to the SNES controller port connector.
 * Default assignment uses GPIO2-4 which are close together.
 * 
 * IMPORTANT: RP2040 GPIO is 3.3V. SNES uses 5V logic.
 * Use appropriate level shifters or verify that your SNES console
 * accepts 3.3V as logic high on DATA line.
 */
#ifndef SNES_LATCH_PIN
#define SNES_LATCH_PIN      10  // Input: Latch strobe from SNES (active high pulse)
#endif

#ifndef SNES_CLOCK_PIN
#define SNES_CLOCK_PIN      13  // Input: Clock from SNES (data shifts on falling edge)
#endif

#ifndef SNES_DATA_PIN
#define SNES_DATA_PIN       9   // Output: Serial data to SNES
#endif

/**
 * WS2812 (NeoPixel) LED Pin
 * Default is GPIO16 (matches Raspberry Pi Pico onboard LED on some boards)
 */
#ifndef WS2812_PIN
#define WS2812_PIN          16
#endif

/**
 * USB Configuration
 * 
 * Using built-in USB controller (dedicated USB pins on RP2040 chip).
 * These pins are hardwired to the USB connector on the board and
 * are not accessible as GPIO pins.
 * 
 * No GPIO pin configuration needed for USB.
 */

// =============================================================================
// SNES DATA LINE CONFIGURATION
// =============================================================================

/**
 * SNES_OPEN_DRAIN
 * 
 * 0 = Push-pull output mode
 *     - GPIO directly drives DATA line high/low
 *     - Simpler, but requires bidirectional level shifter
 * 
 * 1 = Open-drain mode with external pull-up
 *     - GPIO pulls DATA low (through level shifter) or floats (input mode)
 *     - External pull-up on SNES side pulls to 5V when not driven
 *     - Safer for mixing 3.3V and 5V systems
 */
#ifndef SNES_OPEN_DRAIN
#define SNES_OPEN_DRAIN     0
#endif

/**
 * SNES_DATA_INVERT
 * 
 * Inverts the DATA line output.
 * Set to 1 if your level shifter or circuit inverts the signal.
 * 
 * 0 = Normal (1 on GPIO = HIGH on SNES DATA)
 * 1 = Inverted (1 on GPIO = LOW on SNES DATA)
 */
#ifndef SNES_DATA_INVERT
#define SNES_DATA_INVERT    1   // Enable for testing - set to 0 if not needed
#endif

/**
 * DATA_IDLE_HIGH
 * 
 * Defines the idle state of DATA line when not actively transmitting.
 * For SNES: DATA is typically idle high (1).
 */
#define DATA_IDLE_HIGH      1

// =============================================================================
// AXIS INVERSION
// =============================================================================

/**
 * INVERT_X / INVERT_Y
 * 
 * USB HID mouse and SNES Mouse may have different axis conventions.
 * Set to 1 to invert the respective axis.
 * 
 * Standard USB: +X = right, +Y = down
 * SNES Mouse: +X = right, +Y = down (typically)
 * 
 * If cursor moves opposite to mouse movement, toggle these.
 */
#ifndef INVERT_X
#define INVERT_X            0
#endif

#ifndef INVERT_Y
#define INVERT_Y            0
#endif

// =============================================================================
// MOUSE SPEED SETTING
// =============================================================================

/**
 * DEFAULT_SPEED
 * 
 * SNES Mouse speed setting (sensitivity).
 * 0 = Slow
 * 1 = Medium
 * 2 = Fast
 * 
 * Can be changed at runtime via middle button (if implemented).
 */
#ifndef DEFAULT_SPEED
#define DEFAULT_SPEED       1
#endif

// =============================================================================
// TIMING CONFIGURATION
// =============================================================================

/**
 * SNES Timing Parameters
 * 
 * SNES controller polling rate: ~60 Hz (16.67 ms period)
 * LATCH pulse width: ~12 µs
 * CLOCK period: ~12 µs (6 µs high, 6 µs low)
 * 
 * DATA must be stable before CLOCK falling edge (setup time)
 * and held until after CLOCK rising edge (hold time).
 */
#define SNES_LATCH_MIN_US       6       // Minimum valid latch pulse width
#define SNES_CLOCK_PERIOD_US    12      // Expected clock period
#define SNES_BITS_MOUSE         32      // SNES Mouse sends 32 bits (4 bytes)
#define SNES_BITS_GAMEPAD       16      // SNES Gamepad sends 16 bits (for reference)

/**
 * USB Host Timing
 */
#define USB_POLL_INTERVAL_MS    1       // USB HID polling interval
#define USB_ENUM_TIMEOUT_MS     5000    // USB enumeration timeout

/**
 * Watchdog/Safety Timeouts
 */
#define MOUSE_TIMEOUT_MS        1000    // No HID report timeout
#define MAX_CLOCKS_PER_FRAME    64      // Reset if too many clocks received

// =============================================================================
// LED COLORS (RGB values 0-255)
// =============================================================================

#define LED_BRIGHTNESS          32      // Global brightness scale (0-255)

// Status colors
#define LED_COLOR_NO_MOUSE      0xFF, 0x00, 0x00    // Red: No USB mouse
#define LED_COLOR_CONNECTED     0x00, 0xFF, 0x00    // Green: Mouse connected and active
#define LED_COLOR_LATCH         0x00, 0x00, 0xFF    // Blue: SNES latch pulse (brief flash)
#define LED_COLOR_ERROR         0xFF, 0xFF, 0x00    // Yellow: USB/HID error
#define LED_COLOR_OFF           0x00, 0x00, 0x00    // Off

// =============================================================================
// DEBUG OPTIONS
// =============================================================================

/**
 * DEBUG_UART
 * Enable UART debug output (GPIO0/1)
 */
// #define DEBUG_UART

/**
 * STATS_ENABLED
 * Enable statistics counters for debugging
 */
#define STATS_ENABLED           1

#endif // CONFIG_H

