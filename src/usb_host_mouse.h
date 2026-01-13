/**
 * @file usb_host_mouse.h
 * @brief USB Host HID Mouse driver interface
 * 
 * This module handles USB Host functionality using built-in RP2040 USB controller
 * and TinyUSB to enumerate and receive HID reports from USB mice.
 * 
 * Features:
 * - Automatic enumeration of USB HID mice
 * - Support for Boot Protocol mice (required) and Report Protocol (optional)
 * - Accumulation of dx/dy between SNES reads
 * - Thread-safe access to mouse state
 */

#ifndef USB_HOST_MOUSE_H
#define USB_HOST_MOUSE_H

#include <stdint.h>
#include <stdbool.h>

// =============================================================================
// DATA STRUCTURES
// =============================================================================

/**
 * @brief Mouse button state
 */
typedef struct {
    bool left;      // Left button pressed
    bool right;     // Right button pressed
    bool middle;    // Middle button pressed
} mouse_buttons_t;

/**
 * @brief Mouse scroll wheel state
 */
typedef struct {
    int8_t delta;           // Scroll delta since last read (+up, -down)
    bool scroll_up;         // Scrolled up this frame
    bool scroll_down;       // Scrolled down this frame
} mouse_wheel_t;

/**
 * @brief Current mouse state with accumulated movement
 * 
 * dx/dy are accumulated between SNES LATCH events.
 * After reading, the consumer should call usb_mouse_consume_movement().
 */
typedef struct {
    mouse_buttons_t buttons;    // Current button state
    mouse_wheel_t wheel;        // Scroll wheel state
    int32_t acc_dx;             // Accumulated X movement since last consume
    int32_t acc_dy;             // Accumulated Y movement since last consume
    uint32_t last_report_time;  // Timestamp of last HID report (ms)
    bool connected;             // Mouse is connected and enumerated
    bool has_error;             // USB/HID error occurred
} mouse_state_t;

/**
 * @brief USB host statistics (for debugging)
 */
typedef struct {
    uint32_t report_count;      // Total HID reports received
    uint32_t enum_count;        // Enumeration events
    uint32_t error_count;       // Error count
} usb_stats_t;

// =============================================================================
// PUBLIC API
// =============================================================================

/**
 * @brief Initialize USB Host
 * 
 * Sets up USB Host using built-in controller and initializes TinyUSB host stack.
 * Must be called before usb_host_task().
 */
void usb_host_mouse_init(void);

/**
 * @brief Process USB Host tasks
 * 
 * Must be called frequently (e.g., in main loop) to handle USB enumeration
 * and HID report reception. Non-blocking.
 */
void usb_host_task(void);

/**
 * @brief Get current mouse state
 * 
 * Returns a copy of the current mouse state including accumulated movement.
 * This is safe to call from any context.
 * 
 * @return Copy of current mouse state
 */
mouse_state_t usb_mouse_get_state(void);

/**
 * @brief Consume accumulated movement and reset accumulators
 * 
 * Call this after reading mouse state to prepare for next accumulation period.
 * Typically called on SNES LATCH.
 * 
 * @param out_dx Pointer to store accumulated dx (can be NULL)
 * @param out_dy Pointer to store accumulated dy (can be NULL)
 * @param out_buttons Pointer to store button state (can be NULL)
 */
void usb_mouse_consume_movement(int32_t *out_dx, int32_t *out_dy, mouse_buttons_t *out_buttons);

/**
 * @brief Consume scroll wheel state and reset
 * 
 * @param out_wheel Pointer to store wheel state (can be NULL)
 */
void usb_mouse_consume_wheel(mouse_wheel_t *out_wheel);

/**
 * @brief Check if mouse is connected
 * 
 * @return true if USB mouse is connected and operational
 */
bool usb_mouse_is_connected(void);

/**
 * @brief Check if USB host has error
 * 
 * @return true if USB enumeration or HID parsing error occurred
 */
bool usb_mouse_has_error(void);

/**
 * @brief Clear error flag
 */
void usb_mouse_clear_error(void);

/**
 * @brief Get USB statistics
 * 
 * @return Copy of USB statistics structure
 */
usb_stats_t usb_get_stats(void);

#endif // USB_HOST_MOUSE_H

