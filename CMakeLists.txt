# ==============================================================================
# Pico SNES Mouse Firmware for RP2040
# ==============================================================================
# This project reads USB HID mouse via USB Host controller and
# emulates SNES Mouse/Gamepad on the Super Nintendo controller port.
#
# Requirements:
#   - Pico SDK (set PICO_SDK_PATH environment variable)
#
# Build:
#   mkdir build && cd build
#   cmake ..
#   ninja
# ==============================================================================

cmake_minimum_required(VERSION 3.13)

# Include Pico SDK import
include(pico_sdk_import.cmake)

# Project definition
project(pico_snes_mouse C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Initialize the Pico SDK
pico_sdk_init()

# ==============================================================================
# Main executable - Pico SNES Mouse adapter (USB Host via built-in controller)
# ==============================================================================
add_executable(pico_snes_mouse_adapter
    src/main.c
    src/usb_host_mouse.c
    src/snes_mouse.c
    src/snes_gamepad.c
    src/adapter_mode.c
    src/ws2812_status.c
)

# Generate PIO headers
pico_generate_pio_header(pico_snes_mouse_adapter ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)

# ==============================================================================
# Compile options
# ==============================================================================
# These can be overridden via cmake -DSNES_OPEN_DRAIN=1 etc.
target_compile_definitions(pico_snes_mouse_adapter PRIVATE
    # Pin configuration (GPIO numbers)
    SNES_DATA_PIN=9
    SNES_LATCH_PIN=10
    SNES_CLOCK_PIN=13
    WS2812_PIN=16
    
    # USB: Using built-in USB controller (dedicated chip pins, connected to USB connector)
    # No GPIO pins needed for USB - uses dedicated USB pins on RP2040 chip
    
    # SNES DATA line configuration
    # 0 = Push-pull output (simpler, works if level shifter handles direction)
    # 1 = Open-drain with external pull-up (safer for 5V SNES bus)
    $<IF:$<BOOL:${SNES_OPEN_DRAIN}>,SNES_OPEN_DRAIN=1,SNES_OPEN_DRAIN=0>
    
    # Axis inversion (set to 1 to invert)
    $<IF:$<BOOL:${INVERT_X}>,INVERT_X=1,INVERT_X=0>
    $<IF:$<BOOL:${INVERT_Y}>,INVERT_Y=1,INVERT_Y=0>
    
    # Default mouse speed (0=slow, 1=medium, 2=fast)
    DEFAULT_SPEED=1
    
    # TinyUSB configuration
    CFG_TUSB_CONFIG_FILE="tusb_config.h"
)

# Include directories
target_include_directories(pico_snes_mouse_adapter PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
)

# Link libraries
target_link_libraries(pico_snes_mouse_adapter PRIVATE
    pico_stdlib
    pico_multicore
    pico_time
    hardware_pio
    hardware_dma
    hardware_irq
    hardware_gpio
    hardware_timer
    tinyusb_host
    tinyusb_board
)

# Enable USB output for debugging (optional, can disable in production)
pico_enable_stdio_usb(pico_snes_mouse_adapter 0)
pico_enable_stdio_uart(pico_snes_mouse_adapter 1)

# Create UF2 output file
pico_add_extra_outputs(pico_snes_mouse_adapter)

# ==============================================================================
# Interactive Test executable (commands via USB serial, no USB host)
# ==============================================================================
add_executable(pico_snes_mouse_test
    src/main_test.c
    src/ws2812_status.c
)

# Generate PIO header for WS2812
pico_generate_pio_header(pico_snes_mouse_test ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)

# Pin defines only - NO tusb_config.h include (would conflict with USB Device mode)
target_compile_definitions(pico_snes_mouse_test PRIVATE
    SNES_DATA_PIN=9
    SNES_LATCH_PIN=10
    SNES_CLOCK_PIN=13
    WS2812_PIN=16
)

# NOTE: Do NOT include src/ directory - it has tusb_config.h for USB Host mode
# which conflicts with pico_stdio_usb (USB Device mode)
# WS2812_PIN is passed via compile definitions instead

target_link_libraries(pico_snes_mouse_test PRIVATE
    pico_stdlib
    hardware_gpio
    hardware_irq
    hardware_pio
    hardware_dma
)

# Enable USB CDC for interactive commands
pico_enable_stdio_usb(pico_snes_mouse_test 1)
pico_enable_stdio_uart(pico_snes_mouse_test 0)

pico_add_extra_outputs(pico_snes_mouse_test)

# Print build information
message(STATUS "======================================")
message(STATUS "Pico SNES Mouse Build Configuration")
message(STATUS "======================================")
message(STATUS "SNES_DATA_PIN:  9")
message(STATUS "SNES_LATCH_PIN: 10")
message(STATUS "SNES_CLOCK_PIN: 13")
message(STATUS "WS2812_PIN:     16")
message(STATUS "--------------------------------------")
message(STATUS "Firmware variants:")
message(STATUS "  pico_snes_mouse_adapter  - Main firmware (USB Host built-in)")
message(STATUS "  pico_snes_mouse_test     - Test firmware (USB serial)")
message(STATUS "======================================")
