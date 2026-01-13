/**
 * @file snes_gamepad.h
 * @brief SNES Gamepad emulation interface
 * 
 * This module emulates the SNES Gamepad protocol (16 bits).
 * Used when adapter is in gamepad mode.
 * 
 * ============================================================================
 * SNES GAMEPAD DATA FORMAT (16 bits)
 * ============================================================================
 * 
 * Bits are transmitted in order (active LOW - 0=pressed, 1=released):
 *   Bit 0:  B
 *   Bit 1:  Y
 *   Bit 2:  Select
 *   Bit 3:  Start
 *   Bit 4:  Up
 *   Bit 5:  Down
 *   Bit 6:  Left
 *   Bit 7:  Right
 *   Bit 8:  A
 *   Bit 9:  X
 *   Bit 10: L
 *   Bit 11: R
 *   Bits 12-15: Not used (always 1)
 */

#ifndef SNES_GAMEPAD_H
#define SNES_GAMEPAD_H

#include <stdint.h>
#include <stdbool.h>

// =============================================================================
// TYPES
// =============================================================================

/**
 * @brief SNES Gamepad button state
 */
typedef struct {
    bool b;         // B button
    bool y;         // Y button
    bool select;    // Select button
    bool start;     // Start button
    bool up;        // D-pad Up
    bool down;      // D-pad Down
    bool left;      // D-pad Left
    bool right;     // D-pad Right
    bool a;         // A button
    bool x;         // X button
    bool l;         // L shoulder
    bool r;         // R shoulder
} gamepad_buttons_t;

/**
 * @brief SNES Gamepad statistics
 */
typedef struct {
    volatile uint32_t latch_count;      // Total LATCH events
    volatile uint32_t clock_count;      // Total CLOCK pulses
    volatile uint32_t frame_count;      // Complete frames (16 clocks after latch)
} gamepad_stats_t;

// =============================================================================
// PUBLIC API
// =============================================================================

/**
 * @brief Initialize SNES Gamepad emulation
 * 
 * Sets up GPIO pins for LATCH, CLOCK (inputs) and DATA (output).
 * Configures interrupts for LATCH and CLOCK handling.
 */
void snes_gamepad_init(void);

/**
 * @brief Update SNES Gamepad button state
 * 
 * @param buttons Current button state
 */
void snes_gamepad_update(gamepad_buttons_t buttons);

/**
 * @brief Get gamepad statistics
 * 
 * @return Copy of statistics structure
 */
gamepad_stats_t snes_gamepad_get_stats(void);

/**
 * @brief Check if LATCH occurred recently
 * 
 * Returns true if LATCH occurred since last call.
 * Used for LED flash indication.
 * 
 * @return true if LATCH occurred since last call
 */
bool snes_gamepad_latch_occurred(void);

/**
 * @brief Get last transmitted packet (for debugging)
 * 
 * @return 16-bit packet (buttons state)
 */
uint16_t snes_gamepad_get_last_packet(void);

#endif // SNES_GAMEPAD_H

