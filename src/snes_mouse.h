/**
 * @file snes_mouse.h
 * @brief SNES Mouse emulation interface
 * 
 * This module emulates the SNES Mouse protocol on the Super Nintendo
 * controller port. It responds to LATCH and CLOCK signals from the console
 * and outputs mouse data on the DATA line.
 * 
 * ============================================================================
 * SNES CONTROLLER PROTOCOL
 * ============================================================================
 * 
 * The SNES uses a 3-wire protocol for controllers:
 * 
 * LATCH (Input):  Strobe signal from console to latch current state
 * CLOCK (Input):  Clock signal from console to shift out data
 * DATA  (Output): Serial data from controller to console
 * 
 * Timing:
 * 1. Console pulls LATCH high for ~12µs
 * 2. On LATCH falling edge, first data bit appears on DATA
 * 3. Console generates CLOCK pulses (16 for gamepad, 32 for mouse)
 * 4. Data is read on CLOCK rising edge
 * 5. Data changes on CLOCK falling edge
 * 
 * SNES polls at ~60Hz (16.67ms period), though this can vary.
 * 
 * ============================================================================
 * SNES MOUSE DATA FORMAT (32 bits, 4 bytes)
 * ============================================================================
 * 
 * Bits are transmitted LSB first within each byte.
 * Bytes are transmitted in order: Byte0, Byte1, Byte2, Byte3.
 * 
 * BYTE 0: Signature/Status (always 0x00 - indicates mouse connected)
 *   Bit 0-7: 0x00 (all zeros, mouse signature)
 * 
 * BYTE 1: Buttons and Speed
 *   Bit 7: 0 (unused/reserved)
 *   Bit 6: 0 (unused/reserved)
 *   Bit 5-4: Speed setting (00=slow, 01=medium, 10=fast)
 *   Bit 3: 0 (unused)
 *   Bit 2: 0 (unused)
 *   Bit 1: Right button (0=pressed, 1=released)
 *   Bit 0: Left button (0=pressed, 1=released)
 * 
 * BYTE 2: Y Movement
 *   Bit 7: Y sign (1=up/negative, 0=down/positive)
 *   Bit 6-0: Y magnitude (0-127)
 * 
 * BYTE 3: X Movement
 *   Bit 7: X sign (1=left/negative, 0=right/positive)
 *   Bit 6-0: X magnitude (0-127)
 * 
 * IMPORTANT: Button logic is ACTIVE LOW (0=pressed, 1=released).
 * This is opposite of typical USB HID where 1=pressed.
 * 
 * Movement encoding:
 * - Magnitude is absolute value (0-127)
 * - Sign bit indicates direction
 * - This is NOT two's complement!
 * 
 * Example: Moving right by 50 units
 *   X = 0b00110010 (sign=0 positive/right, magnitude=50)
 * 
 * Example: Moving left by 50 units
 *   X = 0b10110010 (sign=1 negative/left, magnitude=50)
 */

#ifndef SNES_MOUSE_H
#define SNES_MOUSE_H

#include <stdint.h>
#include <stdbool.h>
#include "usb_host_mouse.h"

// =============================================================================
// TYPES
// =============================================================================

/**
 * @brief SNES Mouse speed settings
 */
typedef enum {
    SNES_SPEED_SLOW   = 0,  // 00 binary
    SNES_SPEED_MEDIUM = 1,  // 01 binary
    SNES_SPEED_FAST   = 2   // 10 binary
} snes_speed_t;

/**
 * @brief SNES Mouse 32-bit data packet
 * 
 * Stored as 4 bytes for clarity, transmitted LSB first.
 */
typedef struct {
    uint8_t byte0;      // Signature (0x00)
    uint8_t byte1;      // Buttons + Speed
    uint8_t byte2;      // Y movement
    uint8_t byte3;      // X movement
} snes_mouse_packet_t;

/**
 * @brief SNES Mouse statistics
 */
typedef struct {
    volatile uint32_t latch_count;              // Total LATCH events
    volatile uint32_t clock_count;              // Total CLOCK pulses
    volatile uint32_t frame_count;              // Complete frames (32 clocks after latch)
    volatile uint32_t overrun_count;            // Frames with >32 clocks
    volatile uint32_t clocks_while_latch_high;  // CLOCKs during LATCH=HIGH (sensitivity cycles)
} snes_stats_t;

// =============================================================================
// PUBLIC API
// =============================================================================

/**
 * @brief Initialize SNES Mouse emulation
 * 
 * Sets up GPIO pins for LATCH, CLOCK (inputs) and DATA (output).
 * Configures interrupts for LATCH and CLOCK handling.
 */
void snes_mouse_init(void);

/**
 * @brief Update SNES Mouse state from USB mouse data
 * 
 * Converts USB mouse data (buttons, dx, dy) to SNES Mouse format.
 * Call this regularly (e.g., in main loop) to update pending data.
 * The actual transmission happens on LATCH from the console.
 * 
 * @param buttons Current button state
 * @param dx X movement (signed, will be clamped to -127..+127)
 * @param dy Y movement (signed, will be clamped to -127..+127)
 */
void snes_mouse_update(mouse_buttons_t buttons, int32_t dx, int32_t dy);

/**
 * @brief Set mouse speed
 * 
 * @param speed Speed setting (0=slow, 1=medium, 2=fast)
 */
void snes_mouse_set_speed(snes_speed_t speed);

/**
 * @brief Get current mouse speed
 * 
 * @return Current speed setting
 */
snes_speed_t snes_mouse_get_speed(void);

/**
 * @brief Cycle to next speed setting
 * 
 * Cycles through slow -> medium -> fast -> slow...
 */
void snes_mouse_cycle_speed(void);

/**
 * @brief Get SNES statistics
 * 
 * @return Copy of statistics structure
 */
snes_stats_t snes_get_stats(void);

/**
 * @brief Check if LATCH occurred recently
 * 
 * Returns true if LATCH occurred since last call.
 * Used for LED flash indication.
 * 
 * @return true if LATCH occurred since last call
 */
bool snes_latch_occurred(void);

/**
 * @brief Get the last transmitted packet (for debugging)
 * 
 * @return Copy of last transmitted packet
 */
snes_mouse_packet_t snes_get_last_packet(void);

#endif // SNES_MOUSE_H

