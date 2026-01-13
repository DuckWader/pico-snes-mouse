/**
 * @file adapter_mode.c
 * @brief Adapter mode management implementation
 */

#include "adapter_mode.h"
#include "snes_mouse.h"
#include "snes_gamepad.h"
#include "ws2812_status.h"
#include "pico/stdlib.h"
#include <math.h>

// =============================================================================
// PRIVATE DATA
// =============================================================================

// Current adapter mode
static adapter_mode_t g_mode = ADAPTER_MODE_MOUSE;

// Mode switch state
static bool g_middle_held = false;
static uint32_t g_middle_press_time = 0;
static bool g_mode_switch_pending = false;

// Middle button state for click detection (gamepad mode Start button)
static bool g_last_middle = false;
static bool g_start_pressed = false;
static uint32_t g_start_press_time = 0;

// Scroll wheel state for X/Y buttons
static bool g_x_pressed = false;
static bool g_y_pressed = false;
static uint32_t g_x_press_time = 0;
static uint32_t g_y_press_time = 0;

// D-pad button press tracking (for minimum press duration)
static bool g_dpad_up_pressed = false;
static bool g_dpad_down_pressed = false;
static bool g_dpad_left_pressed = false;
static bool g_dpad_right_pressed = false;
static uint32_t g_dpad_up_press_time = 0;
static uint32_t g_dpad_down_press_time = 0;
static uint32_t g_dpad_left_press_time = 0;
static uint32_t g_dpad_right_press_time = 0;

// Button press duration for scroll->button mapping
#define SCROLL_BUTTON_DURATION_MS   100
// Start button press duration (middle click)
#define START_BUTTON_DURATION_MS    1000

// =============================================================================
// PRIVATE FUNCTIONS
// =============================================================================

/**
 * @brief Apply axis filtering for D-pad
 * 
 * When moving mostly in one direction, filter out small movements
 * in the perpendicular direction to avoid unintended diagonal inputs.
 */
static void apply_axis_filter(int32_t *dx, int32_t *dy) {
    int32_t abs_dx = (*dx >= 0) ? *dx : -*dx;
    int32_t abs_dy = (*dy >= 0) ? *dy : -*dy;
    
    if (abs_dx > abs_dy) {
        // Moving mostly horizontal
        if (abs_dy < (int32_t)(abs_dx * DPAD_AXIS_FILTER_RATIO)) {
            *dy = 0;  // Filter out vertical component
        }
    } else if (abs_dy > abs_dx) {
        // Moving mostly vertical
        if (abs_dx < (int32_t)(abs_dy * DPAD_AXIS_FILTER_RATIO)) {
            *dx = 0;  // Filter out horizontal component
        }
    }
}

/**
 * @brief Re-initialize SNES protocol for current mode
 */
static void reinit_snes_protocol(void) {
    if (g_mode == ADAPTER_MODE_MOUSE) {
        snes_mouse_init();
    } else {
        snes_gamepad_init();
    }
}

// =============================================================================
// PUBLIC API IMPLEMENTATION
// =============================================================================

void adapter_mode_init(void) {
    g_mode = ADAPTER_MODE_MOUSE;
    g_middle_held = false;
    g_middle_press_time = 0;
    g_mode_switch_pending = false;
    g_last_middle = false;
    g_start_pressed = false;
    g_start_press_time = 0;
    g_x_pressed = false;
    g_y_pressed = false;
    g_dpad_up_pressed = false;
    g_dpad_down_pressed = false;
    g_dpad_left_pressed = false;
    g_dpad_right_pressed = false;
    g_dpad_up_press_time = 0;
    g_dpad_down_press_time = 0;
    g_dpad_left_press_time = 0;
    g_dpad_right_press_time = 0;
    
    // Initialize mouse mode by default
    snes_mouse_init();
}

adapter_mode_t adapter_mode_get(void) {
    return g_mode;
}

void adapter_mode_set(adapter_mode_t mode) {
    if (g_mode != mode) {
        g_mode = mode;
        
        // Reset D-pad states when switching modes
        g_dpad_up_pressed = false;
        g_dpad_down_pressed = false;
        g_dpad_left_pressed = false;
        g_dpad_right_pressed = false;
        g_dpad_up_press_time = 0;
        g_dpad_down_press_time = 0;
        g_dpad_left_press_time = 0;
        g_dpad_right_press_time = 0;
        
        reinit_snes_protocol();
    }
}

void adapter_mode_update(mouse_state_t *mouse, mouse_wheel_t *wheel) {
    uint32_t now = to_ms_since_boot(get_absolute_time());
    
    // =========================================================================
    // MODE SWITCH DETECTION (3 second hold)
    // =========================================================================
    
    if (mouse->buttons.middle) {
        if (!g_middle_held) {
            // Middle button just pressed
            g_middle_held = true;
            g_middle_press_time = now;
            g_mode_switch_pending = false;
        } else {
            // Middle button held - check for mode switch
            uint32_t hold_time = now - g_middle_press_time;
            
            if (hold_time >= MODE_SWITCH_HOLD_TIME_MS && !g_mode_switch_pending) {
                // Switch mode!
                g_mode_switch_pending = true;
                
                if (g_mode == ADAPTER_MODE_MOUSE) {
                    adapter_mode_set(ADAPTER_MODE_GAMEPAD);
                } else {
                    adapter_mode_set(ADAPTER_MODE_MOUSE);
                }
            }
        }
    } else {
        // Middle button released
        if (g_middle_held && !g_mode_switch_pending) {
            // Short click in gamepad mode = Start button for 1 second
            if (g_mode == ADAPTER_MODE_GAMEPAD) {
                g_start_pressed = true;
                g_start_press_time = now;
            }
        }
        g_middle_held = false;
        g_mode_switch_pending = false;
    }
    
    g_last_middle = mouse->buttons.middle;
    
    // =========================================================================
    // START BUTTON TIMING (gamepad mode)
    // =========================================================================
    
    if (g_mode == ADAPTER_MODE_GAMEPAD) {
        // Release Start after 1 second
        if (g_start_pressed && (now - g_start_press_time >= START_BUTTON_DURATION_MS)) {
            g_start_pressed = false;
        }
    }
    
    // =========================================================================
    // SCROLL WHEEL -> X/Y BUTTONS (gamepad mode)
    // =========================================================================
    
    if (g_mode == ADAPTER_MODE_GAMEPAD && wheel != NULL) {
        // Scroll up -> X button
        if (wheel->scroll_up) {
            g_x_pressed = true;
            g_x_press_time = now;
        }
        
        // Scroll down -> Y button
        if (wheel->scroll_down) {
            g_y_pressed = true;
            g_y_press_time = now;
        }
        
        // Release X after duration
        if (g_x_pressed && (now - g_x_press_time >= SCROLL_BUTTON_DURATION_MS)) {
            g_x_pressed = false;
        }
        
        // Release Y after duration
        if (g_y_pressed && (now - g_y_press_time >= SCROLL_BUTTON_DURATION_MS)) {
            g_y_pressed = false;
        }
    }
    
    // =========================================================================
    // D-PAD MINIMUM PRESS DURATION (gamepad mode only)
    // =========================================================================
    
    if (g_mode == ADAPTER_MODE_GAMEPAD) {
        // Get raw movement values
        int32_t dx = mouse->acc_dx;
        int32_t dy = mouse->acc_dy;
        
        // Apply axis filter
        apply_axis_filter(&dx, &dy);
        
        // Update D-pad button states based on movement
        // Left/Right (horizontal axis)
        if (dx < -DPAD_MOVEMENT_THRESHOLD) {
            // Movement left - activate left, immediately release right if pressed
            if (!g_dpad_left_pressed) {
                g_dpad_left_pressed = true;
                g_dpad_left_press_time = now;
            }
            // Immediately release opposite direction
            if (g_dpad_right_pressed) {
                g_dpad_right_pressed = false;
            }
        } else if (dx > DPAD_MOVEMENT_THRESHOLD) {
            // Movement right - activate right, immediately release left if pressed
            if (!g_dpad_right_pressed) {
                g_dpad_right_pressed = true;
                g_dpad_right_press_time = now;
            }
            // Immediately release opposite direction
            if (g_dpad_left_pressed) {
                g_dpad_left_pressed = false;
            }
        } else {
            // No horizontal movement - check if minimum duration elapsed before release
            if (g_dpad_left_pressed && (now - g_dpad_left_press_time >= DPAD_MIN_PRESS_DURATION_MS)) {
                g_dpad_left_pressed = false;
            }
            if (g_dpad_right_pressed && (now - g_dpad_right_press_time >= DPAD_MIN_PRESS_DURATION_MS)) {
                g_dpad_right_pressed = false;
            }
        }
        
        // Up/Down (vertical axis)
        if (dy < -DPAD_MOVEMENT_THRESHOLD) {
            // Movement up - activate up, immediately release down if pressed
            if (!g_dpad_up_pressed) {
                g_dpad_up_pressed = true;
                g_dpad_up_press_time = now;
            }
            // Immediately release opposite direction
            if (g_dpad_down_pressed) {
                g_dpad_down_pressed = false;
            }
        } else if (dy > DPAD_MOVEMENT_THRESHOLD) {
            // Movement down - activate down, immediately release up if pressed
            if (!g_dpad_down_pressed) {
                g_dpad_down_pressed = true;
                g_dpad_down_press_time = now;
            }
            // Immediately release opposite direction
            if (g_dpad_up_pressed) {
                g_dpad_up_pressed = false;
            }
        } else {
            // No vertical movement - check if minimum duration elapsed before release
            if (g_dpad_up_pressed && (now - g_dpad_up_press_time >= DPAD_MIN_PRESS_DURATION_MS)) {
                g_dpad_up_pressed = false;
            }
            if (g_dpad_down_pressed && (now - g_dpad_down_press_time >= DPAD_MIN_PRESS_DURATION_MS)) {
                g_dpad_down_pressed = false;
            }
        }
    }
    
    // =========================================================================
    // UPDATE SNES PROTOCOL
    // =========================================================================
    
    if (g_mode == ADAPTER_MODE_MOUSE) {
        // Mouse mode - update mouse module
        snes_mouse_update(mouse->buttons, mouse->acc_dx, mouse->acc_dy);
    } else {
        // Gamepad mode - convert mouse to gamepad
        gamepad_buttons_t gamepad = mouse_to_gamepad(mouse, wheel, 
                                                      mouse->acc_dx, mouse->acc_dy);
        snes_gamepad_update(gamepad);
    }
}

bool adapter_mode_switch_pending(void) {
    if (!g_middle_held) return false;
    
    uint32_t now = to_ms_since_boot(get_absolute_time());
    uint32_t hold_time = now - g_middle_press_time;
    
    return hold_time > 500;  // Show pending after 0.5 seconds
}

uint8_t adapter_mode_switch_progress(void) {
    if (!g_middle_held) return 0;
    
    uint32_t now = to_ms_since_boot(get_absolute_time());
    uint32_t hold_time = now - g_middle_press_time;
    
    if (hold_time >= MODE_SWITCH_HOLD_TIME_MS) return 100;
    
    return (uint8_t)((hold_time * 100) / MODE_SWITCH_HOLD_TIME_MS);
}

gamepad_buttons_t mouse_to_gamepad(mouse_state_t *mouse, mouse_wheel_t *wheel,
                                    int32_t dx, int32_t dy) {
    (void)wheel;  // Unused - wheel handled in adapter_mode_update()
    (void)dx;     // Unused - movement handled in adapter_mode_update()
    (void)dy;     // Unused - movement handled in adapter_mode_update()
    gamepad_buttons_t gamepad = {0};
    
    // =========================================================================
    // BUTTON MAPPING
    // =========================================================================
    
    // Left mouse button -> A
    gamepad.a = mouse->buttons.left;
    
    // Right mouse button -> B
    gamepad.b = mouse->buttons.right;
    
    // Scroll up -> X (handled in adapter_mode_update)
    gamepad.x = g_x_pressed;
    
    // Scroll down -> Y (handled in adapter_mode_update)
    gamepad.y = g_y_pressed;
    
    // Middle click -> Start (held for 1 second)
    gamepad.start = g_start_pressed;
    
    // =========================================================================
    // MOVEMENT -> D-PAD (with minimum press duration)
    // =========================================================================
    
    // Use tracked D-pad states (managed by adapter_mode_update with minimum duration)
    // This ensures buttons stay pressed for at least DPAD_MIN_PRESS_DURATION_MS
    gamepad.up = g_dpad_up_pressed;
    gamepad.down = g_dpad_down_pressed;
    gamepad.left = g_dpad_left_pressed;
    gamepad.right = g_dpad_right_pressed;
    
    return gamepad;
}

