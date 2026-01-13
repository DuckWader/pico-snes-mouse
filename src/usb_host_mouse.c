/**
 * @file usb_host_mouse.c
 * @brief USB Host HID Mouse driver implementation
 * 
 * Uses built-in USB controller (dedicated USB pins on RP2040 chip)
 * and TinyUSB for USB Host stack and HID handling.
 */

#include "usb_host_mouse.h"
#include "config.h"

#include "pico/stdlib.h"
#include "pico/critical_section.h"
#include "pico/time.h"

// TinyUSB includes
#include "tusb.h"

// =============================================================================
// TinyUSB time implementation
// =============================================================================
// TinyUSB requires tusb_time_millis_api() to be implemented
// This provides millisecond timestamp for USB timing

uint32_t tusb_time_millis_api(void) {
    return to_ms_since_boot(get_absolute_time());
}

// =============================================================================
// PRIVATE DATA
// =============================================================================

// Mouse state protected by critical section
static volatile mouse_state_t g_mouse_state = {
    .buttons = {false, false, false},
    .wheel = {0, false, false},
    .acc_dx = 0,
    .acc_dy = 0,
    .last_report_time = 0,
    .connected = false,
    .has_error = false
};

// Statistics
static volatile usb_stats_t g_usb_stats = {0};

// Critical section for thread-safe access
static critical_section_t g_mouse_cs;

// =============================================================================
// USB HOST INITIALIZATION
// =============================================================================

void usb_host_mouse_init(void) {
    // Initialize critical section for thread-safe access
    critical_section_init(&g_mouse_cs);
    
    // Initialize TinyUSB Host stack with built-in USB controller
    // Built-in USB controller uses dedicated chip pins connected to USB connector
    // No GPIO configuration needed - pins are hardwired to USB connector
    tuh_init(BOARD_TUH_RHPORT);
}

void usb_host_task(void) {
    // Process TinyUSB Host tasks
    tuh_task();
}

// =============================================================================
// MOUSE STATE ACCESS
// =============================================================================

mouse_state_t usb_mouse_get_state(void) {
    mouse_state_t state;
    critical_section_enter_blocking(&g_mouse_cs);
    state = g_mouse_state;
    critical_section_exit(&g_mouse_cs);
    return state;
}

void usb_mouse_consume_movement(int32_t *out_dx, int32_t *out_dy, mouse_buttons_t *out_buttons) {
    critical_section_enter_blocking(&g_mouse_cs);
    
    if (out_dx) *out_dx = g_mouse_state.acc_dx;
    if (out_dy) *out_dy = g_mouse_state.acc_dy;
    if (out_buttons) *out_buttons = g_mouse_state.buttons;
    
    // Reset accumulators
    g_mouse_state.acc_dx = 0;
    g_mouse_state.acc_dy = 0;
    
    critical_section_exit(&g_mouse_cs);
}

void usb_mouse_consume_wheel(mouse_wheel_t *out_wheel) {
    critical_section_enter_blocking(&g_mouse_cs);
    
    if (out_wheel) *out_wheel = g_mouse_state.wheel;
    
    // Reset wheel state
    g_mouse_state.wheel.delta = 0;
    g_mouse_state.wheel.scroll_up = false;
    g_mouse_state.wheel.scroll_down = false;
    
    critical_section_exit(&g_mouse_cs);
}

bool usb_mouse_is_connected(void) {
    return g_mouse_state.connected;
}

bool usb_mouse_has_error(void) {
    return g_mouse_state.has_error;
}

void usb_mouse_clear_error(void) {
    critical_section_enter_blocking(&g_mouse_cs);
    g_mouse_state.has_error = false;
    critical_section_exit(&g_mouse_cs);
}

usb_stats_t usb_get_stats(void) {
    usb_stats_t stats;
    critical_section_enter_blocking(&g_mouse_cs);
    stats = g_usb_stats;
    critical_section_exit(&g_mouse_cs);
    return stats;
}

// =============================================================================
// TINYUSB HOST CALLBACKS
// =============================================================================

/**
 * @brief Callback when a HID device is mounted
 */
void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* desc_report, uint16_t desc_len) {
    (void)desc_report;
    (void)desc_len;
    
    // Get interface protocol
    uint8_t const itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);
    
    // We only care about mice (protocol 2 = mouse in boot mode)
    // Protocol 0 = none, 1 = keyboard, 2 = mouse
    if (itf_protocol == HID_ITF_PROTOCOL_MOUSE) {
        critical_section_enter_blocking(&g_mouse_cs);
        g_mouse_state.connected = true;
        g_mouse_state.has_error = false;
        g_usb_stats.enum_count++;
        critical_section_exit(&g_mouse_cs);
        
        // Set to boot protocol for simpler report parsing
        // Boot protocol mouse reports are always 3 bytes: buttons, dx, dy
        if (!tuh_hid_set_protocol(dev_addr, instance, HID_PROTOCOL_BOOT)) {
            // If set protocol fails, try to receive reports anyway
            tuh_hid_receive_report(dev_addr, instance);
        }
    }
}

/**
 * @brief Callback when boot protocol is set
 */
void tuh_hid_set_protocol_complete_cb(uint8_t dev_addr, uint8_t instance, uint8_t protocol) {
    (void)protocol;
    
    // Start receiving reports
    tuh_hid_receive_report(dev_addr, instance);
}

/**
 * @brief Callback when a HID device is unmounted
 */
void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
    (void)dev_addr;
    (void)instance;
    
    critical_section_enter_blocking(&g_mouse_cs);
    g_mouse_state.connected = false;
    g_mouse_state.buttons.left = false;
    g_mouse_state.buttons.right = false;
    g_mouse_state.buttons.middle = false;
    g_mouse_state.wheel.delta = 0;
    g_mouse_state.wheel.scroll_up = false;
    g_mouse_state.wheel.scroll_down = false;
    // Keep accumulated movement until consumed
    critical_section_exit(&g_mouse_cs);
}

/**
 * @brief Callback when a HID report is received
 * 
 * For boot protocol mouse, report format is:
 * Byte 0: Buttons (bit0=left, bit1=right, bit2=middle)
 * Byte 1: X movement (signed 8-bit)
 * Byte 2: Y movement (signed 8-bit)
 * Byte 3: Scroll wheel (signed 8-bit, optional) - positive=up, negative=down
 * 
 * Some mice send more bytes (horizontal scroll, etc.) but we use first 4.
 */
void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, 
                                 uint8_t const* report, uint16_t len) {
    // Minimum valid mouse report is 3 bytes
    if (len < 3) {
        critical_section_enter_blocking(&g_mouse_cs);
        g_mouse_state.has_error = true;
        g_usb_stats.error_count++;
        critical_section_exit(&g_mouse_cs);
        
        // Continue receiving
        tuh_hid_receive_report(dev_addr, instance);
        return;
    }
    
    // Parse boot protocol mouse report
    uint8_t buttons = report[0];
    int8_t dx = (int8_t)report[1];
    int8_t dy = (int8_t)report[2];
    int8_t wheel = (len >= 4) ? (int8_t)report[3] : 0;  // Scroll wheel if present
    
    // Update state with critical section protection
    critical_section_enter_blocking(&g_mouse_cs);
    
    // Update buttons
    g_mouse_state.buttons.left = (buttons & 0x01) != 0;
    g_mouse_state.buttons.right = (buttons & 0x02) != 0;
    g_mouse_state.buttons.middle = (buttons & 0x04) != 0;
    
    // Update scroll wheel
    if (wheel != 0) {
        g_mouse_state.wheel.delta = wheel;
        g_mouse_state.wheel.scroll_up = (wheel > 0);
        g_mouse_state.wheel.scroll_down = (wheel < 0);
    }
    
    // Accumulate movement
    g_mouse_state.acc_dx += dx;
    g_mouse_state.acc_dy += dy;
    
    // Clamp accumulated values to prevent overflow
    // SNES mouse magnitude is 7 bits (0-127), but we allow larger accumulation
    // and clamp when converting to SNES format
    if (g_mouse_state.acc_dx > 1000) g_mouse_state.acc_dx = 1000;
    if (g_mouse_state.acc_dx < -1000) g_mouse_state.acc_dx = -1000;
    if (g_mouse_state.acc_dy > 1000) g_mouse_state.acc_dy = 1000;
    if (g_mouse_state.acc_dy < -1000) g_mouse_state.acc_dy = -1000;
    
    g_mouse_state.last_report_time = to_ms_since_boot(get_absolute_time());
    g_usb_stats.report_count++;
    
    critical_section_exit(&g_mouse_cs);
    
    // Continue receiving reports
    tuh_hid_receive_report(dev_addr, instance);
}

