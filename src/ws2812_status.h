/**
 * @file ws2812_status.h
 * @brief WS2812 (NeoPixel) LED status indicator interface
 * 
 * This module provides visual status indication using an onboard WS2812 LED.
 * Uses PIO for precise timing required by WS2812 protocol.
 * 
 * Status Colors:
 * - RED (blinking):  No USB mouse connected/detected
 * - GREEN (solid):   Mouse connected and receiving HID reports
 * - BLUE (flash):    SNES LATCH pulse received (brief flash on each poll)
 * - YELLOW (solid):  USB host or HID parsing error
 * - OFF:             System not running
 */

#ifndef WS2812_STATUS_H
#define WS2812_STATUS_H

#include <stdint.h>
#include <stdbool.h>

// =============================================================================
// TYPES
// =============================================================================

/**
 * @brief LED Status states
 */
typedef enum {
    LED_STATUS_OFF,         // LED off
    LED_STATUS_NO_MOUSE,    // Red blinking - no USB mouse
    LED_STATUS_CONNECTED,   // Green solid - mouse connected and working
    LED_STATUS_LATCH,       // Blue flash - SNES latch (temporary)
    LED_STATUS_ERROR,       // Yellow - error occurred
    LED_STATUS_GAMEPAD      // Green blinking fast (4Hz) - gamepad mode
} led_status_t;

/**
 * @brief RGB color structure
 */
typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} rgb_color_t;

// =============================================================================
// PUBLIC API
// =============================================================================

/**
 * @brief Initialize WS2812 LED driver
 * 
 * Sets up PIO state machine for WS2812 protocol.
 */
void ws2812_init(void);

/**
 * @brief Set LED to specific color
 * 
 * @param r Red component (0-255)
 * @param g Green component (0-255)
 * @param b Blue component (0-255)
 */
void ws2812_set_color(uint8_t r, uint8_t g, uint8_t b);

/**
 * @brief Set LED to RGB color structure
 * 
 * @param color RGB color
 */
void ws2812_set_rgb(rgb_color_t color);

/**
 * @brief Turn LED off
 */
void ws2812_off(void);

/**
 * @brief Set status mode
 * 
 * This sets the LED state machine to display appropriate color/pattern
 * for the given status. Call update() regularly to animate.
 * 
 * @param status Desired status indication
 */
void ws2812_set_status(led_status_t status);

/**
 * @brief Trigger LATCH flash
 * 
 * Temporarily shows blue flash, then returns to previous status.
 * Call this when SNES LATCH is detected.
 */
void ws2812_flash_latch(void);

/**
 * @brief Update LED state (call from main loop)
 * 
 * Handles blinking, flash timing, and color transitions.
 * Should be called regularly (e.g., every 10-50ms).
 */
void ws2812_update(void);

/**
 * @brief Get current LED color (for debugging)
 * 
 * @return Current RGB color being displayed
 */
rgb_color_t ws2812_get_color(void);

/**
 * @brief Set LED color based on SNES mouse speed setting
 * 
 * Speed colors:
 * - Slow (0):   Green
 * - Medium (1): Yellow
 * - Fast (2):   Red
 * 
 * @param speed Speed setting (0=slow, 1=medium, 2=fast)
 */
void ws2812_set_speed_color(uint8_t speed);

#endif // WS2812_STATUS_H

