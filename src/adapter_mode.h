/**
 * @file adapter_mode.h
 * @brief Adapter mode management (Mouse / Gamepad)
 * 
 * This module manages switching between SNES Mouse and SNES Gamepad modes.
 * 
 * Mode switching:
 * - In Mouse mode: Hold middle button for 3 seconds → switch to Gamepad mode
 * - In Gamepad mode: Hold middle button for 3 seconds → switch to Mouse mode
 * 
 * Gamepad mode mapping:
 * - Mouse movement → D-pad (with deadzone filter)
 * - Left button → A
 * - Right button → B
 * - Scroll up → X
 * - Scroll down → Y
 * - Middle click (release) → Start
 */

#ifndef ADAPTER_MODE_H
#define ADAPTER_MODE_H

#include <stdint.h>
#include <stdbool.h>
#include "usb_host_mouse.h"
#include "snes_gamepad.h"

// =============================================================================
// TYPES
// =============================================================================

/**
 * @brief Adapter operating mode
 */
typedef enum {
    ADAPTER_MODE_MOUSE,     // SNES Mouse emulation (32 bits)
    ADAPTER_MODE_GAMEPAD    // SNES Gamepad emulation (16 bits)
} adapter_mode_t;

// =============================================================================
// CONFIGURATION
// =============================================================================

// Time to hold middle button to switch modes (milliseconds)
#define MODE_SWITCH_HOLD_TIME_MS    3000

// Movement threshold for D-pad activation (mouse units per frame)
#define DPAD_MOVEMENT_THRESHOLD     3

// Axis filter - ignore minor axis if ratio to major axis is less than this
// E.g., 0.3 means if |minor| < |major| * 0.3, ignore minor axis
#define DPAD_AXIS_FILTER_RATIO      0.4f

// Minimum duration for D-pad button press (milliseconds)
// Ensures buttons stay pressed for at least this time even if movement stops
#define DPAD_MIN_PRESS_DURATION_MS  50

// =============================================================================
// PUBLIC API
// =============================================================================

/**
 * @brief Initialize adapter mode management
 * 
 * Initializes both mouse and gamepad modules.
 * Starts in mouse mode by default.
 */
void adapter_mode_init(void);

/**
 * @brief Get current adapter mode
 * 
 * @return Current mode (ADAPTER_MODE_MOUSE or ADAPTER_MODE_GAMEPAD)
 */
adapter_mode_t adapter_mode_get(void);

/**
 * @brief Set adapter mode
 * 
 * @param mode New mode to set
 */
void adapter_mode_set(adapter_mode_t mode);

/**
 * @brief Process adapter mode logic
 * 
 * Call this regularly from main loop.
 * Handles:
 * - Mode switch detection (long press middle button)
 * - Mouse to gamepad button mapping
 * - Movement to D-pad conversion
 * 
 * @param mouse Current mouse state
 * @param wheel Current wheel state
 */
void adapter_mode_update(mouse_state_t *mouse, mouse_wheel_t *wheel);

/**
 * @brief Check if mode switch is in progress
 * 
 * @return true if middle button is being held for mode switch
 */
bool adapter_mode_switch_pending(void);

/**
 * @brief Get progress of mode switch (0-100%)
 * 
 * @return Progress percentage (0 if not switching)
 */
uint8_t adapter_mode_switch_progress(void);

/**
 * @brief Convert mouse state to gamepad buttons
 * 
 * @param mouse Current mouse state
 * @param wheel Current wheel state
 * @param dx Accumulated X movement
 * @param dy Accumulated Y movement
 * @return Gamepad button state
 */
gamepad_buttons_t mouse_to_gamepad(mouse_state_t *mouse, mouse_wheel_t *wheel, 
                                    int32_t dx, int32_t dy);

#endif // ADAPTER_MODE_H

