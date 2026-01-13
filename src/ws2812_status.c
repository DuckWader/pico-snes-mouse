/**
 * @file ws2812_status.c
 * @brief WS2812 (NeoPixel) LED status indicator implementation
 * 
 * Uses PIO for WS2812 protocol timing.
 */

#include "ws2812_status.h"
#include "ws2812.pio.h"

#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"

// =============================================================================
// CONSTANTS
// =============================================================================

// WS2812 pin (can be overridden via CMake)
#ifndef WS2812_PIN
#define WS2812_PIN 16
#endif

// LED brightness (can be overridden via CMake)
#ifndef LED_BRIGHTNESS
#define LED_BRIGHTNESS 32
#endif

// Timing constants
#define BLINK_PERIOD_MS         500     // Red blink period (no mouse)
#define GAMEPAD_BLINK_PERIOD_MS 125     // Green blink period (4Hz = 250ms full cycle, 125ms per half)
#define LATCH_FLASH_DURATION_MS 30      // Blue flash duration

// Colors with brightness scaling
static const rgb_color_t COLOR_OFF       = {0, 0, 0};
static const rgb_color_t COLOR_RED       = {LED_BRIGHTNESS, 0, 0};
static const rgb_color_t COLOR_GREEN     = {0, LED_BRIGHTNESS, 0};
static const rgb_color_t COLOR_BLUE      = {0, 0, LED_BRIGHTNESS};
static const rgb_color_t COLOR_YELLOW    = {LED_BRIGHTNESS, LED_BRIGHTNESS, 0};

// =============================================================================
// PRIVATE DATA
// =============================================================================

static PIO g_pio = pio0;
static uint g_sm = 0;
static uint g_pio_offset = 0;

static led_status_t g_status = LED_STATUS_OFF;
static led_status_t g_saved_status = LED_STATUS_OFF;

static rgb_color_t g_current_color = {0, 0, 0};
static bool g_blink_state = false;
static uint32_t g_last_blink_time = 0;
static uint32_t g_flash_end_time = 0;
static bool g_flashing = false;

// =============================================================================
// PRIVATE FUNCTIONS
// =============================================================================

/**
 * @brief Send raw 32-bit value to WS2812 via PIO
 * 
 * Format: GRB (green, red, blue) with MSB first
 */
static void ws2812_send_raw(uint32_t grb) {
    pio_sm_put_blocking(g_pio, g_sm, grb << 8u);
}

/**
 * @brief Convert RGB to GRB format for WS2812
 */
static inline uint32_t rgb_to_grb(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)g << 16) | ((uint32_t)r << 8) | (uint32_t)b;
}

// =============================================================================
// PUBLIC API
// =============================================================================

void ws2812_init(void) {
    // Claim a state machine
    g_sm = pio_claim_unused_sm(g_pio, true);
    
    // Add PIO program
    g_pio_offset = pio_add_program(g_pio, &ws2812_program);
    
    // Initialize the state machine
    ws2812_program_init(g_pio, g_sm, g_pio_offset, WS2812_PIN, 800000.0f);
    
    // Start with LED off
    ws2812_off();
}

void ws2812_set_color(uint8_t r, uint8_t g, uint8_t b) {
    g_current_color.r = r;
    g_current_color.g = g;
    g_current_color.b = b;
    ws2812_send_raw(rgb_to_grb(r, g, b));
}

void ws2812_set_rgb(rgb_color_t color) {
    ws2812_set_color(color.r, color.g, color.b);
}

void ws2812_off(void) {
    ws2812_set_color(0, 0, 0);
}

void ws2812_set_status(led_status_t status) {
    g_status = status;
    g_saved_status = status;
    
    // Immediate color update for non-blinking states
    switch (status) {
        case LED_STATUS_OFF:
            ws2812_off();
            break;
        case LED_STATUS_CONNECTED:
            ws2812_set_rgb(COLOR_GREEN);
            break;
        case LED_STATUS_ERROR:
            ws2812_set_rgb(COLOR_YELLOW);
            break;
        case LED_STATUS_NO_MOUSE:
            // Blinking handled in update()
            break;
        case LED_STATUS_GAMEPAD:
            // Fast blinking handled in update()
            break;
        case LED_STATUS_LATCH:
            // Flash handled separately
            break;
    }
}

void ws2812_flash_latch(void) {
    // Start blue flash
    g_flashing = true;
    g_flash_end_time = to_ms_since_boot(get_absolute_time()) + LATCH_FLASH_DURATION_MS;
    ws2812_set_rgb(COLOR_BLUE);
}

void ws2812_update(void) {
    uint32_t now = to_ms_since_boot(get_absolute_time());
    
    // Handle flash ending
    if (g_flashing) {
        if (now >= g_flash_end_time) {
            g_flashing = false;
            g_status = g_saved_status;
            
            // Restore previous color
            switch (g_status) {
                case LED_STATUS_OFF:
                    ws2812_off();
                    break;
                case LED_STATUS_CONNECTED:
                    ws2812_set_rgb(COLOR_GREEN);
                    break;
                case LED_STATUS_ERROR:
                    ws2812_set_rgb(COLOR_YELLOW);
                    break;
                case LED_STATUS_NO_MOUSE:
                case LED_STATUS_GAMEPAD:
                    // Will be handled by blink logic below
                    break;
                default:
                    break;
            }
        }
        return;  // During flash, don't do anything else
    }
    
    // Handle blinking for NO_MOUSE status (slow red blink)
    if (g_status == LED_STATUS_NO_MOUSE) {
        if (now - g_last_blink_time >= BLINK_PERIOD_MS) {
            g_last_blink_time = now;
            g_blink_state = !g_blink_state;
            
            if (g_blink_state) {
                ws2812_set_rgb(COLOR_RED);
            } else {
                ws2812_off();
            }
        }
    }
    
    // Handle blinking for GAMEPAD status (fast green blink - 4Hz)
    if (g_status == LED_STATUS_GAMEPAD) {
        if (now - g_last_blink_time >= GAMEPAD_BLINK_PERIOD_MS) {
            g_last_blink_time = now;
            g_blink_state = !g_blink_state;
            
            if (g_blink_state) {
                ws2812_set_rgb(COLOR_GREEN);
            } else {
                ws2812_off();
            }
        }
    }
}

rgb_color_t ws2812_get_color(void) {
    return g_current_color;
}

void ws2812_set_speed_color(uint8_t speed) {
    // Stop any blinking - we're now in solid color mode
    g_status = LED_STATUS_CONNECTED;
    g_saved_status = LED_STATUS_CONNECTED;
    
    rgb_color_t color;
    
    switch (speed) {
        case 0:  // Slow - Green
            color.r = 0;
            color.g = LED_BRIGHTNESS;
            color.b = 0;
            break;
        case 1:  // Medium - Yellow
            color.r = LED_BRIGHTNESS;
            color.g = LED_BRIGHTNESS;
            color.b = 0;
            break;
        case 2:  // Fast - Red
            color.r = LED_BRIGHTNESS;
            color.g = 0;
            color.b = 0;
            break;
        default:
            // Invalid speed - use green as default
            color.r = 0;
            color.g = LED_BRIGHTNESS;
            color.b = 0;
            break;
    }
    
    ws2812_set_rgb(color);
}

