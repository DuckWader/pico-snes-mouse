/**
 * @file main.c
 * @brief Pico SNES Mouse - Main Application
 * 
 * This firmware converts a USB HID mouse into an SNES Mouse/Gamepad for use with
 * Super Nintendo consoles. It runs on RP2040 (Raspberry Pi Pico or compatible).
 * 
 * Architecture:
 * - Core 0: USB Host tasks (enumeration, HID reports)
 * - Main loop: LED updates, state management
 * - GPIO IRQ: SNES protocol handling (LATCH/CLOCK)
 * 
 * Data Flow:
 * 1. USB mouse sends HID reports → accumulated in usb_host_mouse module
 * 2. On SNES LATCH: movement is consumed and converted to SNES format
 * 3. On SNES CLOCK: bits are shifted out on DATA line
 * 4. LED shows connection status and activity
 */

#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"

#include "config.h"
#include "usb_host_mouse.h"
#include "snes_mouse.h"
#include "snes_gamepad.h"
#include "adapter_mode.h"
#include "ws2812_status.h"

// =============================================================================
// GLOBAL STATE
// =============================================================================

// For middle button speed change detection (mouse mode only, when not switching modes)
static bool g_last_middle = false;

// Track speed for LED color updates
static snes_speed_t g_last_speed = DEFAULT_SPEED;

// Track mode for LED updates
static adapter_mode_t g_last_mode = ADAPTER_MODE_MOUSE;

// Track connection state for LED updates
static bool g_was_connected = false;

// =============================================================================
// USB HOST CORE (Core 1)
// =============================================================================

/**
 * @brief USB Host processing on Core 1
 * 
 * Dedicated core for USB Host tasks ensures stable timing.
 * TinyUSB host stack needs regular polling.
 */
static void core1_main(void) {
    // Initialize USB Host on this core
    usb_host_mouse_init();
    
    // Main USB processing loop
    while (true) {
        usb_host_task();
        // No sleep - USB needs frequent polling
    }
}

// =============================================================================
// MAIN APPLICATION (Core 0)
// =============================================================================

int main(void) {
    // Initialize standard I/O (UART for debug)
    stdio_init_all();
    
    // Brief startup delay
    sleep_ms(100);
    
    // Initialize WS2812 LED
    ws2812_init();
    
    // Initialize adapter mode (starts in mouse mode)
    adapter_mode_init();
    
    // Set initial speed to SLOW and LED to green
    snes_mouse_set_speed(SNES_SPEED_SLOW);
    g_last_speed = SNES_SPEED_SLOW;
    g_last_mode = ADAPTER_MODE_MOUSE;
    ws2812_set_speed_color(SNES_SPEED_SLOW);  // Green for slow
    
    // Start USB Host on Core 1
    multicore_launch_core1(core1_main);
    
    // Give USB time to start
    sleep_ms(100);
    
    // Track time for timeout detection
    uint32_t last_activity_time = to_ms_since_boot(get_absolute_time());
    
    // ==========================================================================
    // MAIN LOOP
    // ==========================================================================
    
    while (true) {
        uint32_t now = to_ms_since_boot(get_absolute_time());
        
        // ----------------------------------------------------------------------
        // CHECK USB MOUSE STATE
        // ----------------------------------------------------------------------
        
        mouse_state_t mouse = usb_mouse_get_state();
        
        if (mouse.connected) {
            // Mouse is connected
            
            // Check if mouse just connected - set initial LED color
            if (!g_was_connected) {
                g_was_connected = true;
                // Mouse just connected - set LED based on mode
                if (adapter_mode_get() == ADAPTER_MODE_MOUSE) {
                    // Mouse mode - reset to SLOW and green
                    snes_mouse_set_speed(SNES_SPEED_SLOW);
                    g_last_speed = SNES_SPEED_SLOW;
                    ws2812_set_speed_color(SNES_SPEED_SLOW);  // Green
                } else {
                    ws2812_set_status(LED_STATUS_GAMEPAD);
                }
            }
            
            // Get wheel state
            mouse_wheel_t wheel;
            usb_mouse_consume_wheel(&wheel);
            
            // Update adapter mode (handles mode switching and protocol updates)
            adapter_mode_update(&mouse, &wheel);
            
            // Get current mode
            adapter_mode_t current_mode = adapter_mode_get();
            
            // Check if mode changed
            if (current_mode != g_last_mode) {
                g_last_mode = current_mode;
                // Mode changed - update LED
                if (current_mode == ADAPTER_MODE_GAMEPAD) {
                    ws2812_set_status(LED_STATUS_GAMEPAD);
                } else {
                    // Back to mouse mode - reset to SLOW speed and green LED
                    snes_mouse_set_speed(SNES_SPEED_SLOW);
                    g_last_speed = SNES_SPEED_SLOW;
                    ws2812_set_speed_color(SNES_SPEED_SLOW);  // Green
                }
            }
            
            // Mode-specific logic
            if (current_mode == ADAPTER_MODE_MOUSE) {
                // Mouse mode: handle speed changes
                
                // Only change speed on short middle click (not during mode switch)
                if (!adapter_mode_switch_pending()) {
                    if (mouse.buttons.middle && !g_last_middle) {
                        snes_mouse_cycle_speed();
                        g_last_speed = snes_mouse_get_speed();
                        ws2812_set_speed_color(g_last_speed);
                    }
                }
                g_last_middle = mouse.buttons.middle;
                
                // Update LED status
                if (mouse.has_error) {
                    ws2812_set_status(LED_STATUS_ERROR);
                } else {
                    // Check if speed changed (either via middle button or SNES command)
                    snes_speed_t current_speed = snes_mouse_get_speed();
                    if (current_speed != g_last_speed) {
                        g_last_speed = current_speed;
                        ws2812_set_speed_color(current_speed);
                    }
                }
            } else {
                // Gamepad mode: LED already set to blink
                g_last_middle = mouse.buttons.middle;
                
                if (mouse.has_error) {
                    ws2812_set_status(LED_STATUS_ERROR);
                }
            }
            
            // Track activity
            if (mouse.last_report_time > 0) {
                last_activity_time = mouse.last_report_time;
            }
            
        } else {
            // No mouse connected
            ws2812_set_status(LED_STATUS_NO_MOUSE);
            g_last_middle = false;
            g_was_connected = false;
        }
        
        // ----------------------------------------------------------------------
        // CHECK FOR SNES LATCH (for LED flash)
        // ----------------------------------------------------------------------
        
        // Check latch based on current mode
        bool latch_occurred = false;
        if (adapter_mode_get() == ADAPTER_MODE_MOUSE) {
            latch_occurred = snes_latch_occurred();
        } else {
            latch_occurred = snes_gamepad_latch_occurred();
        }
        
        if (latch_occurred) {
            // LATCH just happened
            // NOTE: Blue flash disabled - it was overriding status colors
            // because SNES sends LATCH 60 times per second
            
            // Consume mouse movement
            int32_t dx, dy;
            mouse_buttons_t buttons;
            usb_mouse_consume_movement(&dx, &dy, &buttons);
            
            // Note: The actual SNES data was already captured in the IRQ
            // This consumption is to prepare for next frame
        }
        
        // ----------------------------------------------------------------------
        // CONTINUOUS STATE UPDATE (handled by adapter_mode_update above)
        // ----------------------------------------------------------------------
        
        // ----------------------------------------------------------------------
        // TIMEOUT HANDLING
        // ----------------------------------------------------------------------
        
        // If no mouse reports for too long, send idle state to SNES
        if (mouse.connected && (now - last_activity_time > MOUSE_TIMEOUT_MS)) {
            // Mouse seems stuck - clear accumulated movement
            int32_t dummy_dx, dummy_dy;
            usb_mouse_consume_movement(&dummy_dx, &dummy_dy, NULL);
        }
        
        // ----------------------------------------------------------------------
        // LED UPDATE
        // ----------------------------------------------------------------------
        
        ws2812_update();
        
        // ----------------------------------------------------------------------
        // LOOP TIMING
        // ----------------------------------------------------------------------
        
        // Small delay to prevent busy-looping too hard
        // SNES polls at ~60Hz, so 5ms gives us 3 updates per frame
        sleep_ms(5);
    }
    
    return 0;
}

