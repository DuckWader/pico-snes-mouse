/**
 * @file tusb_config.h
 * @brief TinyUSB configuration for USB Host HID Mouse
 * 
 * This configuration sets up TinyUSB in Host mode to enumerate
 * and receive reports from USB HID mice.
 * 
 * Uses built-in USB controller (dedicated USB pins on RP2040 chip,
 * connected to USB connector on board).
 */

#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// COMMON CONFIGURATION
// =============================================================================

// RHPort number used for Host (built-in USB controller)
#define BOARD_TUH_RHPORT        0

// RHPort max operational speed
#define BOARD_TUH_MAX_SPEED     OPT_MODE_FULL_SPEED

// =============================================================================
// DEVICE/HOST MODE
// =============================================================================

// We are USB Host only
#define CFG_TUH_ENABLED         1
#define CFG_TUD_ENABLED         0


// =============================================================================
// HOST CONFIGURATION
// =============================================================================

// Maximum number of devices (1 is enough for mouse)
#define CFG_TUH_DEVICE_MAX      1

// Hub support (optional, enable if using hub)
#define CFG_TUH_HUB             0

// HID configuration
#define CFG_TUH_HID             1
#define CFG_TUH_HID_EPIN_BUFSIZE    64
#define CFG_TUH_HID_EPOUT_BUFSIZE   64

// Enumeration buffer size
#define CFG_TUH_ENUMERATION_BUFSIZE 256

// =============================================================================
// MEMORY CONFIGURATION
// =============================================================================

// Use static memory allocation (no malloc)
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN      __attribute__((aligned(4)))

// Debug level (0 = none, 1 = error, 2 = warning, 3 = info)
#ifndef CFG_TUSB_DEBUG
#define CFG_TUSB_DEBUG          0
#endif

// =============================================================================
// OS ABSTRACTION
// =============================================================================

// No OS, bare metal - let Pico SDK define this
// Do NOT define CFG_TUSB_OS here - it's already defined by Pico SDK

// CPU speed for timing
#define CFG_TUSB_MCU            OPT_MCU_RP2040

#ifdef __cplusplus
}
#endif

#endif // TUSB_CONFIG_H

